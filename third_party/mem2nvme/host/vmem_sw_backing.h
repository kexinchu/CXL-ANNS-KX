/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _NVMEX_VMEM_SW_BACKING_H
#define _NVMEX_VMEM_SW_BACKING_H

#include <linux/types.h>

#ifdef __KERNEL__
#include <linux/mm.h>
#define VMEM_SW_BACKING_PAGE_SIZE ((__u64)PAGE_SIZE)
#else
#define VMEM_SW_BACKING_PAGE_SIZE 4096ULL
#endif

#define VMEM_SW_MAX_BACKINGS 2U

struct vmem_sw_backing_layout {
	__u32 nr_backings;
	__u32 _reserved;
	__u64 stripe_size;
	__u64 size[VMEM_SW_MAX_BACKINGS];
	__u64 full_stripes_per_backing;
	__u64 striped_span;
	__u64 aggregate_size;
};

struct vmem_sw_backing_mapping {
	__u64 offset;
	__u64 contiguous;
	__u32 backing;
	__u32 _reserved;
};

static inline int vmem_sw_u64_add(__u64 a, __u64 b, __u64 *result)
{
	if (a > (~(__u64)0) - b)
		return -1;
	*result = a + b;
	return 0;
}

static inline int vmem_sw_u64_mul(__u64 a, __u64 b, __u64 *result)
{
	if (a && b > (~(__u64)0) / a)
		return -1;
	*result = a * b;
	return 0;
}

static inline int
vmem_sw_backing_layout_init(struct vmem_sw_backing_layout *l)
{
	__u64 full_bytes;
	__u64 aggregate;

	if (!l || (l->nr_backings != 1 && l->nr_backings != 2) ||
	    !l->stripe_size ||
	    l->stripe_size % VMEM_SW_BACKING_PAGE_SIZE || !l->size[0] ||
	    l->size[0] % VMEM_SW_BACKING_PAGE_SIZE)
		return -1;
	if (l->nr_backings == 2 &&
	    (!l->size[1] || l->size[1] != l->size[0] ||
	     l->size[1] % VMEM_SW_BACKING_PAGE_SIZE))
		return -1;

	l->full_stripes_per_backing = l->size[0] / l->stripe_size;
	if (vmem_sw_u64_mul(l->full_stripes_per_backing,
			     l->stripe_size, &full_bytes) ||
	    vmem_sw_u64_mul(full_bytes, l->nr_backings,
			     &l->striped_span))
		return -1;
	if (l->nr_backings == 1) {
		aggregate = l->size[0];
	} else if (vmem_sw_u64_add(l->size[0], l->size[1], &aggregate)) {
		return -1;
	}
	l->aggregate_size = aggregate;
	l->_reserved = 0;
	return l->striped_span <= l->aggregate_size ? 0 : -1;
}

static inline int
vmem_sw_map_backing(const struct vmem_sw_backing_layout *l,
		    __u64 aggregate_offset,
		    struct vmem_sw_backing_mapping *m)
{
	__u64 full_bytes;
	__u64 in_stripe;
	__u64 stripe;
	__u64 tail;

	if (!l || !m || !l->stripe_size || !l->nr_backings ||
	    aggregate_offset >= l->aggregate_size)
		return -1;

	if (l->nr_backings == 1) {
		m->backing = 0;
		m->offset = aggregate_offset;
		m->contiguous = l->aggregate_size - aggregate_offset;
		m->_reserved = 0;
		return 0;
	}

	full_bytes = l->full_stripes_per_backing * l->stripe_size;
	if (aggregate_offset < l->striped_span) {
		stripe = aggregate_offset / l->stripe_size;
		in_stripe = aggregate_offset % l->stripe_size;
		m->backing = stripe % l->nr_backings;
		m->offset = (stripe / l->nr_backings) * l->stripe_size +
			    in_stripe;
		m->contiguous = l->stripe_size - in_stripe;
	} else {
		tail = l->size[0] - full_bytes;
		aggregate_offset -= l->striped_span;
		if (aggregate_offset < tail) {
			m->backing = 0;
			m->offset = full_bytes + aggregate_offset;
			m->contiguous = tail - aggregate_offset;
		} else {
			aggregate_offset -= tail;
			if (aggregate_offset >= l->size[1] - full_bytes)
				return -1;
			m->backing = 1;
			m->offset = full_bytes + aggregate_offset;
			m->contiguous = l->size[1] - m->offset;
		}
	}
	m->_reserved = 0;
	return 0;
}

#endif
