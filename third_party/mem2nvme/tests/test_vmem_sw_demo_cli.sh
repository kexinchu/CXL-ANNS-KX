#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

cc -std=c11 -Wall -Wextra -Werror -pthread -I"$repo_root/host" \
	"$repo_root/tools/vmem_sw_demo.c" -o "$tmp_dir/vmem-sw-demo"

for token in VMEM_IOC_GET_INFO VMEM_IOC_GET_LAYOUT VMEM_MODE_SOFTWARE \
	VMEM_INFO_F_SOFTWARE expected_bdf expected_namespace expected_serial \
	ram_allocated read_ios dirty_bytes io_errors; do
	grep -q "$token" "$repo_root/tools/vmem_sw_demo.c"
done
for token in VMEM_IOC_HPS_SUBMIT VMEM_IOC_SET_PREFETCH \
	VMEM_IOC_GET_PREFETCH VMEM_IOC_PREFETCH_HINT \
	VMEM_IOC_PREFETCH_LOGICAL VMEM_IOC_FLUSH EOPNOTSUPP; do
	grep -q "$token" "$repo_root/tools/vmem_sw_demo.c"
done
for token in mmap pthread_create atomic_load \
	vmem_sw_map_offset ram_allocated read_ios alias-coherence \
	concurrent-ram-fault concurrent-ssd-fault; do
	grep -q "$token" "$repo_root/tools/vmem_sw_demo.c"
done
for token in mprotect ssd_backup backup_valid restore_ssd_page sigaction \
	SIGINT SIGTERM dirty_bytes fsync VMEM_IOC_FLUSH \
	dirty-writeback-and-restore; do
	grep -q "$token" "$repo_root/tools/vmem_sw_demo.c"
done
for token in validate_pinned_identity block_cleanup_signals \
	fsync_retry ioctl_retry pthread_error join_error joined \
	fault_run counters_saved; do
	grep -q "$token" "$repo_root/tools/vmem_sw_demo.c"
done

open_line="$(
	grep -n 'ctx\.fd = open' "$repo_root/tools/vmem_sw_demo.c" |
		head -n 1 | cut -d: -f1
)"
identity_line="$(
	grep -n 'validate_pinned_identity(&ctx)' \
		"$repo_root/tools/vmem_sw_demo.c" | head -n 1 | cut -d: -f1
)"
[[ -n "$open_line" && -n "$identity_line" ]]
(( open_line < identity_line ))

set +e
"$tmp_dir/vmem-sw-demo" >"$tmp_dir/no-args" 2>&1
status=$?
set -e
[[ "$status" == 2 ]]
grep -q 'DEVICE --run-all' "$tmp_dir/no-args"
grep -q 'identity-and-abi' "$tmp_dir/no-args"
grep -q 'prefetch-and-ranges' "$tmp_dir/no-args"
grep -q 'mmap-and-concurrency' "$tmp_dir/no-args"
grep -q 'dirty-writeback-and-restore' "$tmp_dir/no-args"

set +e
"$tmp_dir/vmem-sw-demo" /definitely/not/a/device --read-only \
	>"$tmp_dir/wrong-gate" 2>&1
status=$?
set -e
[[ "$status" == 2 ]]
grep -q 'explicit --run-all approval is required' "$tmp_dir/wrong-gate"
! grep -q '/definitely/not/a/device:' "$tmp_dir/wrong-gate"
