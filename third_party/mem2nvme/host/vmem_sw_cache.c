// SPDX-License-Identifier: GPL-2.0

#include <linux/slab.h>
#include <linux/overflow.h>
#include <linux/highmem.h>
#include <linux/uaccess.h>

#include "vmem_sw_internal.h"

static void vmem_sw_record_alloc_error(struct vmem_sw_dev *dev)
{
	atomic64_inc(&dev->io_errors);
}

static vm_fault_t
vmem_sw_ram_fault(struct vmem_sw_dev *dev, struct vm_fault *vmf,
		  const struct vmem_sw_mapping *mapping)
{
	unsigned long page_index = mapping->tier_offset >> PAGE_SHIFT;
	struct page *new_page;
	struct page *page;
	void *old;

	page = xa_load(&dev->ram_pages, page_index);
	if (!page) {
		new_page = alloc_page(GFP_KERNEL | __GFP_ZERO);
		if (!new_page) {
			vmem_sw_record_alloc_error(dev);
			return VM_FAULT_SIGBUS;
		}

		old = xa_cmpxchg(&dev->ram_pages, page_index, NULL, new_page,
				 GFP_KERNEL);
		if (xa_is_err(old)) {
			__free_page(new_page);
			vmem_sw_record_alloc_error(dev);
			return VM_FAULT_SIGBUS;
		}
		if (old) {
			__free_page(new_page);
			page = old;
		} else {
			page = new_page;
			atomic64_add(PAGE_SIZE, &dev->ram_allocated);
		}
	}

	return vmf_insert_page(vmf->vma, vmf->address & PAGE_MASK, page);
}

static int
vmem_sw_writeback_entry_locked(struct vmem_sw_dev *dev,
			       struct vmem_sw_cache_entry *entry)
{
	int ret;

	if (!entry->dirty)
		return 0;
	if (dev->mapping && entry->logical_page != U64_MAX)
		unmap_mapping_range(dev->mapping,
				    entry->logical_page << PAGE_SHIFT,
				    PAGE_SIZE, 0);
	ret = vmem_sw_page_io(dev, entry->page,
			      entry->ssd_page << PAGE_SHIFT, true);
	if (ret) {
		pr_err("vmem_sw: SSD writeback failed at offset %llu: %d\n",
		       entry->ssd_page << PAGE_SHIFT, ret);
		return ret;
	}
	entry->dirty = false;
	atomic64_sub(PAGE_SIZE, &dev->dirty_bytes);
	return 0;
}

static int vmem_sw_evict_one_locked(struct vmem_sw_dev *dev)
{
	struct vmem_sw_cache_entry *entry;
	int ret;

	if (list_empty(&dev->cache_lru))
		return -ENOMEM;

	entry = list_first_entry(&dev->cache_lru,
				 struct vmem_sw_cache_entry, lru);
	ret = vmem_sw_writeback_entry_locked(dev, entry);
	if (ret)
		return ret;

	if (dev->mapping && entry->logical_page != U64_MAX)
		unmap_mapping_range(dev->mapping,
				    entry->logical_page << PAGE_SHIFT,
				    PAGE_SIZE, 0);
	xa_erase(&dev->ssd_pages, entry->ssd_page);
	list_del(&entry->lru);
	__free_page(entry->page);
	kfree(entry);
	dev->cache_pages--;
	atomic64_inc(&dev->evictions);
	return 0;
}

static int
vmem_sw_cache_get_locked(struct vmem_sw_dev *dev, u64 ssd_page,
			 u64 logical_page,
			 struct vmem_sw_cache_entry **entry_out, bool *miss)
{
	struct vmem_sw_cache_entry *entry;
	int ret;

	if (ssd_page > ULONG_MAX ||
	    (logical_page != U64_MAX && logical_page > ULONG_MAX))
		return -EOVERFLOW;

	entry = xa_load(&dev->ssd_pages, ssd_page);
	if (entry) {
		if (logical_page != U64_MAX &&
		    entry->logical_page == U64_MAX)
			entry->logical_page = logical_page;
		else if (logical_page != U64_MAX &&
			 entry->logical_page != logical_page)
			return -EUCLEAN;
		list_move_tail(&entry->lru, &dev->cache_lru);
		*entry_out = entry;
		if (miss)
			*miss = false;
		return 0;
	}

	if (dev->cache_pages >= dev->cache_limit_pages) {
		ret = vmem_sw_evict_one_locked(dev);
		if (ret)
			return ret;
	}

	entry = kzalloc(sizeof(*entry), GFP_KERNEL);
	if (!entry) {
		vmem_sw_record_alloc_error(dev);
		return -ENOMEM;
	}
	entry->page = alloc_page(GFP_KERNEL | __GFP_ZERO);
	if (!entry->page) {
		kfree(entry);
		vmem_sw_record_alloc_error(dev);
		return -ENOMEM;
	}

	mutex_unlock(&dev->cache_lock);
	ret = vmem_sw_page_io(dev, entry->page, ssd_page << PAGE_SHIFT,
			      false);
	mutex_lock(&dev->cache_lock);
	if (ret)
		goto out_free;

	{
		struct vmem_sw_cache_entry *hit = xa_load(&dev->ssd_pages,
							  ssd_page);

		if (hit) {
			if (logical_page != U64_MAX &&
			    hit->logical_page == U64_MAX)
				hit->logical_page = logical_page;
			list_move_tail(&hit->lru, &dev->cache_lru);
			__free_page(entry->page);
			kfree(entry);
			*entry_out = hit;
			if (miss)
				*miss = false;
			return 0;
		}
	}
	if (dev->cache_pages >= dev->cache_limit_pages) {
		ret = vmem_sw_evict_one_locked(dev);
		if (ret)
			goto out_free;
	}

	entry->ssd_page = ssd_page;
	entry->logical_page = logical_page;
	INIT_LIST_HEAD(&entry->lru);
	ret = xa_insert(&dev->ssd_pages, ssd_page, entry, GFP_KERNEL);
	if (ret) {
		vmem_sw_record_alloc_error(dev);
		goto out_free;
	}
	list_add_tail(&entry->lru, &dev->cache_lru);
	dev->cache_pages++;
	*entry_out = entry;
	if (miss)
		*miss = true;
	return 0;

out_free:
	__free_page(entry->page);
	kfree(entry);
	return ret;
}

static void
vmem_sw_prefetch_after_miss_locked(struct vmem_sw_dev *dev, u64 ssd_page)
{
	struct vmem_sw_cache_entry *entry;
	u64 nr_ssd_pages = dev->layout.ssd_size >> PAGE_SHIFT;
	u64 stride = 1;
	u64 delta = 0;
	u32 depth = dev->prefetch_depth;
	u32 policy = dev->prefetch_policy;
	u32 i;
	bool confirmed_stride = false;

	if (policy == VMEM_PREFETCH_OFF || !depth)
		return;

	if (dev->prefetch_last_page != U64_MAX &&
	    ssd_page > dev->prefetch_last_page) {
		delta = ssd_page - dev->prefetch_last_page;
		if (dev->prefetch_last_stride == delta)
			confirmed_stride = true;
		dev->prefetch_last_stride = delta;
	}
	dev->prefetch_last_page = ssd_page;

	if (policy == VMEM_PREFETCH_STRIDE) {
		if (!confirmed_stride)
			return;
		stride = delta;
	} else if (policy == VMEM_PREFETCH_ADAPTIVE && confirmed_stride) {
		stride = delta;
	}

	for (i = 1; i <= depth; i++) {
		u64 page;

		if (check_mul_overflow((u64)i, stride, &page) ||
		    check_add_overflow(ssd_page, page, &page) ||
		    page >= nr_ssd_pages)
			break;
		if (vmem_sw_cache_get_locked(dev, page, U64_MAX, &entry, NULL))
			break;
	}
}

static vm_fault_t
vmem_sw_ssd_fault(struct vmem_sw_dev *dev, struct vm_fault *vmf,
		  const struct vmem_sw_mapping *mapping, u64 logical)
{
	struct vmem_sw_cache_entry *entry;
	vm_fault_t fault;
	bool miss;
	int ret;

	mutex_lock(&dev->cache_lock);
	ret = vmem_sw_cache_get_locked(dev,
				       mapping->tier_offset >> PAGE_SHIFT,
				       logical >> PAGE_SHIFT, &entry, &miss);
	if (ret) {
		mutex_unlock(&dev->cache_lock);
		return VM_FAULT_SIGBUS;
	}
	if ((vmf->vma->vm_flags & VM_MAYWRITE) && !entry->dirty) {
		entry->dirty = true;
		atomic64_add(PAGE_SIZE, &dev->dirty_bytes);
	}
	fault = vmf_insert_page(vmf->vma, vmf->address & PAGE_MASK,
				entry->page);
	if (miss && !(fault & VM_FAULT_ERROR))
		vmem_sw_prefetch_after_miss_locked(
			dev, mapping->tier_offset >> PAGE_SHIFT);
	mutex_unlock(&dev->cache_lock);
	return fault;
}

static vm_fault_t vmem_sw_vm_fault(struct vm_fault *vmf)
{
	struct vmem_sw_dev *dev = vmf->vma->vm_private_data;
	struct vmem_sw_mapping mapping;
	u64 logical;

	if (!dev)
		return VM_FAULT_SIGBUS;

	atomic64_inc(&dev->faults);
	logical = ((u64)vmf->vma->vm_pgoff << PAGE_SHIFT) +
		  ((vmf->address & PAGE_MASK) - vmf->vma->vm_start);
	if (vmem_sw_map_offset(&dev->layout, logical, &mapping))
		return VM_FAULT_SIGBUS;
	if (mapping.tier == VMEM_SW_TIER_RAM)
		return vmem_sw_ram_fault(dev, vmf, &mapping);
	if (mapping.tier == VMEM_SW_TIER_SSD)
		return vmem_sw_ssd_fault(dev, vmf, &mapping, logical);
	return VM_FAULT_SIGBUS;
}

static void vmem_sw_vma_open(struct vm_area_struct *vma)
{
	__module_get(THIS_MODULE);
}

static void vmem_sw_vma_close(struct vm_area_struct *vma)
{
	module_put(THIS_MODULE);
}

static const struct vm_operations_struct vmem_sw_vm_ops = {
	.open = vmem_sw_vma_open,
	.close = vmem_sw_vma_close,
	.fault = vmem_sw_vm_fault,
};

int vmem_sw_cache_init(struct vmem_sw_dev *dev)
{
	xa_init(&dev->ram_pages);
	xa_init(&dev->ssd_pages);
	INIT_LIST_HEAD(&dev->cache_lru);
	mutex_init(&dev->cache_lock);
	dev->prefetch_policy = VMEM_PREFETCH_OFF;
	dev->prefetch_depth = 0;
	dev->prefetch_last_page = U64_MAX;
	atomic64_set(&dev->ram_allocated, 0);
	atomic64_set(&dev->dirty_bytes, 0);
	atomic64_set(&dev->faults, 0);
	atomic64_set(&dev->evictions, 0);
	atomic64_set(&dev->read_ios, 0);
	atomic64_set(&dev->write_ios, 0);
	atomic64_set(&dev->io_errors, 0);
	return 0;
}

void vmem_sw_cache_destroy(struct vmem_sw_dev *dev)
{
	struct vmem_sw_cache_entry *entry;
	struct page *page;
	unsigned long index;

	xa_for_each(&dev->ram_pages, index, page)
		__free_page(page);
	xa_for_each(&dev->ssd_pages, index, entry) {
		__free_page(entry->page);
		kfree(entry);
	}
	xa_destroy(&dev->ram_pages);
	xa_destroy(&dev->ssd_pages);
	dev->cache_pages = 0;
	atomic64_set(&dev->ram_allocated, 0);
}

int vmem_sw_flush_all(struct vmem_sw_dev *dev)
{
	struct vmem_sw_cache_entry *entry;
	unsigned long index;
	int ret = 0;

	mutex_lock(&dev->cache_lock);
	xa_for_each(&dev->ssd_pages, index, entry) {
		ret = vmem_sw_writeback_entry_locked(dev, entry);
		if (ret)
			break;
	}
	if (!ret)
		ret = vmem_sw_issue_flush(dev);
	mutex_unlock(&dev->cache_lock);
	return ret;
}

int vmem_sw_prefetch_ssd(struct vmem_sw_dev *dev, u64 offset, u64 length)
{
	struct vmem_sw_cache_entry *entry;
	u64 end;
	u64 first_page;
	u64 last_page;
	u64 page;
	int ret = 0;

	if (!length || offset >= dev->layout.ssd_size ||
	    length > dev->layout.ssd_size - offset)
		return -EINVAL;
	end = offset + length;
	first_page = offset >> PAGE_SHIFT;
	last_page = DIV_ROUND_UP_ULL(end, PAGE_SIZE);
	if (last_page - first_page > dev->cache_limit_pages)
		return -E2BIG;

	mutex_lock(&dev->cache_lock);
	for (page = first_page; page < last_page; page++) {
		ret = vmem_sw_cache_get_locked(dev, page, U64_MAX, &entry,
					       NULL);
		if (ret)
			break;
	}
	mutex_unlock(&dev->cache_lock);
	return ret;
}

int vmem_sw_prefetch_logical(struct vmem_sw_dev *dev, u64 offset, u64 length)
{
	struct vmem_sw_cache_entry *entry;
	struct vmem_sw_mapping mapping;
	u64 end;
	u64 logical;
	int ret = 0;

	if (!length || offset >= dev->layout.logical_size ||
	    length > dev->layout.logical_size - offset)
		return -EINVAL;
	end = offset + length;
	logical = round_down(offset, (u64)PAGE_SIZE);
	if (DIV_ROUND_UP_ULL(end, PAGE_SIZE) - (logical >> PAGE_SHIFT) >
	    dev->cache_limit_pages)
		return -E2BIG;

	mutex_lock(&dev->cache_lock);
	for (; logical < end; logical += PAGE_SIZE) {
		if (vmem_sw_map_offset(&dev->layout, logical, &mapping)) {
			ret = -EINVAL;
			break;
		}
		if (mapping.tier != VMEM_SW_TIER_SSD)
			continue;
		ret = vmem_sw_cache_get_locked(
			dev, mapping.tier_offset >> PAGE_SHIFT,
			logical >> PAGE_SHIFT, &entry, NULL);
		if (ret)
			break;
	}
	mutex_unlock(&dev->cache_lock);
	return ret;
}

/*
 * Prefetch a set of logical pages into the cache with a single concurrent NAND
 * batch. Misses are collected, read together via vmem_sw_page_io_batch() (all in
 * flight at once), then inserted. Pages already cached only get their LRU
 * refreshed. This is the async QD-frontier primitive: one call warms up to
 * VMEM_BATCH_MAX candidate pages in ~one device latency instead of n.
 */
int vmem_sw_prefetch_batch(struct vmem_sw_dev *dev, const u64 *logical_offsets,
			   u32 count)
{
	struct vmem_sw_batch_scratch {
		struct vmem_sw_cache_entry *entries[VMEM_BATCH_MAX];
		struct page *pages[VMEM_BATCH_MAX];
		u64 ssd_offs[VMEM_BATCH_MAX];
		u64 ssd_pg[VMEM_BATCH_MAX];
		u64 log_pg[VMEM_BATCH_MAX];
	} *s;
	struct vmem_sw_cache_entry **entries;
	struct page **pages;
	u64 *ssd_offs;
	u64 *ssd_pg;
	u64 *log_pg;
	int m = 0;
	int ret = 0;
	u32 i;

	if (!count)
		return 0;
	if (count > VMEM_BATCH_MAX)
		count = VMEM_BATCH_MAX;

	s = kmalloc(sizeof(*s), GFP_KERNEL);
	if (!s)
		return -ENOMEM;
	entries = s->entries;
	pages = s->pages;
	ssd_offs = s->ssd_offs;
	ssd_pg = s->ssd_pg;
	log_pg = s->log_pg;

	mutex_lock(&dev->cache_lock);
	for (i = 0; i < count; i++) {
		struct vmem_sw_mapping mapping;
		struct vmem_sw_cache_entry *hit;
		struct vmem_sw_cache_entry *entry;
		u64 logical = round_down(logical_offsets[i], (u64)PAGE_SIZE);
		u64 sp;
		int j;
		bool dup = false;

		if (logical >= dev->layout.logical_size)
			continue;
		if (vmem_sw_map_offset(&dev->layout, logical, &mapping))
			continue;
		if (mapping.tier != VMEM_SW_TIER_SSD)
			continue;
		sp = mapping.tier_offset >> PAGE_SHIFT;

		hit = xa_load(&dev->ssd_pages, sp);
		if (hit) {
			list_move_tail(&hit->lru, &dev->cache_lru);
			continue;
		}
		for (j = 0; j < m; j++) {
			if (ssd_pg[j] == sp) {
				dup = true;
				break;
			}
		}
		if (dup)
			continue;

		if (dev->cache_pages + m >= dev->cache_limit_pages) {
			ret = vmem_sw_evict_one_locked(dev);
			if (ret)
				break;
		}

		entry = kzalloc(sizeof(*entry), GFP_KERNEL);
		if (!entry) {
			ret = -ENOMEM;
			break;
		}
		entry->page = alloc_page(GFP_KERNEL);
		if (!entry->page) {
			kfree(entry);
			ret = -ENOMEM;
			break;
		}
		entries[m] = entry;
		pages[m] = entry->page;
		ssd_offs[m] = sp << PAGE_SHIFT;
		ssd_pg[m] = sp;
		log_pg[m] = logical >> PAGE_SHIFT;
		m++;
	}
	mutex_unlock(&dev->cache_lock);

	if (m > 0) {
		int io = vmem_sw_page_io_batch(dev, pages, ssd_offs, m, false);

		mutex_lock(&dev->cache_lock);
		if (!io) {
			for (i = 0; i < (u32)m; i++) {
				struct vmem_sw_cache_entry *entry = entries[i];
				int xr;

				if (xa_load(&dev->ssd_pages, ssd_pg[i])) {
					__free_page(entry->page);
					kfree(entry);
					continue;
				}
				if (dev->cache_pages >= dev->cache_limit_pages) {
					int ev = vmem_sw_evict_one_locked(dev);

					if (ev) {
						__free_page(entry->page);
						kfree(entry);
						if (!ret)
							ret = ev;
						continue;
					}
				}
				entry->ssd_page = ssd_pg[i];
				entry->logical_page = log_pg[i];
				entry->dirty = false;
				INIT_LIST_HEAD(&entry->lru);
				xr = xa_insert(&dev->ssd_pages, ssd_pg[i], entry,
					       GFP_KERNEL);
				if (xr) {
					__free_page(entry->page);
					kfree(entry);
					continue;
				}
				list_add_tail(&entry->lru, &dev->cache_lru);
				dev->cache_pages++;
			}
		} else {
			for (i = 0; i < (u32)m; i++) {
				__free_page(entries[i]->page);
				kfree(entries[i]);
			}
			if (!ret)
				ret = io;
		}
		mutex_unlock(&dev->cache_lock);
	}
	kfree(s);
	return ret;
}

int vmem_sw_read_batch(struct vmem_sw_dev *dev, const u64 *logical_offsets,
		       const u64 *user_dests, u32 count)
{
	struct page **pages;
	int ret;
	u32 i;

	if (!count)
		return 0;
	if (count > VMEM_BATCH_MAX)
		count = VMEM_BATCH_MAX;
	pages = kcalloc(count, sizeof(*pages), GFP_KERNEL);
	if (!pages)
		return -ENOMEM;

	ret = vmem_sw_prefetch_batch(dev, logical_offsets, count);
	if (ret)
		goto out_free;

	mutex_lock(&dev->cache_lock);
	for (i = 0; i < count; i++) {
		struct vmem_sw_mapping mapping;
		struct vmem_sw_cache_entry *entry;
		u64 logical = round_down(logical_offsets[i], (u64)PAGE_SIZE);

		if (!user_dests[i]) {
			ret = -EFAULT;
			break;
		}
		if (logical >= dev->layout.logical_size ||
		    vmem_sw_map_offset(&dev->layout, logical, &mapping) ||
		    mapping.tier != VMEM_SW_TIER_SSD) {
			ret = -EINVAL;
			break;
		}
		entry = xa_load(&dev->ssd_pages,
				mapping.tier_offset >> PAGE_SHIFT);
		if (!entry) {
			ret = -ENOENT;
			break;
		}
		get_page(entry->page);
		pages[i] = entry->page;
	}
	mutex_unlock(&dev->cache_lock);
	if (ret)
		goto out_put;

	/*
	 * copy_to_user() can fault and take mmap_lock.  Cache faults and eviction
	 * take mmap_lock before cache_lock, so copying while cache_lock is held
	 * creates an ABBA deadlock.  Page references keep staged cache data alive
	 * while all user copies happen outside the cache critical section.
	 */
	for (i = 0; i < count; i++) {
		void *src = kmap_local_page(pages[i]);
		void __user *dst = (void __user *)(unsigned long)user_dests[i];

		if (copy_to_user(dst, src, PAGE_SIZE))
			ret = -EFAULT;
		kunmap_local(src);
		if (ret)
			break;
	}

out_put:
	for (i = 0; i < count; i++)
		if (pages[i])
			put_page(pages[i]);
out_free:
	kfree(pages);
	return ret;
}

int vmem_sw_read_cached(struct vmem_sw_dev *dev, const u64 *logical_offsets,
			const u64 *user_dests, u8 *hit, u32 count)
{
	struct page **pages;
	int ret = 0;
	u32 i;

	if (!count)
		return 0;
	if (count > VMEM_BATCH_MAX)
		count = VMEM_BATCH_MAX;
	pages = kcalloc(count, sizeof(*pages), GFP_KERNEL);
	if (!pages)
		return -ENOMEM;

	mutex_lock(&dev->cache_lock);
	for (i = 0; i < count; i++) {
		struct vmem_sw_mapping mapping;
		struct vmem_sw_cache_entry *entry;
		u64 logical = round_down(logical_offsets[i], (u64)PAGE_SIZE);

		hit[i] = 0;
		if (!user_dests[i])
			continue;
		if (logical >= dev->layout.logical_size ||
		    vmem_sw_map_offset(&dev->layout, logical, &mapping) ||
		    mapping.tier != VMEM_SW_TIER_SSD)
			continue;
		entry = xa_load(&dev->ssd_pages, mapping.tier_offset >> PAGE_SHIFT);
		if (!entry)
			continue;
		list_move_tail(&entry->lru, &dev->cache_lru);
		get_page(entry->page);
		pages[i] = entry->page;
	}
	mutex_unlock(&dev->cache_lock);

	for (i = 0; i < count; i++) {
		void *src;
		void __user *dst;

		if (!pages[i])
			continue;
		src = kmap_local_page(pages[i]);
		dst = (void __user *)(unsigned long)user_dests[i];
		if (copy_to_user(dst, src, PAGE_SIZE))
			ret = -EFAULT;
		kunmap_local(src);
		if (ret)
			break;
		hit[i] = 1;
	}
	for (i = 0; i < count; i++)
		if (pages[i])
			put_page(pages[i]);
	kfree(pages);
	return ret;
}

int vmem_sw_mmap(struct file *file, struct vm_area_struct *vma)
{
	struct vmem_sw_dev *dev = file->private_data;
	u64 offset = (u64)vma->vm_pgoff << PAGE_SHIFT;
	u64 length = vma->vm_end - vma->vm_start;

	if (!dev)
		return -ENODEV;
	if (offset > dev->layout.logical_size ||
	    length > dev->layout.logical_size - offset)
		return -EINVAL;
	if (!try_module_get(THIS_MODULE))
		return -ENODEV;

	vma->vm_private_data = dev;
	vma->vm_ops = &vmem_sw_vm_ops;
	vm_flags_set(vma, VM_MIXEDMAP | VM_DONTEXPAND | VM_DONTDUMP);
	if (!(vma->vm_flags & VM_WRITE))
		vm_flags_clear(vma, VM_MAYWRITE);
	return 0;
}
