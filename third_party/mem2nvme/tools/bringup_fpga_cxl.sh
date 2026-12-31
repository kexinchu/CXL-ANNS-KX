#!/usr/bin/env bash
# Bring up FPGA roles: d8+d9 = CXL-SSD, BAR0 32GiB = CXL-DRAM.
# Default is probe-only. --switch requires live HPS (0..3).
# Do not mmap BAR0.
# Do not open PCI resource0 from userspace.
set -euo pipefail

ROOT="${MEM2NVME_ROOT:-$(cd "$(dirname "$0")/.." && pwd)}"
REPO_ROOT="${CXL_ANNS_ROOT:-$(cd "$ROOT/../.." && pwd)}"
if [[ -f "$REPO_ROOT/tools/cxl_anns_hw.sh" ]]; then
  # shellcheck disable=SC1091
  source "$REPO_ROOT/tools/cxl_anns_hw.sh"
fi
KDIR="${KDIR:-/lib/modules/$(uname -r)/build}"
FPGA_BDF="${FPGA_BDF:-${CXL_ANNS_FPGA_BDF:-0000:15:00.0}}"
FPGA_VENDOR=0x1172
FPGA_DEVICE=0x0000
BAR0_BYTES=$((32 * 1024 * 1024 * 1024))
SSD0_BDF="${SSD0_BDF:-${CXL_ANNS_BDF0:-0000:d8:00.0}}"
SSD1_BDF="${SSD1_BDF:-${CXL_ANNS_BDF1:-0000:d9:00.0}}"
SSD0_SN="${SSD0_SN:-${CXL_ANNS_SSD0_SN:-}}"
SSD1_SN="${SSD1_SN:-${CXL_ANNS_SSD1_SN:-}}"
SSD_BYTES="${SSD_BYTES:-${CXL_ANNS_SSD_BYTES:-1920383410176}}"
ENV="${CXL_ANNS_FPGA_ENV:-$REPO_ROOT/tools/env_fpga_cxl.sh}"
HOST_BYTES=$((2 * 1024 * 1024 * 1024))

die() { echo "FAIL: $*" >&2; exit 1; }

MODE=probe
case "${1:-}" in
--probe-only|"")
  MODE=probe
  ;;
--build)
  MODE=build
  ;;
--switch)
  MODE=switch
  ;;
*)
  die "unknown mode: $1 (use --probe-only, --build, or --switch)"
  ;;
esac

die_busy() {
  if [[ -e /dev/vmem0 ]] && fuser /dev/vmem0 >/dev/null 2>&1; then
    echo "BUSY: /dev/vmem0 is open; wait for pack_nbr_bundle (do not rmmod)" >&2
    fuser -v /dev/vmem0 >&2 || true
    exit 3
  fi
}

resolve_ns() {
  local bdf="$1" expect="$2"
  local d pci bytes
  for d in /sys/block/nvme*n*; do
    [[ -e "$d/size" ]] || continue
    pci=$(basename "$(readlink -f "$d/device/device" 2>/dev/null || true)")
    [[ "$pci" == "$bdf" ]] || continue
    bytes=$(($(cat "$d/size") * 512))
    [[ "$bytes" == "$expect" ]] || continue
    echo "/dev/$(basename "$d")"
    return 0
  done
  return 1
}

sys() { cat "/sys/bus/pci/devices/${FPGA_BDF}/$1"; }

probe_identity() {
  local vendor device driver_path driver
  local bar0 enable

  die_busy

  vendor="missing"
  device="missing"
  bar0=""
  enable=""
  driver="none"
  if [[ ! -e "/sys/bus/pci/devices/${FPGA_BDF}/vendor" ]]; then
    echo "WARN: FPGA ${FPGA_BDF} missing (host-window path does not need BAR)" >&2
  else
    vendor="$(sys vendor)"
    device="$(sys device)"
    if [[ "$vendor" != "$FPGA_VENDOR" || "$device" != "$FPGA_DEVICE" ]]; then
      echo "WARN: ${FPGA_BDF} is ${vendor}:${device} (want ${FPGA_VENDOR}:${FPGA_DEVICE}); BAR unused" >&2
    fi
    bar0="$(awk 'NR==1{print $1,$2}' "/sys/bus/pci/devices/${FPGA_BDF}/resource")"
    enable="$(sys enable)"
    driver_path="$(readlink -f "/sys/bus/pci/devices/${FPGA_BDF}/driver" 2>/dev/null || echo none)"
    driver="$(basename "$driver_path")"
  fi
  echo "FPGA ${FPGA_BDF} vendor=${vendor} device=${device} BAR0_BYTES=${BAR0_BYTES} BAR0 ${bar0} enable=${enable} driver=${driver}"

  NS0="$(resolve_ns "$SSD0_BDF" "$SSD_BYTES")" || die "no ns for d8 ${SSD0_BDF} size ${SSD_BYTES}"
  NS1="$(resolve_ns "$SSD1_BDF" "$SSD_BYTES")" || die "no ns for d9 ${SSD1_BDF} size ${SSD_BYTES}"
  echo "CXL-SSD ${NS0} (d8 SN=${SSD0_SN}) ${NS1} (d9 SN=${SSD1_SN})"
}

maybe_hps_probe() {
  if [[ -e /sys/module/mem2nvme/parameters/allow_hps_mmio ]]; then
    echo -n "hps: "
    bash "$ROOT/tools/hps_probe.sh" "$FPGA_BDF" || true
  else
    echo "hps: loaded mem2nvme has no allow_hps_mmio (old .ko); --build then reload only when vmem_sw is idle"
  fi
}

write_env() {
  mkdir -p "$(dirname "$ENV")"
  {
    echo "export CXAN_CXL_SSD0=$NS0"
    echo "export CXAN_CXL_SSD1=$NS1"
    echo "export CXAN_FPGA_BDF=$FPGA_BDF"
    echo "export CXAN_HOST_BYTES=$HOST_BYTES"
    echo "export CXAN_DRAM_BACKEND=numa"
    echo "export CXAN_DRAM_BYTES=$HOST_BYTES"
    echo "export CXAN_VMEM_DEV=/dev/vmem0"
    echo "export CXAN_REQUIRE_CXL_DRAM=0"
  } > "$ENV"
  echo "wrote $ENV"
}

do_build() {
  make -C "$KDIR" M="$ROOT/host" VMEM_ONLY=1 modules
  test "$(modinfo -F vermagic "$ROOT/host/mem2nvme.ko" | awk '{print $1}')" = "$(uname -r)" \
    || die "mem2nvme.ko vermagic != $(uname -r)"
  test "$(modinfo -F vermagic "$ROOT/host/vmem.ko" | awk '{print $1}')" = "$(uname -r)" \
    || die "vmem.ko vermagic != $(uname -r)"
  echo "built mem2nvme.ko vmem.ko for $(uname -r)"
}

# Code path only: do not invoke --switch on a live HPS=0xff box.
do_switch() {
  local status_path st

  status_path="/sys/bus/pci/devices/${FPGA_BDF}/hps_status"
  [[ -e "$status_path" ]] || die "no hps_status; load gated mem2nvme first"
  st="$(cat "$status_path")"
  echo "hps_status=$st"
  case "$st" in
  raw=0x0|raw=0x1|raw=0x2|raw=0x3)
    ;;
  *)
    die "HPS not live ($st); refusing vmem.ko"
    ;;
  esac

  if lsmod | grep -q '^vmem_sw'; then
    echo "rmmod vmem_sw (vmem0 idle already checked)"
    rmmod vmem_sw
  fi
  if lsmod | grep -q '^vmem '; then
    rmmod vmem
  fi
  insmod "$ROOT/host/vmem.ko" mode=dax
  [[ -e /dev/vmem0 ]] || die "vmem.ko did not create /dev/vmem0"
  echo "SWITCHED: /dev/vmem0 is vmem.ko BAR CXL-DRAM"
}

NS0=""
NS1=""
probe_identity

if [[ "$MODE" == build || "$MODE" == switch ]]; then
  do_build
fi

if [[ "$MODE" == probe || "$MODE" == switch ]]; then
  maybe_hps_probe
fi

write_env

if [[ "$MODE" != switch ]]; then
  echo "probe-only done. Scoring window is HOST (--dram-backend numa). --switch (BAR) is parked."
  exit 0
fi

do_switch
