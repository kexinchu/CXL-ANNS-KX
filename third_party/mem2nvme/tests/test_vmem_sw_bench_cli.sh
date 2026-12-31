#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

cc -O2 -std=c11 -Wall -Wextra -Werror -I"$repo_root/host" \
	"$repo_root/tools/vmem_sw_bench.c" -o "$tmp_dir/vmem-sw-bench"

for token in validate_pinned_identity VMEM_IOC_GET_LAYOUT \
	VMEM_IOC_SET_PREFETCH VMEM_IOC_GET_PREFETCH \
	vmem_sw_map_offset block_cleanup_signals restore_ssd_page \
	CLOCK_MONOTONIC_RAW SSD_TEST_LOGICAL expected_bdf \
	expected_namespace expected_serial SIGPIPE stdout_failed \
	fflush ferror; do
	grep -q "$token" "$repo_root/tools/vmem_sw_bench.c"
done

for size in 4096 16384 65536 262144 1048576 2097152; do
	grep -q "$size" "$repo_root/tools/vmem_sw_bench.c"
done

for metric in ram_hot_read ram_cold_fault_read \
	ssd_cache_hot_read ssd_cold_fault_read \
	ssd_cached_write ssd_fsync; do
	grep -q "$metric" "$repo_root/tools/vmem_sw_bench.c"
done

grep -q \
	'metric,tier,size_bytes,sample,latency_us,bandwidth_mib_s' \
	"$repo_root/tools/vmem_sw_bench.c"

open_line="$(
	grep -n 'ctx\.fd = open' "$repo_root/tools/vmem_sw_bench.c" |
		head -n 1 | cut -d: -f1
)"
identity_line="$(
	grep -n 'validate_pinned_identity(&ctx)' \
		"$repo_root/tools/vmem_sw_bench.c" |
		head -n 1 | cut -d: -f1
)"
[[ -n "$open_line" && -n "$identity_line" ]]
(( open_line < identity_line ))

set +e
"$tmp_dir/vmem-sw-bench" >"$tmp_dir/no-args.out" \
	2>"$tmp_dir/no-args.err"
status=$?
set -e
[[ "$status" == 2 ]]
grep -q 'DEVICE --run' "$tmp_dir/no-args.err"
[[ ! -s "$tmp_dir/no-args.out" ]]

set +e
"$tmp_dir/vmem-sw-bench" /definitely/not/a/device --read-only \
	>"$tmp_dir/wrong-gate.out" 2>"$tmp_dir/wrong-gate.err"
status=$?
set -e
[[ "$status" == 2 ]]
grep -q 'explicit --run approval is required' "$tmp_dir/wrong-gate.err"
! grep -q '/definitely/not/a/device:' "$tmp_dir/wrong-gate.err"
[[ ! -s "$tmp_dir/wrong-gate.out" ]]
