#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
mem2="$repo_root/host/mem2nvme.c"
vmem="$repo_root/host/vmem.c"
shell="$repo_root/host/shell.h"

grep -q 'module_param(allow_hps_mmio, bool, 0644)' "$mem2"
grep -q 'if (!allow_hps_mmio)' "$mem2"
grep -q 'shell_driver_hps_mmio_allowed' "$shell"
grep -q 'EXPORT_SYMBOL_GPL(shell_driver_hps_mmio_allowed)' "$mem2"
grep -q 'skip 32GiB BAR memremap' "$vmem"
grep -q 'shell_driver_hps_mmio_allowed()' "$vmem"
grep -q 'DEVICE_ATTR_RO(hps_status)' "$mem2"
grep -q 'DEVICE_ATTR_WO(hps_nop)' "$mem2"
grep -q 'HPS_NOP' "$mem2"

# Userspace BAR mmap must stay out of these files.
! grep -E 'open\(.*resource0|mmap\(.*BAR' "$mem2" "$vmem"

echo "HPS MMIO gate static contract: PASS"
