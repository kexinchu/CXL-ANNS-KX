#!/usr/bin/env bash
set -euo pipefail

: "${VMEM_SW_LIVE_APPROVED:?set VMEM_SW_LIVE_APPROVED=YES_D8_WIPED}"
[[ "$VMEM_SW_LIVE_APPROVED" == YES_D8_WIPED ]]

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
module="$repo_root/host/vmem_sw.ko"
smoke="$repo_root/tools/vmem-sw-smoke"
prefetch="$repo_root/tools/vmem-prefetch"
bdf=0000:d8:00.0
wrong_bdf=0000:d7:00.0
nvme_ctrl=nvme3
namespace=/dev/nvme3n1
expected_serial=7EU0A01P0XK1
expected_size=1920383410176
expected_ram=34359738368
expected_logical=1954743148544
stripe_size=2097152
page_size=4096
reduced_cache=1073741824
production_cache=4294967296
full_span=1954742796288
ssd_tail=352256

fail()
{
	echo "FAIL: $*" >&2
	exit 1
}

trim_sysfs()
{
	sed 's/[[:space:]]*$//' "$1"
}

read_attr()
{
	cat "/sys/class/vmem/vmem0/$1"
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

load_vmem()
{
	local cache_gib="$1"

	sudo insmod "$module" \
		nvme_dev="$namespace" \
		target_bdf="$bdf" \
		expected_ssd_size_bytes="$expected_size" \
		ram_size_gib=32 cache_size_gib="$cache_gib" stripe_size_mib=2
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

[[ "$(uname -r)" == 6.18.0-rc5 ]] || fail "unexpected kernel"
[[ -e "/sys/bus/pci/devices/$bdf" ]] || fail "d8 PCI function missing"
[[ -e "/sys/bus/pci/devices/$wrong_bdf" ]] ||
	fail "wrong-BDF negative target missing"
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
[[ ! -e /dev/vmem0 ]] || fail "/dev/vmem0 already exists"
! lsmod | awk '{print $1}' | grep -Eq '^(vmem|vmem_sw)$'

cc -std=c11 -Wall -Wextra -Werror -I"$repo_root/host" \
	"$repo_root/tools/vmem_sw_smoke.c" -pthread -o "$smoke"
cc -std=c11 -Wall -Wextra -Werror -I"$repo_root/host" \
	"$repo_root/tools/vmem_prefetch.c" -o "$prefetch"

dmesg_start="$(sudo dmesg | wc -l)"

if sudo insmod "$module" nvme_dev="$namespace" \
	target_bdf="$wrong_bdf" \
	expected_ssd_size_bytes="$expected_size"; then
	sudo rmmod vmem_sw || true
	fail "wrong-BDF module load succeeded"
fi
[[ ! -e /dev/vmem0 ]] || fail "wrong-BDF load created /dev/vmem0"

if sudo insmod "$module" nvme_dev="$namespace" \
	target_bdf="$bdf" \
	expected_ssd_size_bytes=$((expected_size - page_size)); then
	sudo rmmod vmem_sw || true
	fail "wrong-capacity module load succeeded"
fi
[[ ! -e /dev/vmem0 ]] || fail "wrong-capacity load created /dev/vmem0"

if sudo insmod "$module" nvme_dev="$namespace" \
	target_bdf="$bdf" expected_ssd_size_bytes="$expected_size" \
	ram_size_gib=1 stripe_size_mib=3; then
	sudo rmmod vmem_sw || true
	fail "invalid stripe geometry module load succeeded"
fi
[[ ! -e /dev/vmem0 ]] || fail "invalid geometry created /dev/vmem0"

if sudo insmod "$module" nvme_dev="$namespace" \
	target_bdf="$bdf" expected_ssd_size_bytes="$expected_size" \
	ram_size_gib=18446744073709551615; then
	sudo rmmod vmem_sw || true
	fail "overflow geometry module load succeeded"
fi
[[ ! -e /dev/vmem0 ]] || fail "overflow geometry created /dev/vmem0"

negative_log="$(sudo dmesg | tail -n "+$((dmesg_start + 1))")"
grep -q 'backing PCI BDF mismatch' <<<"$negative_log"
grep -q 'backing capacity mismatch' <<<"$negative_log"

load_vmem 1
[[ "$(read_attr size)" == "$expected_logical" ]]
[[ "$(read_attr ram_size)" == "$expected_ram" ]]
[[ "$(read_attr ssd_size)" == "$expected_size" ]]
[[ "$(read_attr stripe_size)" == "$stripe_size" ]]
[[ "$(read_attr cache_limit)" == "$reduced_cache" ]]
[[ "$(read_attr backend)" == software ]]
[[ "$(read_attr target_bdf)" == "$bdf" ]]
[[ "$(read_attr nvme_dev)" == "$namespace" ]]
if printf 'sequential 4 junk\n' |
	sudo tee /sys/class/vmem/vmem0/prefetch_policy >/dev/null; then
	fail "prefetch_policy accepted trailing tokens"
fi
if printf '0 1000 junk\n' |
	sudo tee /sys/class/vmem/vmem0/prefetch_hint >/dev/null; then
	fail "prefetch_hint accepted trailing tokens"
fi

ssd_logical=0
grep -q '^tier=ssd ' < <("$smoke" /dev/vmem0 classify "$ssd_logical")
first_ram=
for ((i = 0; i < 128; i++)); do
	offset=$((i * stripe_size))
	if "$smoke" /dev/vmem0 classify "$offset" | grep -q '^tier=ram '; then
		first_ram="$offset"
		break
	fi
done
[[ -n "$first_ram" ]] || fail "could not find first RAM stripe"

"$smoke" /dev/vmem0 classify $((first_ram - page_size)) |
	grep -q '^tier=ssd '
"$smoke" /dev/vmem0 classify "$first_ram" | grep -q '^tier=ram '
"$smoke" /dev/vmem0 classify $((first_ram + stripe_size)) |
	grep -q '^tier=ssd '
"$smoke" /dev/vmem0 classify $((full_span - page_size)) >/dev/null
"$smoke" /dev/vmem0 classify "$full_span" |
	grep -q 'tier=ssd tier_offset=1920383057920'
"$smoke" /dev/vmem0 classify $((expected_logical - page_size)) |
	grep -q 'tier=ssd tier_offset=1920383406080'
[[ "$ssd_tail" == 352256 ]]

race_ram=$((first_ram + page_size))
ram_allocated_before="$(read_attr ram_allocated)"
"$smoke" /dev/vmem0 concurrent-read "$race_ram"
ram_allocated_after="$(read_attr ram_allocated)"
((ram_allocated_after - ram_allocated_before == page_size)) ||
	fail "concurrent RAM faults did not publish exactly one page"

race_ssd=$((ssd_logical + page_size))
read_ios_race_before="$(read_attr read_ios)"
"$smoke" /dev/vmem0 concurrent-read "$race_ssd"
read_ios_race_after="$(read_attr read_ios)"
((read_ios_race_after - read_ios_race_before == 1)) ||
	fail "concurrent SSD faults did not issue exactly one read"

"$smoke" /dev/vmem0 alias "$ssd_logical"
"$smoke" /dev/vmem0 alias "$first_ram"
"$smoke" /dev/vmem0 write-page "$ssd_logical" 0xa5
"$smoke" /dev/vmem0 write-page "$first_ram" 0x5a
"$prefetch" /dev/vmem0 flush
[[ "$(read_attr dirty_bytes)" == 0 ]]
"$smoke" /dev/vmem0 read-page "$ssd_logical" 0xa5
"$smoke" /dev/vmem0 read-page "$first_ram" 0x5a

"$smoke" /dev/vmem0 mprotect-dirty "$ssd_logical" 0x6d
[[ "$(read_attr dirty_bytes)" -ge "$page_size" ]] ||
	fail "mprotect-upgraded SSD mapping was not marked dirty"
"$prefetch" /dev/vmem0 flush
[[ "$(read_attr dirty_bytes)" == 0 ]]
"$smoke" /dev/vmem0 read-page "$ssd_logical" 0x6d

evictions_before="$(read_attr evictions)"
"$prefetch" /dev/vmem0 hint 0 "$reduced_cache"
"$prefetch" /dev/vmem0 hint "$reduced_cache" "$page_size"
evictions_after_clean="$(read_attr evictions)"
((evictions_after_clean > evictions_before)) ||
	fail "clean eviction counter did not increase"

write_ios_before="$(read_attr write_ios)"
"$smoke" /dev/vmem0 dirty-page "$ssd_logical" 0x3c
[[ "$(read_attr dirty_bytes)" -ge "$page_size" ]]
"$prefetch" /dev/vmem0 hint 2147483648 "$reduced_cache"
write_ios_after="$(read_attr write_ios)"
((write_ios_after > write_ios_before)) ||
	fail "dirty eviction did not issue a write"
[[ "$(read_attr io_errors)" == 0 ]]
"$smoke" /dev/vmem0 read-page "$ssd_logical" 0x3c

unload_vmem
load_vmem 1
"$smoke" /dev/vmem0 read-page "$ssd_logical" 0x3c
"$smoke" /dev/vmem0 read-page "$first_ram" 0x00
unload_vmem

load_vmem 4
[[ "$(read_attr size)" == "$expected_logical" ]]
[[ "$(read_attr cache_limit)" == "$production_cache" ]]
[[ "$(read_attr io_errors)" == 0 ]]

new_log="$(sudo dmesg | tail -n "+$((dmesg_start + 1))")"
if grep -Ei 'BUG:|WARNING:|I/O error|timeout|hung task|SIGBUS' <<<"$new_log"; then
	fail "kernel error detected during live proof"
fi

echo "LIVE PASS"
echo "first_ram_logical=$first_ram"
echo "ssd_logical=$ssd_logical"
echo "evictions_before=$evictions_before"
echo "evictions_after_clean=$evictions_after_clean"
echo "write_ios_before=$write_ios_before"
echo "write_ios_after=$write_ios_after"
echo "production_size=$(read_attr size)"
echo "production_cache_limit=$(read_attr cache_limit)"
echo "production_io_errors=$(read_attr io_errors)"
