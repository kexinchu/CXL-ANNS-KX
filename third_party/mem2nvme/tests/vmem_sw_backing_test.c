#include <assert.h>
#include <stdint.h>

#include "../host/vmem_sw_backing.h"

#define SSD_BYTES 1920383410176ULL
#define STRIPE 2097152ULL

int main(void)
{
	struct vmem_sw_backing_layout l = {
		.nr_backings = 2,
		.stripe_size = STRIPE,
		.size = { SSD_BYTES, SSD_BYTES },
	};
	struct vmem_sw_backing_mapping m;
	uint64_t full = SSD_BYTES / STRIPE;
	uint64_t tail = SSD_BYTES % STRIPE;
	uint64_t striped_span = 2 * full * STRIPE;

	assert(vmem_sw_backing_layout_init(&l) == 0);
	assert(l.aggregate_size == 2 * SSD_BYTES);

	assert(vmem_sw_map_backing(&l, 0, &m) == 0);
	assert(m.backing == 0 && m.offset == 0 && m.contiguous == STRIPE);
	assert(vmem_sw_map_backing(&l, STRIPE, &m) == 0);
	assert(m.backing == 1 && m.offset == 0 && m.contiguous == STRIPE);
	assert(vmem_sw_map_backing(&l, 2 * STRIPE, &m) == 0);
	assert(m.backing == 0 && m.offset == STRIPE);

	assert(vmem_sw_map_backing(&l, striped_span - 1, &m) == 0);
	assert(m.backing == 1 && m.offset == full * STRIPE - 1);
	assert(m.contiguous == 1);

	assert(vmem_sw_map_backing(&l, striped_span, &m) == 0);
	assert(m.backing == 0 && m.offset == full * STRIPE);
	assert(m.contiguous == tail);
	assert(vmem_sw_map_backing(&l, striped_span + tail, &m) == 0);
	assert(m.backing == 1 && m.offset == full * STRIPE);
	assert(m.contiguous == tail);
	assert(vmem_sw_map_backing(&l, 2 * SSD_BYTES - 1, &m) == 0);
	assert(m.backing == 1 && m.offset == SSD_BYTES - 1);
	assert(m.contiguous == 1);
	assert(vmem_sw_map_backing(&l, 2 * SSD_BYTES, &m) != 0);

	/* 4 KiB pages that a PREFETCH_BATCH must not merge across devices. */
	assert(vmem_sw_map_backing(&l, STRIPE - 4096, &m) == 0);
	assert(m.backing == 0 && m.offset == STRIPE - 4096);
	assert(m.contiguous == 4096);
	assert(vmem_sw_map_backing(&l, STRIPE, &m) == 0);
	assert(m.backing == 1 && m.offset == 0);

	l = (struct vmem_sw_backing_layout){
		.nr_backings = 1,
		.stripe_size = STRIPE,
		.size = { SSD_BYTES, 0 },
	};
	assert(vmem_sw_backing_layout_init(&l) == 0);
	assert(vmem_sw_map_backing(&l, STRIPE + 4096, &m) == 0);
	assert(m.backing == 0 && m.offset == STRIPE + 4096);

	return 0;
}
