// SPDX-License-Identifier: GPL-2.0

#include <linux/file.h>
#include <linux/slab.h>

#include "vmem_sw_internal.h"

#ifdef VMEM_SW_TESTING
static bool vmem_sw_test_consume_failure(unsigned int *remaining)
{
	if (!*remaining)
		return false;
	(*remaining)--;
	return true;
}
#endif

static int vmem_sw_parse_bdf(const char *bdf, unsigned int *domain,
			     unsigned int *bus, unsigned int *slot,
			     unsigned int *function)
{
	int consumed = 0;

	if (sscanf(bdf, "%x:%x:%x.%x%n", domain, bus, slot, function,
		   &consumed) != 4 ||
	    bdf[consumed] != '\0')
		return -EINVAL;
	if (*domain > 0xffff || *bus > 0xff || *slot > 0x1f ||
	    *function > 7)
		return -EINVAL;
	return 0;
}

static int vmem_sw_open_one_backing(struct vmem_sw_dev *dev,
		struct vmem_sw_backing *backing, const char *path,
		const char *bdf, u64 expected_size)
{
	struct device *ancestor;
	struct pci_dev *expected_pdev;
	unsigned int domain;
	unsigned int bus;
	unsigned int slot;
	unsigned int function;
	u64 detected_size;
	int ret;

	ret = vmem_sw_parse_bdf(bdf, &domain, &bus, &slot, &function);
	if (ret)
		return ret;

	expected_pdev = pci_get_domain_bus_and_slot(domain, bus,
						    PCI_DEVFN(slot, function));
	if (!expected_pdev)
		return -ENODEV;

	backing->bdev_file = bdev_file_open_by_path(path,
			BLK_OPEN_READ | BLK_OPEN_WRITE | BLK_OPEN_EXCL,
			dev, NULL);
	if (IS_ERR(backing->bdev_file)) {
		ret = PTR_ERR(backing->bdev_file);
		backing->bdev_file = NULL;
		goto out_put_pci;
	}
	backing->bdev = file_bdev(backing->bdev_file);

	if (bdev_is_partition(backing->bdev)) {
		ret = -EINVAL;
		goto out_close;
	}

	ancestor = disk_to_dev(backing->bdev->bd_disk);
	while (ancestor && !dev_is_pci(ancestor))
		ancestor = ancestor->parent;
	if (!ancestor || to_pci_dev(ancestor) != expected_pdev) {
		pr_err("vmem_sw: backing PCI BDF mismatch: expected %s, found %s\n",
		       bdf, ancestor ? dev_name(ancestor) : "none");
		ret = -ENODEV;
		goto out_close;
	}

	detected_size = bdev_nr_bytes(backing->bdev);
	if (expected_size != detected_size) {
		pr_err("vmem_sw: backing capacity mismatch: expected %llu, found %llu\n",
		       expected_size, detected_size);
		ret = -EINVAL;
		goto out_close;
	}

	ret = strscpy(backing->nvme_path, path, sizeof(backing->nvme_path));
	if (ret < 0)
		goto out_close;
	ret = strscpy(backing->target_bdf, pci_name(expected_pdev),
		      sizeof(backing->target_bdf));
	if (ret < 0)
		goto out_close;

	backing->target_pdev = expected_pdev;
	backing->size = detected_size;
	atomic64_set(&backing->read_ios, 0);
	atomic64_set(&backing->write_ios, 0);
	atomic64_set(&backing->flushes, 0);
	atomic64_set(&backing->io_errors, 0);
	return 0;

out_close:
	fput(backing->bdev_file);
	backing->bdev_file = NULL;
	backing->bdev = NULL;
out_put_pci:
	pci_dev_put(expected_pdev);
	return ret;
}

static void vmem_sw_close_one_backing(struct vmem_sw_backing *backing)
{
	if (backing->bdev_file)
		fput(backing->bdev_file);
	backing->bdev_file = NULL;
	backing->bdev = NULL;
	if (backing->target_pdev)
		pci_dev_put(backing->target_pdev);
	backing->target_pdev = NULL;
	backing->size = 0;
	backing->nvme_path[0] = '\0';
	backing->target_bdf[0] = '\0';
}

int vmem_sw_open_backings(struct vmem_sw_dev *dev,
		const char *const paths[], const char *const bdfs[],
		const u64 expected_sizes[], unsigned int nr_backings,
		u64 stripe_size)
{
	unsigned int i;
	int ret;

	if (!dev || !paths || !bdfs || !expected_sizes ||
	    (nr_backings != 1 && nr_backings != 2) || dev->nr_backings)
		return -EINVAL;

	memset(&dev->backing_layout, 0, sizeof(dev->backing_layout));
	dev->backing_layout.nr_backings = nr_backings;
	dev->backing_layout.stripe_size = stripe_size;
	for (i = 0; i < nr_backings; i++) {
		ret = vmem_sw_open_one_backing(dev, &dev->backings[i],
						paths[i], bdfs[i],
						expected_sizes[i]);
		if (ret)
			goto out_close;
		dev->nr_backings++;
		dev->backing_layout.size[i] = dev->backings[i].size;
	}

	if (nr_backings == 2 &&
	    (dev->backings[0].bdev == dev->backings[1].bdev ||
	     dev->backings[0].target_pdev == dev->backings[1].target_pdev)) {
		ret = -EINVAL;
		goto out_close;
	}
	if (vmem_sw_backing_layout_init(&dev->backing_layout)) {
		ret = -EINVAL;
		goto out_close;
	}

	return 0;

out_close:
	vmem_sw_close_backings(dev);
	return ret;
}

void vmem_sw_close_backings(struct vmem_sw_dev *dev)
{
	if (!dev)
		return;
	while (dev->nr_backings) {
		dev->nr_backings--;
		vmem_sw_close_one_backing(&dev->backings[dev->nr_backings]);
	}
	memset(&dev->backing_layout, 0, sizeof(dev->backing_layout));
}

int vmem_sw_page_io(struct vmem_sw_dev *dev, struct page *page,
		    u64 offset, bool write)
{
	const u64 length = PAGE_SIZE;
	struct vmem_sw_backing_mapping mapping;
	struct vmem_sw_backing *backing;
	struct bio *bio;
	int ret;

	if (!dev->nr_backings || !page || !IS_ALIGNED(offset, PAGE_SIZE) ||
	    offset > dev->layout.ssd_size ||
	    length > dev->layout.ssd_size - offset)
		return -EINVAL;
	ret = vmem_sw_map_backing(&dev->backing_layout, offset, &mapping);
	if (ret || mapping.contiguous < PAGE_SIZE)
		return -EINVAL;
	backing = &dev->backings[mapping.backing];
	if (!backing->bdev)
		return -ENODEV;

#ifdef VMEM_SW_TESTING
	if (vmem_sw_test_consume_failure(write ?
					 &vmem_sw_test_fail_write :
					 &vmem_sw_test_fail_read)) {
		atomic64_inc(&backing->io_errors);
		atomic64_inc(&dev->io_errors);
		return -EIO;
	}
#endif

	bio = bio_alloc(backing->bdev, 1,
			write ? REQ_OP_WRITE | REQ_SYNC : REQ_OP_READ,
			GFP_KERNEL);
	bio->bi_iter.bi_sector = mapping.offset >> SECTOR_SHIFT;
	if (bio_add_page(bio, page, PAGE_SIZE, 0) != PAGE_SIZE) {
		bio_put(bio);
		return -EIO;
	}

	ret = submit_bio_wait(bio);
	bio_put(bio);
	if (ret) {
		atomic64_inc(&backing->io_errors);
		atomic64_inc(&dev->io_errors);
		return ret;
	}
	if (write) {
		atomic64_inc(&backing->write_ios);
		atomic64_inc(&dev->write_ios);
	} else {
		atomic64_inc(&backing->read_ios);
		atomic64_inc(&dev->read_ios);
	}
	return 0;
}

struct vmem_sw_batch_ctx {
	atomic_t pending;
	struct completion done;
	blk_status_t status;
};

struct vmem_sw_batch_item {
	struct page *page;
	u64 local_off;
	u32 backing;
};

static void vmem_sw_batch_end_io(struct bio *bio)
{
	struct vmem_sw_batch_ctx *ctx = bio->bi_private;

	if (bio->bi_status && !ctx->status)
		ctx->status = bio->bi_status;
	if (atomic_dec_and_test(&ctx->pending))
		complete(&ctx->done);
	bio_put(bio);
}

static bool vmem_sw_batch_item_before(const struct vmem_sw_batch_item *a,
				      const struct vmem_sw_batch_item *b)
{
	if (a->backing != b->backing)
		return a->backing < b->backing;
	return a->local_off < b->local_off;
}

/*
 * Map each aggregate SSD offset onto a backing, sort by (backing, local
 * offset), merge adjacent pages on the same device, and submit all bios
 * before waiting once. Dual-disk batches can keep both nvmex queues busy.
 */
int vmem_sw_page_io_batch(struct vmem_sw_dev *dev, struct page **pages,
			  u64 *ssd_offsets, int n, bool write)
{
	struct vmem_sw_batch_ctx ctx;
	struct vmem_sw_batch_item *items;
	unsigned int max_segs[VMEM_SW_MAX_BACKINGS];
	u64 submitted[VMEM_SW_MAX_BACKINGS] = { };
	int *ord;
	int i;
	int nbio = 0;
	unsigned int b;

	if (!dev->nr_backings || n <= 0)
		return -EINVAL;

	items = kmalloc_array(n, sizeof(*items), GFP_KERNEL);
	ord = kmalloc_array(n, sizeof(*ord), GFP_KERNEL);
	if (!items || !ord) {
		kfree(items);
		kfree(ord);
		return -ENOMEM;
	}

	for (i = 0; i < n; i++) {
		struct vmem_sw_backing_mapping mapping;
		u64 offset = ssd_offsets[i];

		if (!pages[i] || !IS_ALIGNED(offset, PAGE_SIZE) ||
		    offset > dev->layout.ssd_size ||
		    PAGE_SIZE > dev->layout.ssd_size - offset) {
			kfree(items);
			kfree(ord);
			return -EINVAL;
		}
		if (vmem_sw_map_backing(&dev->backing_layout, offset,
					&mapping) ||
		    mapping.contiguous < PAGE_SIZE ||
		    mapping.backing >= dev->nr_backings ||
		    !dev->backings[mapping.backing].bdev) {
			kfree(items);
			kfree(ord);
			return -EINVAL;
		}
		items[i].page = pages[i];
		items[i].local_off = mapping.offset;
		items[i].backing = mapping.backing;
	}

	for (i = 0; i < n; i++)
		ord[i] = i;
	for (i = 1; i < n; i++) {
		int oi = ord[i];
		int j = i;

		while (j > 0 &&
		       vmem_sw_batch_item_before(&items[oi],
						 &items[ord[j - 1]])) {
			ord[j] = ord[j - 1];
			j--;
		}
		ord[j] = oi;
	}

	for (b = 0; b < dev->nr_backings; b++) {
		max_segs[b] = queue_max_segments(
			bdev_get_queue(dev->backings[b].bdev));
		if (max_segs[b] < 1)
			max_segs[b] = 1;
	}

	i = 0;
	while (i < n) {
		u32 backing = items[ord[i]].backing;
		int run = 1;

		while (i + run < n && run < (int)max_segs[backing] &&
		       items[ord[i + run]].backing == backing &&
		       items[ord[i + run]].local_off ==
			       items[ord[i]].local_off +
				       (u64)run * PAGE_SIZE)
			run++;
		nbio++;
		i += run;
	}

	init_completion(&ctx.done);
	ctx.status = 0;
	atomic_set(&ctx.pending, nbio);

	i = 0;
	while (i < n) {
		struct bio *bio;
		struct vmem_sw_backing *backing;
		u32 backing_idx = items[ord[i]].backing;
		int run = 1;
		int k;
		int added = 0;

		while (i + run < n && run < (int)max_segs[backing_idx] &&
		       items[ord[i + run]].backing == backing_idx &&
		       items[ord[i + run]].local_off ==
			       items[ord[i]].local_off +
				       (u64)run * PAGE_SIZE)
			run++;

		backing = &dev->backings[backing_idx];
		bio = bio_alloc(backing->bdev, run,
				write ? REQ_OP_WRITE | REQ_SYNC : REQ_OP_READ,
				GFP_KERNEL);
		bio->bi_iter.bi_sector =
			items[ord[i]].local_off >> SECTOR_SHIFT;
		for (k = 0; k < run; k++) {
			if (bio_add_page(bio, items[ord[i + k]].page,
					 PAGE_SIZE, 0) != PAGE_SIZE)
				break;
			added++;
		}
		if (!added) {
			bio_put(bio);
			ctx.status = BLK_STS_IOERR;
			if (atomic_dec_and_test(&ctx.pending))
				complete(&ctx.done);
			i += run;
			continue;
		}
		bio->bi_private = &ctx;
		bio->bi_end_io = vmem_sw_batch_end_io;
		submit_bio(bio);
		submitted[backing_idx] += added;
		if (added != run)
			ctx.status = BLK_STS_IOERR;
		i += run;
	}

	wait_for_completion(&ctx.done);
	kfree(items);
	kfree(ord);

	if (ctx.status) {
		for (b = 0; b < dev->nr_backings; b++)
			atomic64_inc(&dev->backings[b].io_errors);
		atomic64_inc(&dev->io_errors);
		return -EIO;
	}
	for (b = 0; b < dev->nr_backings; b++) {
		if (!submitted[b])
			continue;
		if (write) {
			atomic64_add(submitted[b],
				     &dev->backings[b].write_ios);
			atomic64_add(submitted[b], &dev->write_ios);
		} else {
			atomic64_add(submitted[b],
				     &dev->backings[b].read_ios);
			atomic64_add(submitted[b], &dev->read_ios);
		}
	}
	return 0;
}

int vmem_sw_issue_flush(struct vmem_sw_dev *dev)
{
	unsigned int i;
	int first_error = 0;

	if (!dev->nr_backings)
		return -ENODEV;
	for (i = 0; i < dev->nr_backings; i++) {
		struct vmem_sw_backing *backing = &dev->backings[i];
		int ret;

#ifdef VMEM_SW_TESTING
		if (vmem_sw_test_consume_failure(&vmem_sw_test_fail_flush))
			ret = -EIO;
		else
#endif
			ret = blkdev_issue_flush(backing->bdev);
		if (ret) {
			atomic64_inc(&backing->io_errors);
			atomic64_inc(&dev->io_errors);
			if (!first_error)
				first_error = ret;
		} else {
			atomic64_inc(&backing->flushes);
		}
	}
	return first_error;
}
