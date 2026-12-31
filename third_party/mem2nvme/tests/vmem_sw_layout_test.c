#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "vmem_sw_layout.h"

int main(void)
{
	const struct vmem_sw_layout l = {
		.ram_size = 34359738368ULL,
		.ssd_size = 1920383410176ULL,
		.logical_size = 1954743148544ULL,
		.stripe_size = 2097152ULL,
		.ram_stripes = 16384,
		.ssd_stripes = 915710,
		.full_stripes = 932094,
		.full_span = 1954742796288ULL,
		.ssd_tail = 352256,
	};
	struct vmem_sw_mapping m;
	uint64_t ram_seen = 0;
	uint64_t ssd_seen = 0;
	uint64_t i;

	for (i = 0; i < l.full_stripes; i++) {
		assert(vmem_sw_map_offset(&l, i * l.stripe_size, &m) == 0);
		if (m.tier == VMEM_SW_TIER_RAM) {
			assert(m.tier_offset == ram_seen * l.stripe_size);
			ram_seen++;
		} else {
			assert(m.tier == VMEM_SW_TIER_SSD);
			assert(m.tier_offset == ssd_seen * l.stripe_size);
			ssd_seen++;
		}
		assert(m.contiguous == l.stripe_size);
	}
	assert(ram_seen == l.ram_stripes);
	assert(ssd_seen == l.ssd_stripes);
	assert(vmem_sw_map_offset(&l, l.full_span, &m) == 0);
	assert(m.tier == VMEM_SW_TIER_SSD);
	assert(m.tier_offset == l.ssd_stripes * l.stripe_size);
	assert(m.contiguous == l.ssd_tail);
	assert(vmem_sw_map_offset(&l, l.logical_size - 4096, &m) == 0);
	assert(m.tier_offset == l.ssd_size - 4096);
	assert(m.contiguous == 4096);
	assert(vmem_sw_map_offset(&l, l.logical_size, &m) == -1);
	puts("vmem_sw mapper: PASS");
	return 0;
}
