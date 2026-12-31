#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
shell_h="$repo_root/host/shell.h"
mem2nvme_c="$repo_root/host/mem2nvme.c"
vmem_c="$repo_root/host/vmem.c"

test -f "$shell_h"
test -f "$mem2nvme_c"
test -f "$vmem_c"

grep -q "struct vmem_prefetch_hint" "$shell_h"
grep -q "VMEM_IOC_PREFETCH_HINT" "$shell_h"

grep -q "VMEM_PREFETCH_MAX_DEPTH" "$vmem_c"
grep -q "vmem_prefetch_range" "$vmem_c"
grep -q "vmem_prefetch_after_miss" "$vmem_c"
grep -q "shell_driver_write_prefetch_hint" "$vmem_c"
grep -q "HPS_PAGE_FETCH" "$vmem_c"
grep -q "VMEM_IOC_PREFETCH_HINT" "$vmem_c"
grep -q "DEVICE_ATTR_WO(prefetch_hint)" "$vmem_c"
grep -q "sscanf(buf, \"%31s %u\"" "$vmem_c"
grep -q "vmem_prefetch_after_miss(vmem, ssd_block)" "$vmem_c"
grep -q "size == U64_MAX" "$mem2nvme_c"
grep -q "status > HPS_STATUS_ERROR" "$mem2nvme_c"
grep -q "return -EOPNOTSUPP" "$mem2nvme_c"
grep -q "mem2nvme_read_prefetch_cfg" "$mem2nvme_c"
grep -q "shell_driver_hps_status(&hps_status)" "$vmem_c"
