#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

mpicxx -O2 -std=c++17 -Wall -Wextra -Werror \
	-I"$repo_root/host" -I"$repo_root/../Splash/src" \
	"$repo_root/tools/vmem_sw_mpi_litmus.cpp" \
	-o "$tmp_dir/vmem-sw-mpi-litmus"

for token in litmus_framework.h atomic_cas_ipc atomic_load_ipc \
	atomic_store_ipc atomic_fetch_add_ipc memory_fence_release \
	MPI_Reduce MPI_Barrier MPI_Allreduce validate_pinned_identity \
	restore_ssd_page verify_restored_ssd_page \
	validate_isolated_footprint SIGPIPE SSD_TEST_LOGICAL \
	VMEM_IOC_GET_LAYOUT cache_used ram_allocated dirty_bytes \
	seqlock rwlock rcu writer_waiters active_slot slot_generation; do
	grep -q "$token" "$repo_root/tools/vmem_sw_mpi_litmus.cpp"
done
! grep -q 'slot_readers' "$repo_root/tools/vmem_sw_mpi_litmus.cpp"

grep -q \
	'tier,algorithm,profile,processes,trial,readers,writers,iterations_per_rank,duration_s,read_ops,write_ops,reader_retries,violations,read_mops,write_mops,total_mops' \
	"$repo_root/tools/vmem_sw_mpi_litmus.cpp"

set +e
"$tmp_dir/vmem-sw-mpi-litmus" >"$tmp_dir/no-args.out" \
	2>"$tmp_dir/no-args.err"
status=$?
set -e
[[ "$status" == 2 ]]
grep -q -- '--algorithm seqlock|rwlock|rcu' "$tmp_dir/no-args.err"
[[ ! -s "$tmp_dir/no-args.out" ]]

set +e
"$tmp_dir/vmem-sw-mpi-litmus" /definitely/not/a/device \
	--tier ram --algorithm seqlock --writers 1 --iterations 1 \
	--trials 1 --read-only >"$tmp_dir/wrong-gate.out" \
	2>"$tmp_dir/wrong-gate.err"
status=$?
set -e
[[ "$status" == 2 ]]
grep -q 'explicit --run approval is required' "$tmp_dir/wrong-gate.err"
! grep -q '/definitely/not/a/device:' "$tmp_dir/wrong-gate.err"
[[ ! -s "$tmp_dir/wrong-gate.out" ]]

set +e
"$tmp_dir/vmem-sw-mpi-litmus" /definitely/not/a/device \
	--recover "$tmp_dir/missing-backup" >"$tmp_dir/recover.out" \
	2>"$tmp_dir/recover.err"
status=$?
set -e
[[ "$status" == 1 ]]
grep -q 'backup' "$tmp_dir/recover.err"
[[ ! -s "$tmp_dir/recover.out" ]]

printf 'PASS: vmem MPI litmus compile and CLI contract\n'
