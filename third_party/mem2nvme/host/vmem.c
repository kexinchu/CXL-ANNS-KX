#include <linux/blkdev.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/file.h>
#include <linux/fs.h>
#include <linux/idr.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/ioport.h>
#include <linux/memremap.h>
#include <linux/memory.h>
#include <linux/memory_hotplug.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/numa.h>
#include <linux/sizes.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <linux/version.h>
#include <linux/vmalloc.h>
#include <linux/xarray.h>

#include "shell.h"

#define VMEM_DRIVER_NAME	"vmem"
#define VMEM_MAX_MINORS		256
#define VMEM_SLOT_FREE		U64_MAX

/*
 * Cache block size: 2MB.  The nvmex BAR is divided into 2 MB slots.
 * Each slot caches one 2 MB region of the backing SSD.  Using 2 MB keeps
 * metadata compact and aligns with NVMe-friendly I/O sizes.
 */
#define VMEM_CACHE_ORDER	9	/* 512 × 4 KB pages = 2 MB */
#define VMEM_CACHE_BLOCK_SHIFT	(PAGE_SHIFT + VMEM_CACHE_ORDER)
#define VMEM_CACHE_BLOCK_SIZE	(1UL << VMEM_CACHE_BLOCK_SHIFT)
#define VMEM_CACHE_BLOCK_MASK	(VMEM_CACHE_BLOCK_SIZE - 1)
#define VMEM_PREFETCH_MAX_DEPTH	64
#define VMEM_PREFETCH_INVALID_BLOCK	U64_MAX

static DEFINE_IDA(vmem_minor_ida);
static dev_t vmem_base_dev;
static struct class *vmem_class;
static char *vmem_mode_param = "dax";

static unsigned long vmem_ssd_size_gb;
static char *vmem_nvme_dev = "";

module_param_named(mode, vmem_mode_param, charp, 0444);
MODULE_PARM_DESC(mode, "vmem mode: dax, kmem, or off");
module_param_named(ssd_size_gb, vmem_ssd_size_gb, ulong, 0444);
MODULE_PARM_DESC(ssd_size_gb, "SSD capacity in GB (0 = auto-detect from nvme_dev)");
module_param_named(nvme_dev, vmem_nvme_dev, charp, 0444);
MODULE_PARM_DESC(nvme_dev, "NVMe block device path for SSD size auto-detection");

/* --- Page cache for SSD-backed DAX (when ssd_size > bar_size) --- */

struct vmem_cache_slot {
	u64 ssd_block;		/* SSD block-aligned offset, or VMEM_SLOT_FREE */
	bool dirty;
	struct list_head node;	/* on lru or free_list */
};

struct vmem_cache {
	unsigned long nr_slots;
	struct vmem_cache_slot *slots;
	struct xarray xa;	/* SSD block index → slot index + 1 */
	struct list_head lru;
	struct list_head free_list;
	struct mutex io_lock;	/* serializes HPS I/O for cache misses */
	spinlock_t lock;	/* protects lru / free_list */
};

struct vmem_dev {
	struct device *parent;
	resource_size_t bar_phys;
	resource_size_t bar_size;
	int provider_nid;
	u32 flags;
	void *pgmap_addr;
	struct dev_pagemap pgmap;
	struct cdev cdev;
	struct device *cdev_dev;
	dev_t devno;
	int minor;
	bool kmem_active;
	int target_nid;
	bool in_cxl_window;
	bool cached;			/* ssd_size > bar_size → demand paging */
	bool hps_ok;			/* FPGA HPS registers are live */
	u64 ssd_size;
	void *bar_map;			/* host mapping of BAR for bdev fill */
	struct file *bdev_file;		/* nvmex namespace when HPS is down */
	struct address_space *mapping;	/* for unmap_mapping_range on eviction */
	struct vmem_cache cache;
	spinlock_t prefetch_lock;
	u64 prefetch_last_block;
	u64 prefetch_last_stride;
	enum vmem_mode_id mode;
};

static struct vmem_dev *vmem_global;

/* forward declarations */
static vm_fault_t vmem_vm_fault(struct vm_fault *vmf);
static int vmem_open(struct inode *inode, struct file *file);
static int vmem_mmap(struct file *file, struct vm_area_struct *vma);
static long vmem_ioctl(struct file *file, unsigned int cmd, unsigned long arg);
static int vmem_fsync(struct file *file, loff_t start, loff_t end, int datasync);

static const struct vm_operations_struct vmem_vm_ops = {
	.fault = vmem_vm_fault,
};

static const struct file_operations vmem_fops = {
	.owner = THIS_MODULE,
	.open = vmem_open,
	.llseek = noop_llseek,
	.mmap = vmem_mmap,
	.unlocked_ioctl = vmem_ioctl,
#ifdef CONFIG_COMPAT
	.compat_ioctl = vmem_ioctl,
#endif
	.fsync = vmem_fsync,
};

/* --- helpers --- */

static const char *vmem_mode_name(enum vmem_mode_id mode)
{
	switch (mode) {
	case VMEM_MODE_DAX:
		return "dax";
	case VMEM_MODE_KMEM:
		return "kmem";
	case VMEM_MODE_OFF:
		return "off";
	default:
		return "unknown";
	}
}

static int vmem_parse_mode(const char *mode, enum vmem_mode_id *parsed)
{
	if (!mode || !strcmp(mode, "dax"))
		*parsed = VMEM_MODE_DAX;
	else if (!strcmp(mode, "kmem"))
		*parsed = VMEM_MODE_KMEM;
	else if (!strcmp(mode, "off"))
		*parsed = VMEM_MODE_OFF;
	else
		return -EINVAL;

	return 0;
}

static int vmem_pick_target_nid(struct vmem_dev *vmem)
{
	int nid;

	nid = memory_add_physaddr_to_nid(vmem->bar_phys);
	if (!numa_valid_node(nid) && numa_valid_node(vmem->provider_nid))
		nid = vmem->provider_nid;
	if (!numa_valid_node(nid))
		nid = dev_to_node(vmem->parent);
	if (!numa_valid_node(nid))
		nid = 0;

	return nid;
}

/*
 * Validate that [offset, offset+length) falls within the addressable range.
 * For ioctl (HPS commands), the range is the BAR.
 * For mmap, the range is ssd_size (validated separately in vmem_mmap).
 */
static int vmem_validate_bar_range(struct vmem_dev *vmem, u64 offset, u64 length)
{
	if (offset > vmem->bar_size)
		return -EINVAL;
	if (length > vmem->bar_size - offset)
		return -EINVAL;

	return 0;
}

static int vmem_cxl_window_cb(struct resource *res, void *data)
{
	*(bool *)data = true;
	return 1;
}

static bool vmem_in_cxl_window(resource_size_t start, resource_size_t size)
{
	bool found = false;

	walk_iomem_res_desc(IORES_DESC_CXL, IORESOURCE_MEM,
			    start, start + size - 1,
			    &found, vmem_cxl_window_cb);
	return found;
}

static u64 vmem_detect_ssd_size(struct vmem_dev *vmem)
{
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 9, 0)
	struct file *bdev_file;
	struct block_device *bdev;
#else
	struct bdev_handle *bh;
#endif
	u64 size;

	if (vmem_ssd_size_gb)
		return (u64)vmem_ssd_size_gb * SZ_1G;

	if (!vmem_nvme_dev || !vmem_nvme_dev[0])
		return 0;

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 9, 0)
	bdev_file = bdev_file_open_by_path(vmem_nvme_dev, BLK_OPEN_READ,
					   vmem, NULL);
	if (IS_ERR(bdev_file)) {
		dev_warn(vmem->parent, "cannot open %s for SSD size: %ld\n",
			 vmem_nvme_dev, PTR_ERR(bdev_file));
		return 0;
	}

	bdev = file_bdev(bdev_file);
	size = bdev_nr_sectors(bdev) << SECTOR_SHIFT;
	fput(bdev_file);
#else
	bh = bdev_open_by_path(vmem_nvme_dev, BLK_OPEN_READ, vmem, NULL);
	if (IS_ERR(bh)) {
		dev_warn(vmem->parent, "cannot open %s for SSD size: %ld\n",
			 vmem_nvme_dev, PTR_ERR(bh));
		return 0;
	}

	size = bdev_nr_sectors(bh->bdev) << SECTOR_SHIFT;
	bdev_release(bh);
#endif

	dev_info(vmem->parent, "detected SSD %s size: %llu bytes\n",
		 vmem_nvme_dev, (unsigned long long)size);
	return size;
}

static int vmem_open_bdev(struct vmem_dev *vmem)
{
	if (vmem->bdev_file)
		return 0;
	if (!vmem_nvme_dev || !vmem_nvme_dev[0])
		return -ENODEV;
	vmem->bdev_file = bdev_file_open_by_path(vmem_nvme_dev, BLK_OPEN_READ,
						 vmem, NULL);
	if (IS_ERR(vmem->bdev_file)) {
		int ret = PTR_ERR(vmem->bdev_file);

		vmem->bdev_file = NULL;
		dev_err(vmem->parent, "cannot open %s for BAR fill: %d\n",
			vmem_nvme_dev, ret);
		return ret;
	}
	return 0;
}

static int vmem_slot_fill_bdev(struct vmem_dev *vmem, unsigned long slot_idx,
			       u64 ssd_block)
{
	void *bounce;
	void *dst;
	loff_t pos = ssd_block;
	ssize_t n;

	if (!vmem->bdev_file || !vmem->bar_map)
		return -ENODEV;
	bounce = vmalloc(VMEM_CACHE_BLOCK_SIZE);
	if (!bounce)
		return -ENOMEM;
	n = kernel_read(vmem->bdev_file, bounce, VMEM_CACHE_BLOCK_SIZE, &pos);
	if (n != (ssize_t)VMEM_CACHE_BLOCK_SIZE) {
		vfree(bounce);
		return n < 0 ? (int)n : -EIO;
	}
	dst = (u8 *)vmem->bar_map + ((u64)slot_idx << VMEM_CACHE_BLOCK_SHIFT);
	memcpy_toio(dst, bounce, VMEM_CACHE_BLOCK_SIZE);
	wmb();
	if (slot_idx == 0 || ssd_block == 429496729600ull) {
		u64 first = 0, back = 0;

		memcpy(&first, bounce, 8);
		memcpy_fromio(&back, dst, 8);
		pr_info("vmem: bdev fill slot=%lu ssd=%llu bounce=0x%llx bar=0x%llx\n",
			slot_idx, (unsigned long long)ssd_block,
			(unsigned long long)first, (unsigned long long)back);
	}
	vfree(bounce);
	return 0;
}

static int vmem_slot_fill(struct vmem_dev *vmem, unsigned long slot_idx,
			  u64 ssd_block)
{
	u64 bar_addr = vmem->bar_phys +
		       ((u64)slot_idx << VMEM_CACHE_BLOCK_SHIFT);

	if (vmem->hps_ok)
		return shell_driver_hps_submit(HPS_PAGE_FETCH, ssd_block,
					       bar_addr, VMEM_CACHE_BLOCK_SIZE,
					       NULL);
	return vmem_slot_fill_bdev(vmem, slot_idx, ssd_block);
}

/* --- page cache --- */

static int vmem_cache_init(struct vmem_dev *vmem)
{
	struct vmem_cache *c = &vmem->cache;
	unsigned long i;

	c->nr_slots = vmem->bar_size >> VMEM_CACHE_BLOCK_SHIFT;
	c->slots = kvmalloc_array(c->nr_slots, sizeof(*c->slots), GFP_KERNEL);
	if (!c->slots)
		return -ENOMEM;

	xa_init(&c->xa);
	INIT_LIST_HEAD(&c->lru);
	INIT_LIST_HEAD(&c->free_list);
	mutex_init(&c->io_lock);
	spin_lock_init(&c->lock);

	for (i = 0; i < c->nr_slots; i++) {
		c->slots[i].ssd_block = VMEM_SLOT_FREE;
		c->slots[i].dirty = false;
		INIT_LIST_HEAD(&c->slots[i].node);
		list_add_tail(&c->slots[i].node, &c->free_list);
	}

	return 0;
}

static void vmem_cache_writeback_all(struct vmem_dev *vmem)
{
	struct vmem_cache *c = &vmem->cache;
	unsigned long i;

	mutex_lock(&c->io_lock);
	for (i = 0; i < c->nr_slots; i++) {
		struct vmem_cache_slot *slot = &c->slots[i];

		if (slot->ssd_block == VMEM_SLOT_FREE || !slot->dirty)
			continue;

		shell_driver_hps_submit(HPS_PAGE_WRITEBACK,
					vmem->bar_phys + (i << VMEM_CACHE_BLOCK_SHIFT),
					slot->ssd_block,
					VMEM_CACHE_BLOCK_SIZE, NULL);
		slot->dirty = false;
	}
	mutex_unlock(&c->io_lock);
}

static void vmem_cache_destroy(struct vmem_dev *vmem)
{
	struct vmem_cache *c = &vmem->cache;

	if (!c->slots)
		return;

	vmem_cache_writeback_all(vmem);
	xa_destroy(&c->xa);
	kvfree(c->slots);
	c->slots = NULL;
}

/*
 * Allocate a free BAR slot. If none free, evict the LRU entry.
 * Caller must hold cache->io_lock.
 */
static int vmem_cache_alloc_slot(struct vmem_dev *vmem, unsigned long *slot_idx)
{
	struct vmem_cache *c = &vmem->cache;
	struct vmem_cache_slot *slot;
	u64 bar_addr;

	spin_lock(&c->lock);

	/* Try free list */
	if (!list_empty(&c->free_list)) {
		slot = list_first_entry(&c->free_list,
					struct vmem_cache_slot, node);
		list_del_init(&slot->node);
		spin_unlock(&c->lock);
		*slot_idx = slot - c->slots;
		return 0;
	}

	/* Evict LRU */
	if (list_empty(&c->lru)) {
		spin_unlock(&c->lock);
		return -ENOMEM;
	}

	slot = list_first_entry(&c->lru, struct vmem_cache_slot, node);
	list_del_init(&slot->node);
	spin_unlock(&c->lock);

	*slot_idx = slot - c->slots;

	/* Zap any PTEs mapping the old block — uses i_mmap_rwsem, not mmap_lock */
	if (vmem->mapping)
		unmap_mapping_range(vmem->mapping, slot->ssd_block,
				    VMEM_CACHE_BLOCK_SIZE, 0);

	/* Writeback dirty data to SSD */
	if (slot->dirty) {
		bar_addr = vmem->bar_phys +
			   ((u64)*slot_idx << VMEM_CACHE_BLOCK_SHIFT);
		shell_driver_hps_submit(HPS_PAGE_WRITEBACK, bar_addr,
					slot->ssd_block,
					VMEM_CACHE_BLOCK_SIZE, NULL);
	}

	/* Remove old XArray entry */
	xa_erase(&c->xa, slot->ssd_block >> VMEM_CACHE_BLOCK_SHIFT);
	slot->ssd_block = VMEM_SLOT_FREE;
	slot->dirty = false;

	return 0;
}

static void vmem_cache_free_slot(struct vmem_dev *vmem, unsigned long slot_idx)
{
	struct vmem_cache *c = &vmem->cache;
	struct vmem_cache_slot *slot = &c->slots[slot_idx];

	slot->ssd_block = VMEM_SLOT_FREE;
	slot->dirty = false;

	spin_lock(&c->lock);
	list_add(&slot->node, &c->free_list);
	spin_unlock(&c->lock);
}

static u32 vmem_prefetch_clamp_depth(u32 depth)
{
	return min_t(u32, depth, VMEM_PREFETCH_MAX_DEPTH);
}

static int vmem_prefetch_block(struct vmem_dev *vmem, u64 ssd_block)
{
	struct vmem_cache *c = &vmem->cache;
	struct vmem_cache_slot *slot;
	unsigned long slot_idx;
	u64 ssd_bi;
	u64 bar_addr;
	void *entry;
	int ret;

	if (!vmem)
		return -ENODEV;
	if (ssd_block >= vmem->ssd_size)
		return 0;

	ssd_block &= ~(u64)VMEM_CACHE_BLOCK_MASK;
	if (vmem->hps_ok) {
		ret = shell_driver_write_prefetch_hint(ssd_block);
		if (ret)
			return ret;
	}

	if (!vmem->cached)
		return 0;

	ssd_bi = ssd_block >> VMEM_CACHE_BLOCK_SHIFT;
	mutex_lock(&c->io_lock);

	entry = xa_load(&c->xa, ssd_bi);
	if (entry) {
		slot_idx = (unsigned long)entry - 1;
		spin_lock(&c->lock);
		list_move_tail(&c->slots[slot_idx].node, &c->lru);
		spin_unlock(&c->lock);
		mutex_unlock(&c->io_lock);
		return 0;
	}

	ret = vmem_cache_alloc_slot(vmem, &slot_idx);
	if (ret) {
		mutex_unlock(&c->io_lock);
		return ret;
	}

	bar_addr = vmem->bar_phys + ((u64)slot_idx << VMEM_CACHE_BLOCK_SHIFT);
	(void)bar_addr;
	ret = vmem_slot_fill(vmem, slot_idx, ssd_block);
	if (ret) {
		vmem_cache_free_slot(vmem, slot_idx);
		mutex_unlock(&c->io_lock);
		return ret;
	}

	slot = &c->slots[slot_idx];
	slot->ssd_block = ssd_block;
	slot->dirty = false;
	xa_store(&c->xa, ssd_bi, (void *)(slot_idx + 1), GFP_KERNEL);

	spin_lock(&c->lock);
	list_add_tail(&slot->node, &c->lru);
	spin_unlock(&c->lock);

	mutex_unlock(&c->io_lock);
	return 0;
}

static int vmem_prefetch_batch(struct vmem_dev *vmem, const u64 *offsets,
			       u32 count)
{
	u32 i;
	int ret;

	if (!vmem)
		return -ENODEV;
	if (!count)
		return 0;
	if (count > VMEM_BATCH_MAX)
		count = VMEM_BATCH_MAX;

	for (i = 0; i < count; i++) {
		u64 off = offsets[i];
		u64 blk = off & ~(u64)VMEM_CACHE_BLOCK_MASK;
		u32 j;
		bool dup = false;

		if (off >= vmem->ssd_size)
			continue;
		for (j = 0; j < i; j++) {
			if ((offsets[j] & ~(u64)VMEM_CACHE_BLOCK_MASK) == blk) {
				dup = true;
				break;
			}
		}
		if (dup)
			continue;
		ret = vmem_prefetch_block(vmem, blk);
		if (ret)
			return ret;
	}
	return 0;
}

static int vmem_prefetch_range(struct vmem_dev *vmem, u64 offset, u64 length)
{
	u64 block;
	u64 end;
	int ret;

	if (!vmem)
		return -ENODEV;
	if (offset >= vmem->ssd_size)
		return -EINVAL;
	if (!length)
		length = VMEM_CACHE_BLOCK_SIZE;
	if (length > vmem->ssd_size - offset)
		length = vmem->ssd_size - offset;

	block = offset & ~(u64)VMEM_CACHE_BLOCK_MASK;
	end = offset + length;
	while (block < end) {
		ret = vmem_prefetch_block(vmem, block);
		if (ret)
			return ret;
		if (block > U64_MAX - VMEM_CACHE_BLOCK_SIZE)
			break;
		block += VMEM_CACHE_BLOCK_SIZE;
	}

	return 0;
}

static void vmem_prefetch_after_miss(struct vmem_dev *vmem, u64 ssd_block)
{
	u32 policy;
	u32 depth;
	u64 step = VMEM_CACHE_BLOCK_SIZE;
	u64 block;
	u32 i;
	int ret;

	ret = shell_driver_get_prefetch_policy(&policy, &depth);
	if (ret || policy == VMEM_PREFETCH_OFF)
		return;
	depth = vmem_prefetch_clamp_depth(depth);
	if (!depth)
		return;

	if (policy == VMEM_PREFETCH_STRIDE || policy == VMEM_PREFETCH_ADAPTIVE) {
		spin_lock(&vmem->prefetch_lock);
		if (vmem->prefetch_last_block != VMEM_PREFETCH_INVALID_BLOCK &&
		    ssd_block > vmem->prefetch_last_block) {
			u64 delta = ssd_block - vmem->prefetch_last_block;

			if (delta && IS_ALIGNED(delta, VMEM_CACHE_BLOCK_SIZE)) {
				if (policy != VMEM_PREFETCH_ADAPTIVE ||
				    !vmem->prefetch_last_stride ||
				    vmem->prefetch_last_stride == delta)
					step = delta;
				vmem->prefetch_last_stride = delta;
			}
		}
		vmem->prefetch_last_block = ssd_block;
		spin_unlock(&vmem->prefetch_lock);
	}

	block = ssd_block + step;
	for (i = 0; i < depth && block < vmem->ssd_size; i++) {
		ret = vmem_prefetch_block(vmem, block);
		if (ret)
			return;
		if (block > U64_MAX - step)
			break;
		block += step;
	}
}

/* Slow path: cache miss — fetch a 2 MB block from SSD into a BAR slot. */
static int vmem_cache_miss(struct vmem_dev *vmem, u64 ssd_block,
			   unsigned long *slot_idx)
{
	struct vmem_cache *c = &vmem->cache;
	u64 ssd_bi = ssd_block >> VMEM_CACHE_BLOCK_SHIFT;
	struct vmem_cache_slot *slot;
	u64 bar_addr;
	void *entry;
	int ret;

	mutex_lock(&c->io_lock);

	/* Re-check: another thread may have fetched while we waited */
	entry = xa_load(&c->xa, ssd_bi);
	if (entry) {
		*slot_idx = (unsigned long)entry - 1;
		spin_lock(&c->lock);
		list_move_tail(&c->slots[*slot_idx].node, &c->lru);
		spin_unlock(&c->lock);
		mutex_unlock(&c->io_lock);
		return 0;
	}

	ret = vmem_cache_alloc_slot(vmem, slot_idx);
	if (ret) {
		mutex_unlock(&c->io_lock);
		return ret;
	}

	/* Fetch 2 MB from SSD into BAR (HPS if live, else nvmex bdev). */
	bar_addr = vmem->bar_phys + ((u64)*slot_idx << VMEM_CACHE_BLOCK_SHIFT);
	(void)bar_addr;
	ret = vmem_slot_fill(vmem, *slot_idx, ssd_block);
	if (ret) {
		vmem_cache_free_slot(vmem, *slot_idx);
		mutex_unlock(&c->io_lock);
		return ret;
	}

	slot = &c->slots[*slot_idx];
	slot->ssd_block = ssd_block;
	slot->dirty = false;
	xa_store(&c->xa, ssd_bi, (void *)(*slot_idx + 1), GFP_KERNEL);

	spin_lock(&c->lock);
	list_add_tail(&slot->node, &c->lru);
	spin_unlock(&c->lock);

	mutex_unlock(&c->io_lock);
	return 0;
}

/*
 * Look up ssd_block in the cache.  On hit, promote to MRU and return the
 * slot index.  On miss, fall through to vmem_cache_miss().
 */
static int vmem_cache_fetch(struct vmem_dev *vmem, u64 ssd_block,
			    unsigned long *slot_idx)
{
	struct vmem_cache *c = &vmem->cache;
	u64 ssd_bi = ssd_block >> VMEM_CACHE_BLOCK_SHIFT;
	void *entry;
	int ret;

	entry = xa_load(&c->xa, ssd_bi);
	if (entry) {
		*slot_idx = (unsigned long)entry - 1;
		spin_lock(&c->lock);
		list_move_tail(&c->slots[*slot_idx].node, &c->lru);
		spin_unlock(&c->lock);
		return 0;
	}

	ret = vmem_cache_miss(vmem, ssd_block, slot_idx);
	if (!ret)
		vmem_prefetch_after_miss(vmem, ssd_block);
	return ret;
}

/* --- DAX / KMEM setup --- */

static int vmem_setup_dax(struct vmem_dev *vmem)
{
	int ret;

	if (vmem->cached) {
		/*
		 * Cached mode: the BAR is a window over the full SSD.
		 * We manage it as a page cache; no devm_memremap_pages needed
		 * because vmf_insert_pfn works with raw PFNs.
		 */
		ret = vmem_cache_init(vmem);
		if (ret)
			return ret;

		dev_info(vmem->parent,
			 "page cache: %lu × %lu KB slots over %llu GB SSD\n",
			 vmem->cache.nr_slots,
			 VMEM_CACHE_BLOCK_SIZE >> 10,
			 (unsigned long long)(vmem->ssd_size >> 30));
		return 0;
	}

	/* Direct mode: BAR == SSD, create ZONE_DEVICE struct pages */
	vmem->pgmap.type = MEMORY_DEVICE_GENERIC;
	vmem->pgmap.nr_range = 1;
	vmem->pgmap.range.start = vmem->bar_phys;
	vmem->pgmap.range.end = vmem->bar_phys + vmem->bar_size - 1;
	vmem->pgmap.owner = vmem;

	vmem->pgmap_addr = memremap_pages(&vmem->pgmap, vmem->target_nid);
	if (IS_ERR(vmem->pgmap_addr))
		return PTR_ERR(vmem->pgmap_addr);

	return 0;
}

static int vmem_setup_kmem(struct vmem_dev *vmem)
{
	unsigned long block_size;
	int ret;

	block_size = memory_block_size_bytes();
	if (!block_size)
		return -EINVAL;
	if (!IS_ALIGNED(vmem->bar_phys, block_size) ||
	    !IS_ALIGNED(vmem->bar_size, block_size)) {
		dev_err(vmem->parent,
			"BAR0 0x%llx+0x%llx must align to memory block size 0x%lx\n",
			(unsigned long long)vmem->bar_phys,
			(unsigned long long)vmem->bar_size, block_size);
		return -EINVAL;
	}

	ret = add_memory_driver_managed(vmem->target_nid, vmem->bar_phys,
					vmem->bar_size,
					vmem->in_cxl_window ? "CXL vmem" : "vmem",
					MHP_NONE);
	if (ret)
		return ret;

	vmem->kmem_active = true;
	return 0;
}

static void vmem_teardown_mode(struct vmem_dev *vmem)
{
	int ret;

	if (vmem->cached)
		vmem_cache_destroy(vmem);

	if (vmem->pgmap_addr) {
		memunmap_pages(&vmem->pgmap);
		vmem->pgmap_addr = NULL;
	}

	if (!vmem->kmem_active)
		return;

	ret = offline_and_remove_memory(vmem->bar_phys, vmem->bar_size);
	if (ret)
		dev_err(vmem->parent,
			"failed to offline/remove kmem range 0x%llx+0x%llx: %d\n",
			(unsigned long long)vmem->bar_phys,
			(unsigned long long)vmem->bar_size, ret);
	else
		vmem->kmem_active = false;
}

/* --- sysfs attributes on /sys/class/vmem/vmemN/ --- */

static ssize_t size_show(struct device *dev, struct device_attribute *attr,
			 char *buf)
{
	struct vmem_dev *vmem = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%llu\n", (unsigned long long)vmem->bar_size);
}
static DEVICE_ATTR_RO(size);

static ssize_t ssd_size_show(struct device *dev, struct device_attribute *attr,
			     char *buf)
{
	struct vmem_dev *vmem = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%llu\n", (unsigned long long)vmem->ssd_size);
}
static DEVICE_ATTR_RO(ssd_size);

static ssize_t phys_addr_show(struct device *dev, struct device_attribute *attr,
			      char *buf)
{
	struct vmem_dev *vmem = dev_get_drvdata(dev);

	return sysfs_emit(buf, "0x%llx\n", (unsigned long long)vmem->bar_phys);
}
static DEVICE_ATTR_RO(phys_addr);

static ssize_t vmem_mode_show(struct device *dev, struct device_attribute *attr,
			      char *buf)
{
	struct vmem_dev *vmem = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%s\n", vmem_mode_name(vmem->mode));
}
static DEVICE_ATTR(mode, 0444, vmem_mode_show, NULL);

static ssize_t target_nid_show(struct device *dev, struct device_attribute *attr,
			       char *buf)
{
	struct vmem_dev *vmem = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%d\n", vmem->target_nid);
}
static DEVICE_ATTR_RO(target_nid);

static ssize_t cxl_window_show(struct device *dev, struct device_attribute *attr,
			       char *buf)
{
	struct vmem_dev *vmem = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%d\n", vmem->in_cxl_window ? 1 : 0);
}
static DEVICE_ATTR_RO(cxl_window);

static ssize_t cached_show(struct device *dev, struct device_attribute *attr,
			   char *buf)
{
	struct vmem_dev *vmem = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%d\n", vmem->cached ? 1 : 0);
}
static DEVICE_ATTR_RO(cached);

static const char *vmem_prefetch_name(u32 policy)
{
	switch (policy) {
	case VMEM_PREFETCH_OFF:        return "off";
	case VMEM_PREFETCH_SEQUENTIAL: return "sequential";
	case VMEM_PREFETCH_STRIDE:     return "stride";
	case VMEM_PREFETCH_ADAPTIVE:   return "adaptive";
	default:                       return "unknown";
	}
}

static ssize_t prefetch_policy_show(struct device *dev,
				    struct device_attribute *attr, char *buf)
{
	u32 policy, depth;
	int ret;

	ret = shell_driver_get_prefetch_policy(&policy, &depth);
	if (ret)
		return ret;

	return sysfs_emit(buf, "%s (depth=%u)\n",
			  vmem_prefetch_name(policy), depth);
}

static ssize_t prefetch_policy_store(struct device *dev,
				     struct device_attribute *attr,
				     const char *buf, size_t count)
{
	char name[32];
	u32 policy;
	u32 depth = 4;
	int parsed;
	int ret;

	parsed = sscanf(buf, "%31s %u", name, &depth);
	if (parsed < 1)
		return -EINVAL;

	if (!strcmp(name, "off"))
		policy = VMEM_PREFETCH_OFF;
	else if (!strcmp(name, "sequential"))
		policy = VMEM_PREFETCH_SEQUENTIAL;
	else if (!strcmp(name, "stride"))
		policy = VMEM_PREFETCH_STRIDE;
	else if (!strcmp(name, "adaptive"))
		policy = VMEM_PREFETCH_ADAPTIVE;
	else
		return -EINVAL;

	if (policy == VMEM_PREFETCH_OFF)
		depth = 0;
	else
		depth = vmem_prefetch_clamp_depth(depth);

	ret = shell_driver_set_prefetch_policy(policy, depth);
	if (ret)
		return ret;

	return count;
}
static DEVICE_ATTR_RW(prefetch_policy);

static ssize_t prefetch_hint_store(struct device *dev,
				   struct device_attribute *attr,
				   const char *buf, size_t count)
{
	struct vmem_dev *vmem = dev_get_drvdata(dev);
	u64 offset;
	u64 length = VMEM_CACHE_BLOCK_SIZE;
	int parsed;
	int ret;

	parsed = sscanf(buf, "%llx %llx", &offset, &length);
	if (parsed < 1)
		return -EINVAL;

	ret = vmem_prefetch_range(vmem, offset, length);
	if (ret)
		return ret;

	return count;
}
static DEVICE_ATTR_WO(prefetch_hint);

static struct attribute *vmem_dev_attrs[] = {
	&dev_attr_size.attr,
	&dev_attr_ssd_size.attr,
	&dev_attr_phys_addr.attr,
	&dev_attr_mode.attr,
	&dev_attr_target_nid.attr,
	&dev_attr_cxl_window.attr,
	&dev_attr_cached.attr,
	&dev_attr_prefetch_policy.attr,
	&dev_attr_prefetch_hint.attr,
	NULL,
};
ATTRIBUTE_GROUPS(vmem_dev);

/* --- chrdev --- */

static int vmem_add_chrdev(struct vmem_dev *vmem)
{
	int ret;

	vmem->minor = ida_alloc_max(&vmem_minor_ida, VMEM_MAX_MINORS - 1,
				    GFP_KERNEL);
	if (vmem->minor < 0)
		return vmem->minor;

	vmem->devno = MKDEV(MAJOR(vmem_base_dev), vmem->minor);

	cdev_init(&vmem->cdev, &vmem_fops);
	vmem->cdev.owner = THIS_MODULE;

	ret = cdev_add(&vmem->cdev, vmem->devno, 1);
	if (ret)
		goto err_minor;

	vmem->cdev_dev = device_create(vmem_class, vmem->parent, vmem->devno,
				       vmem, "vmem%d", vmem->minor);
	if (IS_ERR(vmem->cdev_dev)) {
		ret = PTR_ERR(vmem->cdev_dev);
		vmem->cdev_dev = NULL;
		goto err_cdev;
	}

	return 0;

err_cdev:
	cdev_del(&vmem->cdev);
err_minor:
	ida_free(&vmem_minor_ida, vmem->minor);
	vmem->minor = -1;
	vmem->devno = 0;
	return ret;
}

static void vmem_del_chrdev(struct vmem_dev *vmem)
{
	if (vmem->cdev_dev)
		device_destroy(vmem_class, vmem->devno);
	if (vmem->devno)
		cdev_del(&vmem->cdev);
	if (vmem->minor >= 0)
		ida_free(&vmem_minor_ida, vmem->minor);

	vmem->cdev_dev = NULL;
	vmem->devno = 0;
	vmem->minor = -1;
}

/* --- file operations --- */

static int vmem_open(struct inode *inode, struct file *file)
{
	struct vmem_dev *vmem;

	vmem = container_of(inode->i_cdev, struct vmem_dev, cdev);
	file->private_data = vmem;

	/* Save the address_space so we can unmap_mapping_range on eviction */
	if (!vmem->mapping)
		vmem->mapping = inode->i_mapping;

	return nonseekable_open(inode, file);
}

static vm_fault_t vmem_vm_fault(struct vm_fault *vmf)
{
	struct vm_area_struct *vma = vmf->vma;
	struct vmem_dev *vmem = vma->vm_private_data;
	unsigned long addr = vmf->address & PAGE_MASK;
	u64 ssd_offset;
	unsigned long bar_pfn;

	if (!vmem || vmem->mode != VMEM_MODE_DAX)
		return VM_FAULT_SIGBUS;

	ssd_offset = ((u64)vma->vm_pgoff << PAGE_SHIFT) + (addr - vma->vm_start);

	if (ssd_offset >= vmem->ssd_size)
		return VM_FAULT_SIGBUS;

	if (vmem->cached) {
		u64 ssd_block = ssd_offset & ~(u64)VMEM_CACHE_BLOCK_MASK;
		u64 off_in_blk = ssd_offset & VMEM_CACHE_BLOCK_MASK;
		unsigned long slot_idx;
		int ret;

		ret = vmem_cache_fetch(vmem, ssd_block, &slot_idx);
		if (ret)
			return VM_FAULT_SIGBUS;

		/* Mark dirty if the VMA allows writes */
		if (vma->vm_flags & VM_WRITE)
			vmem->cache.slots[slot_idx].dirty = true;

		bar_pfn = (vmem->bar_phys >> PAGE_SHIFT) +
			  (slot_idx << VMEM_CACHE_ORDER) +
			  (off_in_blk >> PAGE_SHIFT);
	} else {
		/* Direct mode: SSD offset == BAR offset */
		if (ssd_offset >= vmem->bar_size)
			return VM_FAULT_SIGBUS;

		bar_pfn = (vmem->bar_phys >> PAGE_SHIFT) +
			  (ssd_offset >> PAGE_SHIFT);
	}

	return vmf_insert_pfn(vma, addr, bar_pfn);
}

static int vmem_mmap(struct file *file, struct vm_area_struct *vma)
{
	struct vmem_dev *vmem = file->private_data;
	u64 offset = (u64)vma->vm_pgoff << PAGE_SHIFT;
	u64 length = vma->vm_end - vma->vm_start;
	u64 limit;

	if (!vmem || vmem->mode != VMEM_MODE_DAX)
		return -ENODEV;

	/* In cached mode we don't need pgmap_addr; in direct mode we do */
	if (!vmem->cached && !vmem->pgmap_addr)
		return -ENODEV;

	/* Addressable limit: SSD size in cached mode, BAR size in direct mode */
	limit = vmem->cached ? vmem->ssd_size : vmem->bar_size;
	if (offset > limit || length > limit - offset)
		return -EINVAL;

	vma->vm_private_data = vmem;
	vma->vm_ops = &vmem_vm_ops;
	vm_flags_set(vma, VM_IO | VM_PFNMAP | VM_DONTEXPAND | VM_DONTDUMP);
	vma->vm_page_prot = pgprot_writecombine(vma->vm_page_prot);

	return 0;
}

static int vmem_fsync(struct file *file, loff_t start, loff_t end, int datasync)
{
	struct vmem_dev *vmem = file->private_data;

	if (!vmem || !vmem->cached)
		return 0;

	vmem_cache_writeback_all(vmem);
	return 0;
}

static long vmem_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct vmem_dev *vmem = file->private_data;
	void __user *argp = (void __user *)arg;

	switch (cmd) {
	case VMEM_IOC_HPS_SUBMIT:
	{
		struct vmem_hps_cmd hps_cmd;
		u64 src;
		u64 dst;
		int ret;

		if (!vmem)
			return -ENODEV;
		if (copy_from_user(&hps_cmd, argp, sizeof(hps_cmd)))
			return -EFAULT;

		ret = vmem_validate_bar_range(vmem, hps_cmd.src_offset,
					      hps_cmd.length);
		if (ret)
			return ret;
		ret = vmem_validate_bar_range(vmem, hps_cmd.dst_offset,
					      hps_cmd.length);
		if (ret)
			return ret;

		src = vmem->bar_phys + hps_cmd.src_offset;
		dst = vmem->bar_phys + hps_cmd.dst_offset;

		ret = shell_driver_hps_submit(hps_cmd.opcode, src, dst,
					      hps_cmd.length,
					      &hps_cmd.result);
		if (ret)
			return ret;

		if (copy_to_user(argp, &hps_cmd, sizeof(hps_cmd)))
			return -EFAULT;
		return 0;
	}
	case VMEM_IOC_GET_INFO:
	{
		struct vmem_info info = {
			.bar_phys = vmem ? vmem->bar_phys : 0,
			.bar_size = vmem ? vmem->bar_size : 0,
			.ssd_size = vmem ? vmem->ssd_size : 0,
			.mode = vmem ? vmem->mode : VMEM_MODE_OFF,
			.numa_node = vmem && numa_valid_node(vmem->target_nid) ?
				     vmem->target_nid : VMEM_NUMA_NODE_NONE,
			.flags = vmem ? vmem->flags : 0,
		};

		if (copy_to_user(argp, &info, sizeof(info)))
			return -EFAULT;
		return 0;
	}
	case VMEM_IOC_SET_PREFETCH:
	{
		struct vmem_prefetch_cfg cfg;

		if (copy_from_user(&cfg, argp, sizeof(cfg)))
			return -EFAULT;
		if (cfg.policy > VMEM_PREFETCH_ADAPTIVE)
			return -EINVAL;
		cfg.depth = cfg.policy == VMEM_PREFETCH_OFF ? 0 :
			    vmem_prefetch_clamp_depth(cfg.depth);
		return shell_driver_set_prefetch_policy(cfg.policy, cfg.depth);
	}
	case VMEM_IOC_GET_PREFETCH:
	{
		struct vmem_prefetch_cfg cfg;
		int ret;

		ret = shell_driver_get_prefetch_policy(&cfg.policy, &cfg.depth);
		if (ret)
			return ret;
		if (copy_to_user(argp, &cfg, sizeof(cfg)))
			return -EFAULT;
		return 0;
	}
	case VMEM_IOC_PREFETCH_HINT:
	{
		struct vmem_prefetch_hint hint;

		if (!vmem)
			return -ENODEV;
		if (copy_from_user(&hint, argp, sizeof(hint)))
			return -EFAULT;
		return vmem_prefetch_range(vmem, hint.ssd_offset, hint.length);
	}
	case VMEM_IOC_PREFETCH_LOGICAL:
	{
		struct vmem_logical_range range;

		if (!vmem)
			return -ENODEV;
		if (copy_from_user(&range, argp, sizeof(range)))
			return -EFAULT;
		return vmem_prefetch_range(vmem, range.logical_offset,
					   range.length);
	}
	case VMEM_IOC_PREFETCH_BATCH:
	{
		struct vmem_batch_prefetch batch;

		if (!vmem)
			return -ENODEV;
		if (copy_from_user(&batch, argp, sizeof(batch)))
			return -EFAULT;
		return vmem_prefetch_batch(vmem, batch.offsets, batch.count);
	}
	default:
		return -ENOTTY;
	}
}

/* --- nvmex BAR consumer --- */

static int vmem_create_from_nvmex_bar(void)
{
	struct vmem_bar_info bar;
	struct vmem_dev *vmem;
	u32 hps_status;
	int ret;

	ret = shell_driver_get_vmem_bar(&bar);
	if (ret)
		return ret;
	if (!bar.size) {
		ret = -ENODEV;
		goto err_put_bar;
	}

	vmem = kzalloc(sizeof(*vmem), GFP_KERNEL);
	if (!vmem) {
		ret = -ENOMEM;
		goto err_put_bar;
	}

	vmem->parent = bar.dev;
	vmem->minor = -1;
	vmem->bar_phys = bar.phys;
	vmem->bar_size = bar.size;
	vmem->provider_nid = bar.numa_node;
	vmem->flags = bar.flags | VMEM_INFO_F_NVMEX_BAR;
	spin_lock_init(&vmem->prefetch_lock);
	vmem->prefetch_last_block = VMEM_PREFETCH_INVALID_BLOCK;

	ret = vmem_parse_mode(vmem_mode_param, &vmem->mode);
	if (ret) {
		dev_err(vmem->parent, "invalid mode '%s'\n", vmem_mode_param);
		goto err_free;
	}
	if (!IS_ALIGNED(vmem->bar_phys, PAGE_SIZE) ||
	    !IS_ALIGNED(vmem->bar_size, PAGE_SIZE)) {
		ret = -EINVAL;
		dev_err(vmem->parent, "BAR0 0x%llx+0x%llx is not page aligned\n",
			(unsigned long long)vmem->bar_phys,
			(unsigned long long)vmem->bar_size);
		goto err_free;
	}

	vmem->target_nid = vmem_pick_target_nid(vmem);
	vmem->in_cxl_window = vmem_in_cxl_window(vmem->bar_phys, vmem->bar_size);
	if (vmem->in_cxl_window)
		vmem->flags |= VMEM_INFO_F_CXL_WINDOW;

	/*
	 * Try reading SSD size from the mem2nvme/HPS register, fall back to a
	 * block-device query, then expose the BAR size directly.
	 */
	vmem->ssd_size = shell_driver_read_ssd_size();
	if (!vmem->ssd_size)
		vmem->ssd_size = vmem_detect_ssd_size(vmem);
	if (!vmem->ssd_size)
		vmem->ssd_size = vmem->bar_size;
	vmem->cached = vmem->ssd_size > vmem->bar_size;
	if (vmem->cached) {
		ret = shell_driver_hps_status(&hps_status);
		vmem->hps_ok = !ret;
		if (!vmem->hps_ok) {
			dev_warn(vmem->parent,
				 "HPS unavailable (%d); BAR window filled from %s\n",
				 ret, vmem_nvme_dev[0] ? vmem_nvme_dev : "(none)");
			ret = vmem_open_bdev(vmem);
			if (ret)
				goto err_free;
			/*
			 * memremap of the 32 GiB FPGA BAR hangs this board
			 * (PCI completion timeout). Stay off it unless the
			 * operator explicitly armed allow_hps_mmio.
			 */
			if (!shell_driver_hps_mmio_allowed()) {
				dev_warn(vmem->parent,
					 "skip 32GiB BAR memremap (allow_hps_mmio=0)\n");
				vmem->bar_map = NULL;
			} else {
				vmem->bar_map = memremap(vmem->bar_phys,
							 vmem->bar_size,
							 MEMREMAP_WC);
				if (!vmem->bar_map) {
					ret = -ENOMEM;
					goto err_free;
				}
			}
		}
	}

	switch (vmem->mode) {
	case VMEM_MODE_DAX:
		ret = vmem_setup_dax(vmem);
		if (ret)
			goto err_free;
		break;
	case VMEM_MODE_KMEM:
		ret = vmem_setup_kmem(vmem);
		if (ret)
			goto err_free;
		break;
	case VMEM_MODE_OFF:
		break;
	default:
		ret = -EINVAL;
		goto err_free;
	}

	ret = vmem_add_chrdev(vmem);
	if (ret)
		goto err_mode;

	vmem_global = vmem;
	dev_info(vmem->parent,
		 "nvmex BAR 0x%llx+0x%llx exposed in %s mode as /dev/vmem%d (nid %d%s%s)\n",
		 (unsigned long long)vmem->bar_phys,
		 (unsigned long long)vmem->bar_size, vmem_mode_name(vmem->mode),
		 vmem->minor, vmem->target_nid,
		 vmem->in_cxl_window ? ", CXL window" : "",
		 vmem->cached ? (vmem->hps_ok ? ", cached-hps" : ", cached-bdev") : "");
	if (vmem->ssd_size != vmem->bar_size)
		dev_info(vmem->parent, "SSD backing size: %llu GB\n",
			 (unsigned long long)(vmem->ssd_size >> 30));
	if (vmem->mode == VMEM_MODE_KMEM)
		dev_info(vmem->parent,
			 "kmem range added; online memory via sysfs if auto-online is disabled\n");

	return 0;

err_mode:
	vmem_teardown_mode(vmem);
err_free:
	if (vmem->bar_map)
		memunmap(vmem->bar_map);
	if (vmem->bdev_file)
		fput(vmem->bdev_file);
	kfree(vmem);
err_put_bar:
	shell_driver_put_vmem_bar(bar.dev);
	return ret;
}

static void vmem_destroy(struct vmem_dev *vmem)
{
	if (!vmem)
		return;

	vmem_global = NULL;
	vmem_del_chrdev(vmem);
	vmem_teardown_mode(vmem);
	if (vmem->bar_map) {
		memunmap(vmem->bar_map);
		vmem->bar_map = NULL;
	}
	if (vmem->bdev_file) {
		fput(vmem->bdev_file);
		vmem->bdev_file = NULL;
	}
	shell_driver_put_vmem_bar(vmem->parent);
	kfree(vmem);
}

static int __init vmem_init(void)
{
	int ret;

	ret = alloc_chrdev_region(&vmem_base_dev, 0, VMEM_MAX_MINORS,
				  VMEM_DRIVER_NAME);
	if (ret)
		return ret;

	vmem_class = class_create(VMEM_DRIVER_NAME);
	if (IS_ERR(vmem_class)) {
		ret = PTR_ERR(vmem_class);
		unregister_chrdev_region(vmem_base_dev, VMEM_MAX_MINORS);
		return ret;
	}
	vmem_class->dev_groups = vmem_dev_groups;

	ret = vmem_create_from_nvmex_bar();
	if (ret) {
		class_destroy(vmem_class);
		unregister_chrdev_region(vmem_base_dev, VMEM_MAX_MINORS);
		return ret;
	}

	return 0;
}

static void __exit vmem_exit(void)
{
	vmem_destroy(vmem_global);
	class_destroy(vmem_class);
	unregister_chrdev_region(vmem_base_dev, VMEM_MAX_MINORS);
	ida_destroy(&vmem_minor_ida);
}

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("nvmex BAR-backed vmem device");
MODULE_VERSION("1.0");
module_init(vmem_init);
module_exit(vmem_exit);
