/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _NVMEX_VMEM_SW_INTERNAL_H
#define _NVMEX_VMEM_SW_INTERNAL_H

#include <linux/atomic.h>
#include <linux/blkdev.h>
#include <linux/cdev.h>
#include <linux/list.h>
#include <linux/mm.h>
#include <linux/mutex.h>
#include <linux/pci.h>
#include <linux/types.h>
#include <linux/xarray.h>

#include "shell.h"
#include "vmem_sw_backing.h"
#include "vmem_sw_layout.h"

#define VMEM_SW_NAME "vmem"
#define VMEM_SW_PREFETCH_MAX_DEPTH 64U

#ifdef VMEM_SW_TESTING
extern unsigned int vmem_sw_test_fail_read;
extern unsigned int vmem_sw_test_fail_write;
extern unsigned int vmem_sw_test_fail_flush;
#endif

struct vmem_sw_cache_entry {
	struct page *page;
	u64 ssd_page;
	u64 logical_page;
	bool dirty;
	struct list_head lru;
};

struct vmem_sw_backing {
	struct file *bdev_file;
	struct block_device *bdev;
	struct pci_dev *target_pdev;
	u64 size;
	atomic64_t read_ios;
	atomic64_t write_ios;
	atomic64_t flushes;
	atomic64_t io_errors;
	char nvme_path[128];
	char target_bdf[16];
};

struct vmem_sw_dev {
	struct vmem_sw_layout layout;
	struct vmem_sw_backing backings[VMEM_SW_MAX_BACKINGS];
	struct vmem_sw_backing_layout backing_layout;
	unsigned int nr_backings;
	struct xarray ram_pages;
	struct xarray ssd_pages;
	struct list_head cache_lru;
	struct mutex cache_lock;
	u64 cache_limit_pages;
	u64 cache_pages;
	u32 prefetch_policy;
	u32 prefetch_depth;
	u64 prefetch_last_page;
	u64 prefetch_last_stride;
	struct address_space *mapping;
	struct cdev cdev;
	struct device *device;
	dev_t devno;
	struct class *class;
	atomic64_t ram_allocated;
	atomic64_t dirty_bytes;
	atomic64_t faults;
	atomic64_t evictions;
	atomic64_t read_ios;
	atomic64_t write_ios;
	atomic64_t io_errors;
};

int vmem_sw_open_backings(struct vmem_sw_dev *dev,
		const char *const paths[], const char *const bdfs[],
		const u64 expected_sizes[], unsigned int nr_backings,
		u64 stripe_size);
void vmem_sw_close_backings(struct vmem_sw_dev *dev);
int vmem_sw_page_io(struct vmem_sw_dev *dev, struct page *page,
		    u64 ssd_offset, bool write);
int vmem_sw_page_io_batch(struct vmem_sw_dev *dev, struct page **pages,
			  u64 *ssd_offsets, int n, bool write);
int vmem_sw_issue_flush(struct vmem_sw_dev *dev);

int vmem_sw_cache_init(struct vmem_sw_dev *dev);
void vmem_sw_cache_destroy(struct vmem_sw_dev *dev);
int vmem_sw_flush_all(struct vmem_sw_dev *dev);
int vmem_sw_prefetch_ssd(struct vmem_sw_dev *dev, u64 offset, u64 length);
int vmem_sw_prefetch_logical(struct vmem_sw_dev *dev, u64 offset, u64 length);
int vmem_sw_prefetch_batch(struct vmem_sw_dev *dev, const u64 *logical_offsets,
			   u32 count);
int vmem_sw_read_batch(struct vmem_sw_dev *dev, const u64 *logical_offsets,
		       const u64 *user_dests, u32 count);
int vmem_sw_read_cached(struct vmem_sw_dev *dev, const u64 *logical_offsets,
			const u64 *user_dests, u8 *hit, u32 count);
int vmem_sw_mmap(struct file *file, struct vm_area_struct *vma);

#endif
