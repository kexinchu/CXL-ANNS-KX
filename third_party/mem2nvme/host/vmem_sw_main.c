// SPDX-License-Identifier: GPL-2.0

#include <linux/init.h>
#include <linux/module.h>
#include <linux/overflow.h>
#include <linux/sizes.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

#include "vmem_sw_internal.h"

static char *nvme_dev;
static char *target_bdf;
static unsigned long long expected_ssd_size_bytes;
static char *nvme_devs;
static char *target_bdfs;
static char *expected_ssd_sizes_bytes;
static unsigned long ram_size_gib = 28;
static unsigned long cache_size_gib = 4;
static unsigned long cache_size_mib;
static unsigned long stripe_size_mib = 2;
static struct vmem_sw_dev *vmem_sw_global;

#ifdef VMEM_SW_TESTING
unsigned int vmem_sw_test_fail_read;
unsigned int vmem_sw_test_fail_write;
unsigned int vmem_sw_test_fail_flush;
static unsigned long vmem_sw_test_cache_pages;

module_param_named(test_fail_read, vmem_sw_test_fail_read, uint, 0600);
module_param_named(test_fail_write, vmem_sw_test_fail_write, uint, 0600);
module_param_named(test_fail_flush, vmem_sw_test_fail_flush, uint, 0600);
module_param_named(test_cache_pages, vmem_sw_test_cache_pages, ulong, 0600);
#endif

module_param(nvme_dev, charp, 0444);
module_param(target_bdf, charp, 0444);
module_param(expected_ssd_size_bytes, ullong, 0444);
module_param(nvme_devs, charp, 0444);
module_param(target_bdfs, charp, 0444);
module_param(expected_ssd_sizes_bytes, charp, 0444);
module_param(ram_size_gib, ulong, 0444);
module_param(cache_size_gib, ulong, 0444);
module_param(cache_size_mib, ulong, 0444);
module_param(stripe_size_mib, ulong, 0444);

struct vmem_sw_config {
	unsigned int nr_backings;
	char paths[VMEM_SW_MAX_BACKINGS][128];
	char bdfs[VMEM_SW_MAX_BACKINGS][16];
	u64 sizes[VMEM_SW_MAX_BACKINGS];
};

static bool vmem_sw_has_text(const char *text)
{
	return text && text[0];
}

static int vmem_sw_validate_bdf(const char *text)
{
	unsigned int domain;
	unsigned int bus;
	unsigned int slot;
	unsigned int function;
	char canonical[16];
	int consumed = 0;

	if (!text || strlen(text) != 12 ||
	    sscanf(text, "%4x:%2x:%2x.%1x%n", &domain, &bus, &slot,
		   &function, &consumed) != 4 || consumed != 12 ||
	    slot > 0x1f || function > 7)
		return -EINVAL;
	snprintf(canonical, sizeof(canonical), "%04x:%02x:%02x.%1x",
		 domain, bus, slot, function);
	return strcmp(text, canonical) ? -EINVAL : 0;
}

static int vmem_sw_copy_value(char *dst, size_t dst_size,
			      const char *value, bool bdf)
{
	if (!value || !value[0] || strpbrk(value, " \t\r\n,"))
		return -EINVAL;
	if (bdf && vmem_sw_validate_bdf(value))
		return -EINVAL;
	return strscpy(dst, value, dst_size) < 0 ? -ENAMETOOLONG : 0;
}

static int vmem_sw_parse_pair(const char *input,
			      char values[VMEM_SW_MAX_BACKINGS][128],
			      bool reject_duplicate)
{
	char *cursor;
	char *copy;
	char *token;
	unsigned int count = 0;
	int ret = 0;

	if (!input || !input[0] || strpbrk(input, " \t\r\n"))
		return -EINVAL;
	copy = kstrdup(input, GFP_KERNEL);
	if (!copy)
		return -ENOMEM;
	cursor = copy;
	while ((token = strsep(&cursor, ",")) != NULL) {
		if (count == VMEM_SW_MAX_BACKINGS || !token[0]) {
			ret = -EINVAL;
			goto out;
		}
		ret = vmem_sw_copy_value(values[count], sizeof(values[count]),
					 token, false);
		if (ret)
			goto out;
		count++;
	}
	if (count != VMEM_SW_MAX_BACKINGS ||
	    (reject_duplicate && !strcmp(values[0], values[1])))
		ret = -EINVAL;
out:
	kfree(copy);
	return ret;
}

static int vmem_sw_parse_bdf_pair(const char *input,
				  char values[VMEM_SW_MAX_BACKINGS][16])
{
	char wide[VMEM_SW_MAX_BACKINGS][128] = {};
	unsigned int i;
	int ret;

	ret = vmem_sw_parse_pair(input, wide, true);
	if (ret)
		return ret;
	for (i = 0; i < VMEM_SW_MAX_BACKINGS; i++) {
		ret = vmem_sw_copy_value(values[i], sizeof(values[i]), wide[i],
					 true);
		if (ret)
			return ret;
	}
	return strcmp(values[0], values[1]) ? 0 : -EINVAL;
}

static int vmem_sw_parse_size_pair(const char *input,
				   u64 sizes[VMEM_SW_MAX_BACKINGS])
{
	char values[VMEM_SW_MAX_BACKINGS][128] = {};
	unsigned int i;
	int ret;

	ret = vmem_sw_parse_pair(input, values, false);
	if (ret)
		return ret;
	for (i = 0; i < VMEM_SW_MAX_BACKINGS; i++) {
		ret = kstrtou64(values[i], 10, &sizes[i]);
		if (ret || !sizes[i])
			return -EINVAL;
	}
	return sizes[0] == sizes[1] ? 0 : -EINVAL;
}

static int vmem_sw_parse_config(struct vmem_sw_config *cfg)
{
	bool any_single = vmem_sw_has_text(nvme_dev) ||
		vmem_sw_has_text(target_bdf) || expected_ssd_size_bytes;
	bool all_single = vmem_sw_has_text(nvme_dev) &&
		vmem_sw_has_text(target_bdf) && expected_ssd_size_bytes;
	bool any_dual = vmem_sw_has_text(nvme_devs) ||
		vmem_sw_has_text(target_bdfs) ||
		vmem_sw_has_text(expected_ssd_sizes_bytes);
	bool all_dual = vmem_sw_has_text(nvme_devs) &&
		vmem_sw_has_text(target_bdfs) &&
		vmem_sw_has_text(expected_ssd_sizes_bytes);
	int ret;

	if (!cfg || (any_single && !all_single) || (any_dual && !all_dual) ||
	    all_single == all_dual)
		return -EINVAL;
	memset(cfg, 0, sizeof(*cfg));
	if (all_single) {
		ret = vmem_sw_copy_value(cfg->paths[0], sizeof(cfg->paths[0]),
					 nvme_dev, false);
		if (ret)
			return ret;
		ret = vmem_sw_copy_value(cfg->bdfs[0], sizeof(cfg->bdfs[0]),
					 target_bdf, true);
		if (ret)
			return ret;
		cfg->sizes[0] = expected_ssd_size_bytes;
		cfg->nr_backings = 1;
		return 0;
	}

	ret = vmem_sw_parse_pair(nvme_devs, cfg->paths, true);
	if (ret)
		return ret;
	ret = vmem_sw_parse_bdf_pair(target_bdfs, cfg->bdfs);
	if (ret)
		return ret;
	ret = vmem_sw_parse_size_pair(expected_ssd_sizes_bytes, cfg->sizes);
	if (ret)
		return ret;
	cfg->nr_backings = VMEM_SW_MAX_BACKINGS;
	return 0;
}

static int vmem_sw_build_layout(struct vmem_sw_dev *dev, u64 ssd_size)
{
	struct vmem_sw_layout *l = &dev->layout;
	u64 mapper_product;
	u64 reconstructed_size;

	if (check_mul_overflow((u64)ram_size_gib, (u64)SZ_1G,
			       &l->ram_size) ||
	    check_mul_overflow((u64)stripe_size_mib, (u64)SZ_1M,
			       &l->stripe_size))
		return -EOVERFLOW;
	if (!l->ram_size || !l->stripe_size || (!cache_size_gib && !cache_size_mib))
		return -EINVAL;
	if (!IS_ALIGNED(ssd_size, PAGE_SIZE) ||
	    !IS_ALIGNED(l->ram_size, PAGE_SIZE) ||
	    !IS_ALIGNED(l->stripe_size, PAGE_SIZE) ||
	    l->ram_size % l->stripe_size)
		return -EINVAL;

	l->ssd_size = ssd_size;
	l->ram_stripes = l->ram_size / l->stripe_size;
	l->ssd_stripes = l->ssd_size / l->stripe_size;
	l->ssd_tail = l->ssd_size % l->stripe_size;
	if (check_add_overflow(l->ram_stripes, l->ssd_stripes,
			       &l->full_stripes) ||
	    check_mul_overflow(l->full_stripes, l->stripe_size,
			       &l->full_span) ||
	    check_add_overflow(l->ram_size, l->ssd_size,
			       &l->logical_size) ||
	    check_mul_overflow(l->full_stripes, l->ram_stripes,
			       &mapper_product) ||
	    check_add_overflow(l->full_span, l->ssd_tail,
			       &reconstructed_size))
		return -EOVERFLOW;
	if (!mapper_product || reconstructed_size != l->logical_size)
		return -EINVAL;
	if (cache_size_mib) {
		if (check_mul_overflow((u64)cache_size_mib,
				       (u64)SZ_1M / PAGE_SIZE,
				       &dev->cache_limit_pages))
			return -EOVERFLOW;
	} else if (check_mul_overflow((u64)cache_size_gib,
				      (u64)SZ_1G / PAGE_SIZE,
				      &dev->cache_limit_pages))
		return -EOVERFLOW;
#ifdef VMEM_SW_TESTING
	if (vmem_sw_test_cache_pages)
		dev->cache_limit_pages = vmem_sw_test_cache_pages;
#endif
	return dev->cache_limit_pages ? 0 : -EINVAL;
}

static int vmem_sw_open(struct inode *inode, struct file *file)
{
	struct vmem_sw_dev *dev =
		container_of(inode->i_cdev, struct vmem_sw_dev, cdev);

	file->private_data = dev;
	WRITE_ONCE(dev->mapping, inode->i_mapping);
	return nonseekable_open(inode, file);
}

static long vmem_sw_ioctl(struct file *file, unsigned int cmd,
			  unsigned long arg)
{
	struct vmem_sw_dev *dev = file->private_data;
	void __user *argp = (void __user *)arg;

	if (!dev)
		return -ENODEV;

	switch (cmd) {
	case VMEM_IOC_FLUSH:
		return vmem_sw_flush_all(dev);
	case VMEM_IOC_HPS_SUBMIT:
		return -EOPNOTSUPP;
	case VMEM_IOC_GET_INFO:
	{
		struct vmem_info info = {
			.bar_phys = 0,
			.bar_size = 0,
			.ssd_size = dev->layout.ssd_size,
			.mode = VMEM_MODE_SOFTWARE,
			.numa_node = VMEM_NUMA_NODE_NONE,
			.flags = VMEM_INFO_F_SOFTWARE,
		};

		if (copy_to_user(argp, &info, sizeof(info)))
			return -EFAULT;
		return 0;
	}
	case VMEM_IOC_GET_LAYOUT:
	{
		struct vmem_layout_info info = {
			.abi_version = VMEM_LAYOUT_ABI_VERSION,
			.struct_size = sizeof(info),
			.logical_size = dev->layout.logical_size,
			.ram_size = dev->layout.ram_size,
			.ssd_size = dev->layout.ssd_size,
			.stripe_size = dev->layout.stripe_size,
			.cache_limit = dev->cache_limit_pages << PAGE_SHIFT,
			.cache_used = READ_ONCE(dev->cache_pages) << PAGE_SHIFT,
			.dirty_bytes = atomic64_read(&dev->dirty_bytes),
			.flags = VMEM_INFO_F_SOFTWARE,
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
		if (cfg.policy == VMEM_PREFETCH_OFF)
			cfg.depth = 0;
		else
			cfg.depth = clamp_t(u32, cfg.depth, 1,
					    VMEM_SW_PREFETCH_MAX_DEPTH);
		mutex_lock(&dev->cache_lock);
		dev->prefetch_policy = cfg.policy;
		dev->prefetch_depth = cfg.depth;
		dev->prefetch_last_page = U64_MAX;
		dev->prefetch_last_stride = 0;
		mutex_unlock(&dev->cache_lock);
		return 0;
	}
	case VMEM_IOC_GET_PREFETCH:
	{
		struct vmem_prefetch_cfg cfg;

		mutex_lock(&dev->cache_lock);
		cfg.policy = dev->prefetch_policy;
		cfg.depth = dev->prefetch_depth;
		mutex_unlock(&dev->cache_lock);
		if (copy_to_user(argp, &cfg, sizeof(cfg)))
			return -EFAULT;
		return 0;
	}
	case VMEM_IOC_PREFETCH_HINT:
	{
		struct vmem_prefetch_hint hint;

		if (copy_from_user(&hint, argp, sizeof(hint)))
			return -EFAULT;
		return vmem_sw_prefetch_ssd(dev, hint.ssd_offset,
					    hint.length);
	}
	case VMEM_IOC_PREFETCH_LOGICAL:
	{
		struct vmem_logical_range range;

		if (copy_from_user(&range, argp, sizeof(range)))
			return -EFAULT;
		return vmem_sw_prefetch_logical(dev, range.logical_offset,
						range.length);
	}
	case VMEM_IOC_PREFETCH_BATCH:
	{
		struct vmem_batch_prefetch *batch;
		int pret;

		batch = kmalloc(sizeof(*batch), GFP_KERNEL);
		if (!batch)
			return -ENOMEM;
		if (copy_from_user(batch, argp, sizeof(*batch))) {
			kfree(batch);
			return -EFAULT;
		}
		pret = vmem_sw_prefetch_batch(dev, batch->offsets, batch->count);
		kfree(batch);
		return pret;
	}
	case VMEM_IOC_READ_BATCH:
	{
		struct vmem_batch_read *rd;
		int rret;

		rd = kmalloc(sizeof(*rd), GFP_KERNEL);
		if (!rd)
			return -ENOMEM;
		if (copy_from_user(rd, argp, sizeof(*rd))) {
			kfree(rd);
			return -EFAULT;
		}
		rret = vmem_sw_read_batch(dev, rd->offsets, rd->dests, rd->count);
		kfree(rd);
		return rret;
	}
	case VMEM_IOC_READ_CACHED:
	{
		struct vmem_batch_cached *rd;
		int rret;
		u32 i, n_hit = 0;

		rd = kmalloc(sizeof(*rd), GFP_KERNEL);
		if (!rd)
			return -ENOMEM;
		if (copy_from_user(rd, argp, sizeof(*rd))) {
			kfree(rd);
			return -EFAULT;
		}
		if (rd->count > VMEM_BATCH_MAX)
			rd->count = VMEM_BATCH_MAX;
		memset(rd->hit, 0, sizeof(rd->hit));
		rret = vmem_sw_read_cached(dev, rd->offsets, rd->dests, rd->hit,
					   rd->count);
		if (!rret) {
			for (i = 0; i < rd->count; i++)
				if (rd->hit[i])
					n_hit++;
			rd->n_hit = n_hit;
			if (copy_to_user(argp, rd, sizeof(*rd)))
				rret = -EFAULT;
		}
		kfree(rd);
		return rret;
	}
	default:
		return -ENOTTY;
	}
}

static int vmem_sw_fsync(struct file *file, loff_t start, loff_t end,
			 int datasync)
{
	struct vmem_sw_dev *dev = file->private_data;

	if (!dev)
		return -ENODEV;
	return vmem_sw_flush_all(dev);
}

static const struct file_operations vmem_sw_fops = {
	.owner = THIS_MODULE,
	.open = vmem_sw_open,
	.llseek = noop_llseek,
	.mmap = vmem_sw_mmap,
	.unlocked_ioctl = vmem_sw_ioctl,
#ifdef CONFIG_COMPAT
	.compat_ioctl = vmem_sw_ioctl,
#endif
	.fsync = vmem_sw_fsync,
};

static ssize_t size_show(struct device *device,
			 struct device_attribute *attr, char *buf)
{
	struct vmem_sw_dev *dev = dev_get_drvdata(device);

	return sysfs_emit(buf, "%llu\n", dev->layout.logical_size);
}
static DEVICE_ATTR_RO(size);

static ssize_t backend_show(struct device *device,
			    struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "software\n");
}
static DEVICE_ATTR_RO(backend);

static ssize_t ram_size_show(struct device *device,
			     struct device_attribute *attr, char *buf)
{
	struct vmem_sw_dev *dev = dev_get_drvdata(device);

	return sysfs_emit(buf, "%llu\n", dev->layout.ram_size);
}
static DEVICE_ATTR_RO(ram_size);

static ssize_t ssd_size_show(struct device *device,
			     struct device_attribute *attr, char *buf)
{
	struct vmem_sw_dev *dev = dev_get_drvdata(device);

	return sysfs_emit(buf, "%llu\n", dev->layout.ssd_size);
}
static DEVICE_ATTR_RO(ssd_size);

static ssize_t stripe_size_show(struct device *device,
				struct device_attribute *attr, char *buf)
{
	struct vmem_sw_dev *dev = dev_get_drvdata(device);

	return sysfs_emit(buf, "%llu\n", dev->layout.stripe_size);
}
static DEVICE_ATTR_RO(stripe_size);

static ssize_t cache_limit_show(struct device *device,
				struct device_attribute *attr, char *buf)
{
	struct vmem_sw_dev *dev = dev_get_drvdata(device);

	return sysfs_emit(buf, "%llu\n",
			  dev->cache_limit_pages << PAGE_SHIFT);
}
static DEVICE_ATTR_RO(cache_limit);

static ssize_t cache_used_show(struct device *device,
			       struct device_attribute *attr, char *buf)
{
	struct vmem_sw_dev *dev = dev_get_drvdata(device);

	return sysfs_emit(buf, "%llu\n",
			  READ_ONCE(dev->cache_pages) << PAGE_SHIFT);
}
static DEVICE_ATTR_RO(cache_used);

static ssize_t dirty_bytes_show(struct device *device,
				struct device_attribute *attr, char *buf)
{
	struct vmem_sw_dev *dev = dev_get_drvdata(device);

	return sysfs_emit(buf, "%lld\n",
			  atomic64_read(&dev->dirty_bytes));
}
static DEVICE_ATTR_RO(dirty_bytes);

static ssize_t nvme_dev_show(struct device *device,
			     struct device_attribute *attr, char *buf)
{
	struct vmem_sw_dev *dev = dev_get_drvdata(device);

	if (dev->nr_backings == 1)
		return sysfs_emit(buf, "%s\n", dev->backings[0].nvme_path);
	return sysfs_emit(buf, "%s,%s\n", dev->backings[0].nvme_path,
			  dev->backings[1].nvme_path);
}
static DEVICE_ATTR_RO(nvme_dev);

static ssize_t nvme_devs_show(struct device *device,
			      struct device_attribute *attr, char *buf)
{
	return nvme_dev_show(device, attr, buf);
}
static DEVICE_ATTR_RO(nvme_devs);

static ssize_t target_bdf_show(struct device *device,
			       struct device_attribute *attr, char *buf)
{
	struct vmem_sw_dev *dev = dev_get_drvdata(device);

	if (dev->nr_backings == 1)
		return sysfs_emit(buf, "%s\n", dev->backings[0].target_bdf);
	return sysfs_emit(buf, "%s,%s\n", dev->backings[0].target_bdf,
			  dev->backings[1].target_bdf);
}
static DEVICE_ATTR_RO(target_bdf);

static ssize_t target_bdfs_show(struct device *device,
				struct device_attribute *attr, char *buf)
{
	return target_bdf_show(device, attr, buf);
}
static DEVICE_ATTR_RO(target_bdfs);

static ssize_t backing_count_show(struct device *device,
				  struct device_attribute *attr, char *buf)
{
	struct vmem_sw_dev *dev = dev_get_drvdata(device);

	return sysfs_emit(buf, "%u\n", dev->nr_backings);
}
static DEVICE_ATTR_RO(backing_count);

#define VMEM_SW_BACKING_VALUE_SHOW(_index, _name, _field)               \
static ssize_t backing##_index##_##_name##_show(struct device *device,   \
					 struct device_attribute *attr, char *buf) \
{                                                                       \
	struct vmem_sw_dev *dev = dev_get_drvdata(device);                 \
	                                                                        \
	if (dev->nr_backings <= (_index))                                  \
		return sysfs_emit(buf, "0\n");                               \
	return sysfs_emit(buf, "%llu\n", dev->backings[_index]._field);  \
}

#define VMEM_SW_BACKING_COUNTER_SHOW(_index, _name, _field)             \
static ssize_t backing##_index##_##_name##_show(struct device *device,   \
					 struct device_attribute *attr, char *buf) \
{                                                                       \
	struct vmem_sw_dev *dev = dev_get_drvdata(device);                 \
	                                                                        \
	if (dev->nr_backings <= (_index))                                  \
		return sysfs_emit(buf, "0\n");                               \
	return sysfs_emit(buf, "%lld\n",                                 \
			  atomic64_read(&dev->backings[_index]._field));       \
}

VMEM_SW_BACKING_VALUE_SHOW(0, size, size)
VMEM_SW_BACKING_VALUE_SHOW(1, size, size)
VMEM_SW_BACKING_COUNTER_SHOW(0, read_ios, read_ios)
VMEM_SW_BACKING_COUNTER_SHOW(1, read_ios, read_ios)
VMEM_SW_BACKING_COUNTER_SHOW(0, write_ios, write_ios)
VMEM_SW_BACKING_COUNTER_SHOW(1, write_ios, write_ios)
VMEM_SW_BACKING_COUNTER_SHOW(0, io_errors, io_errors)
VMEM_SW_BACKING_COUNTER_SHOW(1, io_errors, io_errors)
static DEVICE_ATTR_RO(backing0_size);
static DEVICE_ATTR_RO(backing1_size);
static DEVICE_ATTR_RO(backing0_read_ios);
static DEVICE_ATTR_RO(backing1_read_ios);
static DEVICE_ATTR_RO(backing0_write_ios);
static DEVICE_ATTR_RO(backing1_write_ios);
static DEVICE_ATTR_RO(backing0_io_errors);
static DEVICE_ATTR_RO(backing1_io_errors);

static ssize_t ram_allocated_show(struct device *device,
				  struct device_attribute *attr, char *buf)
{
	struct vmem_sw_dev *dev = dev_get_drvdata(device);

	return sysfs_emit(buf, "%lld\n",
			  atomic64_read(&dev->ram_allocated));
}
static DEVICE_ATTR_RO(ram_allocated);

#define VMEM_SW_COUNTER_ATTR(_name)					\
static ssize_t _name##_show(struct device *device,			\
			    struct device_attribute *attr, char *buf)	\
{									\
	struct vmem_sw_dev *dev = dev_get_drvdata(device);		\
									\
	return sysfs_emit(buf, "%lld\n", atomic64_read(&dev->_name));	\
}									\
static DEVICE_ATTR_RO(_name)

VMEM_SW_COUNTER_ATTR(faults);
VMEM_SW_COUNTER_ATTR(evictions);
VMEM_SW_COUNTER_ATTR(read_ios);
VMEM_SW_COUNTER_ATTR(write_ios);
VMEM_SW_COUNTER_ATTR(io_errors);

static const char *vmem_sw_prefetch_name(u32 policy)
{
	switch (policy) {
	case VMEM_PREFETCH_OFF:
		return "off";
	case VMEM_PREFETCH_SEQUENTIAL:
		return "sequential";
	case VMEM_PREFETCH_STRIDE:
		return "stride";
	case VMEM_PREFETCH_ADAPTIVE:
		return "adaptive";
	default:
		return "unknown";
	}
}

static ssize_t prefetch_policy_show(struct device *device,
				    struct device_attribute *attr, char *buf)
{
	struct vmem_sw_dev *dev = dev_get_drvdata(device);
	u32 policy;
	u32 depth;

	mutex_lock(&dev->cache_lock);
	policy = dev->prefetch_policy;
	depth = dev->prefetch_depth;
	mutex_unlock(&dev->cache_lock);
	return sysfs_emit(buf, "%s %u\n",
			  vmem_sw_prefetch_name(policy), depth);
}

static ssize_t prefetch_policy_store(struct device *device,
				     struct device_attribute *attr,
				     const char *buf, size_t count)
{
	struct vmem_sw_dev *dev = dev_get_drvdata(device);
	char name[32];
	char depth_text[32];
	char extra;
	u32 policy;
	u32 depth = 4;
	int parsed;
	int ret;

	parsed = sscanf(buf, "%31s %31s %c", name, depth_text, &extra);
	if (parsed < 1 || parsed > 2)
		return -EINVAL;
	if (parsed == 2) {
		ret = kstrtou32(depth_text, 0, &depth);
		if (ret)
			return ret;
	}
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
		depth = clamp_t(u32, depth, 1, VMEM_SW_PREFETCH_MAX_DEPTH);
	mutex_lock(&dev->cache_lock);
	dev->prefetch_policy = policy;
	dev->prefetch_depth = depth;
	dev->prefetch_last_page = U64_MAX;
	dev->prefetch_last_stride = 0;
	mutex_unlock(&dev->cache_lock);
	return count;
}
static DEVICE_ATTR_RW(prefetch_policy);

static ssize_t prefetch_hint_store(struct device *device,
				   struct device_attribute *attr,
				   const char *buf, size_t count)
{
	struct vmem_sw_dev *dev = dev_get_drvdata(device);
	char offset_text[32];
	char length_text[32];
	char extra;
	u64 offset;
	u64 length = dev->layout.stripe_size;
	int parsed;
	int ret;

	parsed = sscanf(buf, "%31s %31s %c", offset_text, length_text,
		       &extra);
	if (parsed < 1 || parsed > 2)
		return -EINVAL;
	ret = kstrtou64(offset_text, 16, &offset);
	if (ret)
		return ret;
	if (parsed == 2) {
		ret = kstrtou64(length_text, 16, &length);
		if (ret)
			return ret;
	}
	ret = vmem_sw_prefetch_ssd(dev, offset, length);
	return ret ? ret : count;
}
static DEVICE_ATTR_WO(prefetch_hint);

static struct attribute *vmem_sw_attrs[] = {
	&dev_attr_size.attr,
	&dev_attr_backend.attr,
	&dev_attr_ram_size.attr,
	&dev_attr_ssd_size.attr,
	&dev_attr_stripe_size.attr,
	&dev_attr_cache_limit.attr,
	&dev_attr_cache_used.attr,
	&dev_attr_dirty_bytes.attr,
	&dev_attr_nvme_dev.attr,
	&dev_attr_nvme_devs.attr,
	&dev_attr_target_bdf.attr,
	&dev_attr_target_bdfs.attr,
	&dev_attr_backing_count.attr,
	&dev_attr_backing0_size.attr,
	&dev_attr_backing1_size.attr,
	&dev_attr_backing0_read_ios.attr,
	&dev_attr_backing1_read_ios.attr,
	&dev_attr_backing0_write_ios.attr,
	&dev_attr_backing1_write_ios.attr,
	&dev_attr_backing0_io_errors.attr,
	&dev_attr_backing1_io_errors.attr,
	&dev_attr_ram_allocated.attr,
	&dev_attr_faults.attr,
	&dev_attr_evictions.attr,
	&dev_attr_read_ios.attr,
	&dev_attr_write_ios.attr,
	&dev_attr_io_errors.attr,
	&dev_attr_prefetch_policy.attr,
	&dev_attr_prefetch_hint.attr,
	NULL,
};
ATTRIBUTE_GROUPS(vmem_sw);

static int __init vmem_sw_init(void)
{
	struct vmem_sw_config config;
	const char *paths[VMEM_SW_MAX_BACKINGS];
	const char *bdfs[VMEM_SW_MAX_BACKINGS];
	u64 stripe_bytes;
	struct vmem_sw_dev *dev;
	unsigned int i;
	int ret;

	ret = vmem_sw_parse_config(&config);
	if (ret)
		return ret;
	if (check_mul_overflow((u64)stripe_size_mib, (u64)SZ_1M,
			       &stripe_bytes) || !stripe_bytes)
		return -EINVAL;
	for (i = 0; i < config.nr_backings; i++) {
		paths[i] = config.paths[i];
		bdfs[i] = config.bdfs[i];
	}

	dev = kzalloc(sizeof(*dev), GFP_KERNEL);
	if (!dev)
		return -ENOMEM;

	ret = vmem_sw_open_backings(dev, paths, bdfs, config.sizes,
				    config.nr_backings, stripe_bytes);
	if (ret)
		goto out_free;

	dev->layout.ssd_size = dev->backing_layout.aggregate_size;
	ret = vmem_sw_build_layout(dev, dev->backing_layout.aggregate_size);
	if (ret)
		goto out_close;
	if (dev->layout.logical_size !=
	    dev->layout.ssd_size + dev->layout.ram_size) {
		ret = -EINVAL;
		goto out_close;
	}

	for (i = 0; i < dev->nr_backings; i++)
		pr_info("vmem_sw: backing%u %s at %s size=%llu\n", i,
			dev->backings[i].nvme_path,
			dev->backings[i].target_bdf, dev->backings[i].size);
	pr_info("vmem_sw: validated %u backing(s): ssd=%llu ram=%llu stripe=%llu cache=%llu logical=%llu\n",
		dev->nr_backings, dev->layout.ssd_size, dev->layout.ram_size,
		dev->layout.stripe_size,
		dev->cache_limit_pages << PAGE_SHIFT,
		dev->layout.logical_size);

	ret = vmem_sw_cache_init(dev);
	if (ret)
		goto out_close;

	ret = alloc_chrdev_region(&dev->devno, 0, 1, VMEM_SW_NAME);
	if (ret)
		goto out_cache;
	cdev_init(&dev->cdev, &vmem_sw_fops);
	dev->cdev.owner = THIS_MODULE;
	ret = cdev_add(&dev->cdev, dev->devno, 1);
	if (ret)
		goto out_chrdev;

	dev->class = class_create(VMEM_SW_NAME);
	if (IS_ERR(dev->class)) {
		ret = PTR_ERR(dev->class);
		dev->class = NULL;
		goto out_cdev;
	}

	dev->device = device_create_with_groups(dev->class, NULL, dev->devno,
						dev, vmem_sw_groups, "vmem0");
	if (IS_ERR(dev->device)) {
		ret = PTR_ERR(dev->device);
		dev->device = NULL;
		goto out_class;
	}

	vmem_sw_global = dev;
	pr_info("vmem_sw: registered /dev/vmem0 size=%llu\n",
		dev->layout.logical_size);
	return 0;

out_class:
	class_destroy(dev->class);
out_cdev:
	cdev_del(&dev->cdev);
out_chrdev:
	unregister_chrdev_region(dev->devno, 1);
out_cache:
	vmem_sw_cache_destroy(dev);
out_close:
	vmem_sw_close_backings(dev);
out_free:
	kfree(dev);
	return ret;
}

static void __exit vmem_sw_exit(void)
{
	struct vmem_sw_dev *dev = vmem_sw_global;
	int ret;

	if (!dev)
		return;
	vmem_sw_global = NULL;
	device_destroy(dev->class, dev->devno);
	ret = vmem_sw_flush_all(dev);
	if (ret)
		pr_err("vmem_sw: final SSD writeback failed: %d\n", ret);
	class_destroy(dev->class);
	cdev_del(&dev->cdev);
	unregister_chrdev_region(dev->devno, 1);
	vmem_sw_cache_destroy(dev);
	vmem_sw_close_backings(dev);
	kfree(dev);
}

module_init(vmem_sw_init);
module_exit(vmem_sw_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("software-striped fault-driven vmem");
MODULE_VERSION("1.0");
