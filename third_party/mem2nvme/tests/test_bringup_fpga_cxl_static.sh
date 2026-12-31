#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
s=$root/tools/bringup_fpga_cxl.sh
grep -q 'mmap.*resource0' "$s" && { echo "FAIL: script must not mmap resource0"; exit 1; }
grep -q 'allow_hps_mmio' "$s"
grep -q 'VMEM_ONLY=1' "$s"
grep -q -- '--switch' "$s"
grep -q 'exit 3' "$s"
echo "static bringup: PASS"
