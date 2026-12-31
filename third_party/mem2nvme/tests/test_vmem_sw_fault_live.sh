#!/usr/bin/env bash
set -euo pipefail

: "${VMEM_SW_LIVE_APPROVED:?set VMEM_SW_LIVE_APPROVED=YES_D8_WIPED}"
[[ "$VMEM_SW_LIVE_APPROVED" == YES_D8_WIPED ]]

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
module="$repo_root/host/vmem_sw.ko"
smoke="$repo_root/tools/vmem-sw-smoke"
prefetch="$repo_root/tools/vmem-prefetch"
bdf=0000:d8:00.0
nvme_ctrl=nvme3
namespace=/dev/nvme3n1
expected_serial=7EU0A01P0XK1
expected_size=1920383410176
page_size=4096

fail()
{
	echo "FAIL: $*" >&2
	exit 1
}

read_attr()
{
	cat "/sys/class/vmem/vmem0/$1"
}

trim_sysfs()
{
	sed 's/[[:space:]]*$//' "$1"
}

wait_for_vmem()
{
	local i

	for ((i = 0; i < 50; i++)); do
		[[ -e /dev/vmem0 && -d /sys/class/vmem/vmem0 ]] && return 0
		sleep 0.1
	done
	return 1
}

load_test_vmem()
{
	sudo insmod "$module" \
		nvme_dev="$namespace" \
		target_bdf="$bdf" \
		expected_ssd_size_bytes="$expected_size" \
		ram_size_gib=32 cache_size_gib=1 stripe_size_mib=2 \
		test_cache_pages=2 "$@"
	wait_for_vmem || fail "/dev/vmem0 did not appear"
}

unload_vmem()
{
	sudo rmmod vmem_sw
	[[ ! -e /dev/vmem0 ]] || fail "/dev/vmem0 remained after rmmod"
}

cleanup_on_error()
{
	local status=$?

	if ((status != 0)) && lsmod | awk '{print $1}' | grep -qx vmem_sw; then
		sudo rmmod vmem_sw || true
	fi
	exit "$status"
}
trap cleanup_on_error EXIT

[[ ! -e /dev/vmem0 ]] || fail "/dev/vmem0 already exists"
[[ "$(basename "$(readlink -f "/sys/bus/pci/devices/$bdf/driver")")" == nvmex ]] ||
	fail "d8 is not bound to nvmex"
[[ "$(trim_sysfs "/sys/class/nvme/$nvme_ctrl/serial")" == "$expected_serial" ]] ||
	fail "nvme3 serial mismatch"
[[ "$(trim_sysfs "/sys/class/nvme/$nvme_ctrl/state")" == live ]] ||
	fail "nvme3 is not live"
[[ "$(sudo blockdev --getsize64 "$namespace")" == "$expected_size" ]] ||
	fail "namespace capacity mismatch"
[[ "$(readlink -f "/sys/class/block/${nvme_ctrl}n1/device")" == *"/$bdf/"* ]] ||
	fail "namespace ancestry does not contain d8"
[[ -z "$(ls -A "/sys/class/block/${nvme_ctrl}n1/holders")" ]] ||
	fail "namespace has holders"
[[ -z "$(findmnt -rn -S "$namespace" || true)" ]] ||
	fail "namespace is mounted"
[[ -z "$(sudo wipefs -n "$namespace")" ]] ||
	fail "namespace has signatures"
modinfo -p "$module" | grep -q '^test_fail_read:'
modinfo -p "$module" | grep -q '^test_fail_write:'
modinfo -p "$module" | grep -q '^test_fail_flush:'
modinfo -p "$module" | grep -q '^test_cache_pages:'

cc -std=c11 -Wall -Wextra -Werror -I"$repo_root/host" \
	"$repo_root/tools/vmem_sw_smoke.c" -pthread -o "$smoke"
cc -std=c11 -Wall -Wextra -Werror -I"$repo_root/host" \
	"$repo_root/tools/vmem_prefetch.c" -o "$prefetch"

load_test_vmem test_fail_read=1
if "$smoke" /dev/vmem0 read-page "$page_size" 0; then
	fail "injected SSD read failure did not reach userspace"
fi
[[ "$(read_attr io_errors)" == 1 ]] ||
	fail "injected read failure did not increment io_errors"
unload_vmem

dmesg_start="$(sudo dmesg | wc -l)"
load_test_vmem test_fail_write=1
"$smoke" /dev/vmem0 dirty-page 0 0x4e
[[ "$(read_attr dirty_bytes)" == "$page_size" ]]
"$prefetch" /dev/vmem0 hint "$page_size" "$page_size"
if "$prefetch" /dev/vmem0 hint $((2 * page_size)) "$page_size"; then
	fail "dirty eviction ignored injected write failure"
fi
[[ "$(read_attr dirty_bytes)" == "$page_size" ]] ||
	fail "failed writeback did not retain dirty state"
[[ "$(read_attr cache_used)" == $((2 * page_size)) ]] ||
	fail "failed eviction did not retain old cache entries"
[[ "$(read_attr io_errors)" == 1 ]]
write_failure_log="$(sudo dmesg | tail -n "+$((dmesg_start + 1))")"
grep -q 'SSD writeback failed at offset 0: -5' <<<"$write_failure_log"
"$prefetch" /dev/vmem0 flush
[[ "$(read_attr dirty_bytes)" == 0 ]]
unload_vmem

load_test_vmem test_fail_flush=1
"$smoke" /dev/vmem0 dirty-page 0 0x3c
if "$prefetch" /dev/vmem0 flush; then
	fail "injected device-flush failure did not reach userspace"
fi
[[ "$(read_attr dirty_bytes)" == 0 ]] ||
	fail "page writeback did not complete before injected device-flush failure"
[[ "$(read_attr io_errors)" == 1 ]]
unload_vmem

echo "FAULT LIVE PASS"
