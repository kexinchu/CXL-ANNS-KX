#!/usr/bin/env bash
set -euo pipefail

: "${VMEM_SW_USERSPACE_APPROVED:?set VMEM_SW_USERSPACE_APPROVED=YES_D8_VMEM}"
[[ "$VMEM_SW_USERSPACE_APPROVED" == YES_D8_VMEM ]]

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
device=/dev/vmem0
sysfs=/sys/class/vmem/vmem0
expected_bdf=0000:d8:00.0
expected_namespace=/dev/nvme3n1
expected_serial=7EU0A01P0XK1
expected_ssd_size=1920383410176
expected_logical_size=1954743148544
expected_cache_limit=4294967296
stripe_size=2097152
page_size=4096
ssd_logical=1048576
tmp_dir="$(mktemp -d)"
smoke="$tmp_dir/vmem-sw-smoke"
prefetch="$tmp_dir/vmem-prefetch"

fail()
{
	echo "FAIL: $*" >&2
	exit 1
}

read_attr()
{
	cat "$sysfs/$1"
}

cleanup()
{
	if [[ -x "$prefetch" && -c "$device" ]]; then
		"$prefetch" "$device" set off 0 >/dev/null 2>&1 || true
	fi
	rm -rf "$tmp_dir"
}
trap cleanup EXIT

[[ -c "$device" ]] || fail "$device is not a character device"
[[ -d "$sysfs" ]] || fail "$sysfs is missing"
[[ "$(read_attr target_bdf)" == "$expected_bdf" ]] ||
	fail "vmem target BDF mismatch"
[[ "$(read_attr nvme_dev)" == "$expected_namespace" ]] ||
	fail "vmem backing namespace mismatch"
[[ "$(read_attr ssd_size)" == "$expected_ssd_size" ]] ||
	fail "vmem SSD size mismatch"
[[ "$(read_attr size)" == "$expected_logical_size" ]] ||
	fail "vmem logical size mismatch"
[[ "$(read_attr cache_limit)" == "$expected_cache_limit" ]] ||
	fail "vmem is not using the production 4 GiB cache"
[[ "$(sed 's/[[:space:]]*$//' /sys/class/nvme/nvme3/serial)" == \
	"$expected_serial" ]] || fail "d8 namespace serial mismatch"
[[ "$(readlink -f /sys/class/block/nvme3n1/device)" == *"/$expected_bdf/"* ]] ||
	fail "nvme3 namespace ancestry does not contain d8"

cc -std=c11 -Wall -Wextra -Werror -I"$repo_root/host" \
	"$repo_root/tools/vmem_sw_smoke.c" -pthread -o "$smoke"
cc -std=c11 -Wall -Wextra -Werror -I"$repo_root/host" \
	"$repo_root/tools/vmem_prefetch.c" -o "$prefetch"

layout="$("$prefetch" "$device" layout)"
grep -q "^logical_size=$expected_logical_size$" <<<"$layout"
grep -q "^ssd_size=$expected_ssd_size$" <<<"$layout"
grep -q '^ram_size=34359738368$' <<<"$layout"
grep -q "^stripe_size=$stripe_size$" <<<"$layout"
grep -q "^cache_limit=$expected_cache_limit$" <<<"$layout"

"$prefetch" "$device" set sequential 2 | grep -q '^1 2$'
"$prefetch" "$device" get | grep -q '^1 2$'
"$prefetch" "$device" set off 0 | grep -q '^0 0$'

first_ram=
for ((i = 0; i < 128; i++)); do
	offset=$((i * stripe_size))
	if "$smoke" "$device" classify "$offset" | grep -q '^tier=ram '; then
		first_ram="$offset"
		break
	fi
done
[[ -n "$first_ram" ]] || fail "could not find a RAM stripe"
"$smoke" "$device" classify "$ssd_logical" | grep -q '^tier=ssd '

race_ram=$((first_ram + 2 * page_size))
ram_before="$(read_attr ram_allocated)"
"$smoke" "$device" concurrent-read "$race_ram"
ram_after="$(read_attr ram_allocated)"
((ram_after - ram_before == page_size)) ||
	fail "two RAM faults did not publish exactly one page"

race_ssd=$((ssd_logical + page_size))
reads_before="$(read_attr read_ios)"
"$smoke" "$device" concurrent-read "$race_ssd"
reads_after="$(read_attr read_ios)"
((reads_after - reads_before == 1)) ||
	fail "two SSD faults did not issue exactly one block read"

"$smoke" "$device" alias "$ssd_logical"
"$smoke" "$device" alias "$first_ram"

"$smoke" "$device" mprotect-dirty "$ssd_logical" 0x7a
[[ "$(read_attr dirty_bytes)" -ge "$page_size" ]] ||
	fail "mprotect-upgraded SSD mapping was not marked dirty"
"$prefetch" "$device" flush
[[ "$(read_attr dirty_bytes)" == 0 ]]
"$smoke" "$device" read-page "$ssd_logical" 0x7a

"$smoke" "$device" write-page "$first_ram" 0x5b
"$smoke" "$device" read-page "$first_ram" 0x5b

"$prefetch" "$device" logical-hint "$ssd_logical" "$page_size"
"$smoke" "$device" mmap-reject "$expected_logical_size"
[[ "$(read_attr io_errors)" == 0 ]] ||
	fail "userspace test observed driver I/O errors"

echo "USERSPACE PASS"
echo "ssd_logical=$ssd_logical pattern=0x7a"
echo "first_ram_logical=$first_ram pattern=0x5b"
echo "ram_first_fault_delta=$((ram_after - ram_before))"
echo "ssd_first_fault_read_delta=$((reads_after - reads_before))"
echo "cache_used=$(read_attr cache_used)"
echo "dirty_bytes=$(read_attr dirty_bytes)"
echo "io_errors=$(read_attr io_errors)"
