#!/usr/bin/env bash
# Kernel-only HPS probe. Never mmap PCI resource0 — that hangs this FPGA.
set -euo pipefail

bdf="${1:-${CXL_ANNS_FPGA_BDF:-0000:15:00.0}}"
status_path="/sys/bus/pci/devices/${bdf}/hps_status"
param_path="/sys/module/mem2nvme/parameters/allow_hps_mmio"

if [[ ! -e "$param_path" ]]; then
	echo "mem2nvme not loaded (or old build without allow_hps_mmio)" >&2
	exit 1
fi

allowed="$(cat "$param_path")"
echo "allow_hps_mmio=${allowed}"

if [[ ! -e "$status_path" ]]; then
	echo "hps_status sysfs missing — loaded mem2nvme predates the gate." >&2
	echo "Do not reload mem2nvme this boot if BAR already hung." >&2
	exit 1
fi

echo -n "hps_status="
cat "$status_path"

if [[ "$allowed" != "Y" && "$allowed" != "1" ]]; then
	echo "HPS still gated. Reflash/fix FPGA first, then a *later* boot:"
	echo "  insmod mem2nvme.ko target_bdf=${bdf} allow_hps_mmio=1"
	echo "Do not echo 1 into allow_hps_mmio on a hung BAR."
	exit 0
fi

echo "allow_hps_mmio is on; a status readl already happened above."
echo "If status is 0..3, a later NOP is: echo 1 > /sys/bus/pci/devices/${bdf}/hps_nop"
echo "Do not run HPS_PAGE_FETCH or insmod vmem.ko for bandwidth numbers."
