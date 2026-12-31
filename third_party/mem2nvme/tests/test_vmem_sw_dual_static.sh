#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
internal="$repo_root/host/vmem_sw_internal.h"
io="$repo_root/host/vmem_sw_io.c"
main="$repo_root/host/vmem_sw_main.c"

grep -q 'struct vmem_sw_backing {' "$internal"
grep -q 'backings\[VMEM_SW_MAX_BACKINGS\]' "$internal"
grep -q 'struct vmem_sw_backing_layout backing_layout;' "$internal"
grep -q 'unsigned int nr_backings;' "$internal"
grep -q 'vmem_sw_open_backings' "$io"
grep -q 'vmem_sw_close_backings' "$io"
grep -q 'struct vmem_sw_backing_mapping mapping' "$io"
grep -q 'vmem_sw_map_backing(&dev->backing_layout' "$io"
grep -q 'bio_alloc(backing->bdev' "$io"
grep -q 'for (i = 0; i < dev->nr_backings; i++)' "$io"
grep -q 'blkdev_issue_flush(backing->bdev)' "$io"
grep -q 'mapping.contiguous < PAGE_SIZE' "$io"
! grep -q 'shell_driver_' "$io"

for param in nvme_devs target_bdfs expected_ssd_sizes_bytes; do
	grep -q "module_param(${param}, charp, 0444)" "$main"
done
for attr in backing_count nvme_devs target_bdfs backing0_size backing1_size \
	backing0_read_ios backing1_read_ios backing0_write_ios \
	backing1_write_ios backing0_io_errors backing1_io_errors; do
	grep -q "DEVICE_ATTR_RO(${attr})" "$main"
done
grep -q 'dev->layout.ssd_size = dev->backing_layout.aggregate_size' "$main"
grep -q 'ram_size_gib = 28' "$main"

echo "vmem_sw dual backing static contract: PASS"
