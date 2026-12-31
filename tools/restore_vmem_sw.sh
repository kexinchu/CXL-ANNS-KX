#!/usr/bin/env bash
# 恢复的是软件代理，不是 CXL-DRAM。
# This restores the software memory-semantic proxy (host cache + NVMe), NOT CXL-DRAM.
# /dev/vmem0 = vmem_sw (host RAM map + cache + NVMe backing); not FPGA BAR / vmem.ko.
# Restore software CXL-SSD (/dev/vmem0) without switching kernels.
# Rebuilds vmem_sw for the *running* kernel if vermagic mismatches.
#
# Identity is resolved from CXL_ANNS_BDF0 / CXL_ANNS_SSD0_SN / CXL_ANNS_SSD_BYTES.
# Namespace name may drift after reboot.
# Serving 25M layout requires ram_size_gib=28 (stripe map).
#
# WARNING: the locked T2I-10M pagebin lives on the second backing disk.
# This script binds the first backing and will NOT see that image. For pagebin
# Oracle/hide use tools/run_oracle_host_window.sh (single-disk vmem_sw on the
# second disk). Never dual-stripe onto the live pagebin.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
# shellcheck disable=SC1091
source "$ROOT/tools/cxl_anns_hw.sh"
SRC_KO_DIR=${SRC_KO_DIR:-$ROOT/third_party/mem2nvme/host}
BDF=${BDF:-$CXL_ANNS_BDF0}
EXPECTED_SIZE=${EXPECTED_SIZE:-$CXL_ANNS_SSD_BYTES}
EXPECTED_SN=${EXPECTED_SN:-$CXL_ANNS_SSD0_SN}
RAM_GIB=28
CACHE_GIB=4
STRIPE_MIB=2

# Resolve namespace by BDF (name may be nvmeXn1 or nvmeXn2 after renumber).
NVME_NS=""
NVME_CHAR=""
for d in /sys/block/nvme*n*; do
  [[ -e "$d/size" ]] || continue
  pci=$(readlink -f "$d/device/device" 2>/dev/null || true)
  [[ "$(basename "$pci")" == "$BDF" ]] || continue
  BYTES_CAND=$(($(cat "$d/size") * 512))
  [[ "$BYTES_CAND" == "$EXPECTED_SIZE" ]] || continue
  NVME_NS="/dev/$(basename "$d")"
  # Controller chardev (namespace name index may not match ctrl index).
  ctrl=$(basename "$(readlink -f "$d/device")")
  NVME_CHAR="/dev/$ctrl"
  break
done
[[ -n "$NVME_NS" ]] || { echo "FAIL: no nvme namespace for $BDF size=$EXPECTED_SIZE"; exit 1; }

SN=$(nvme id-ctrl "$NVME_CHAR" 2>/dev/null | awk '/^sn /{print $3}')
BYTES=$(($(cat /sys/block/$(basename "$NVME_NS")/size) * 512))
echo "found $NVME_NS ctrl=$NVME_CHAR sn=$SN bytes=$BYTES"
[[ "$SN" == "$EXPECTED_SN" ]] || { echo "FAIL: serial mismatch (got '$SN')"; exit 1; }
[[ "$BYTES" == "$EXPECTED_SIZE" ]] || { echo "FAIL: size mismatch"; exit 1; }

# Build for running kernel if needed
KO="$SRC_KO_DIR/vmem_sw.ko"
NEED_BUILD=1
if [[ -f "$KO" ]]; then
  ver=$(modinfo "$KO" 2>/dev/null | awk '/vermagic/{print $2}')
  [[ "$ver" == "$(uname -r)" ]] && NEED_BUILD=0
fi
if (( NEED_BUILD )); then
  echo "building vmem_sw for $(uname -r) (no kernel switch)"
  make -C "/lib/modules/$(uname -r)/build" "M=$SRC_KO_DIR" VMEM_SW_ONLY=1 modules
fi

lsmod | awk '{print $1}' | grep -qx vmem_sw && rmmod vmem_sw
insmod "$KO" \
  nvme_dev="$NVME_NS" \
  target_bdf="$BDF" \
  expected_ssd_size_bytes="$EXPECTED_SIZE" \
  ram_size_gib="$RAM_GIB" \
  cache_size_gib="$CACHE_GIB" \
  stripe_size_mib="$STRIPE_MIB"

for i in $(seq 1 50); do
  [[ -e /dev/vmem0 ]] && break
  sleep 0.1
done
[[ -e /dev/vmem0 ]] || { echo "FAIL: /dev/vmem0 missing"; exit 1; }

echo "OK /dev/vmem0 nvme=$(cat /sys/class/vmem/vmem0/nvme_dev) size=$(cat /sys/class/vmem/vmem0/size) ram=$(cat /sys/class/vmem/vmem0/ram_size) backend=$(cat /sys/class/vmem/vmem0/backend)"
