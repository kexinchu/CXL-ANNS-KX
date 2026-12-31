#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT
export MPLCONFIGDIR="$tmp_dir/matplotlib"

csv="$tmp_dir/fixture.csv"
grep -q 'iteration_label' "$repo_root/tools/plot_vmem_sw_mpi_scaling.py"
! grep -q '"20,000 operations per rank' \
	"$repo_root/tools/plot_vmem_sw_mpi_scaling.py"
printf '%s\n' \
	'tier,algorithm,profile,processes,trial,readers,writers,iterations_per_rank,duration_s,read_ops,write_ops,reader_retries,violations,read_mops,write_mops,total_mops' \
	>"$csv"
iterations=20000
for tier in ram ssd; do
	for algorithm in seqlock rwlock rcu; do
		for profile in read-heavy balanced write-heavy; do
			for processes in 2 4 8 16 32; do
				case "$profile" in
					read-heavy) writers=1 ;;
					balanced) writers=$((processes / 2)) ;;
					write-heavy) writers=$((processes - 1)) ;;
				esac
				readers=$((processes - writers))
				for trial in 1 2 3 4 5; do
					duration="$(awk -v n="$processes" -v t="$trial" \
						'BEGIN { printf "%.9f", 0.01 + n / 1000 + t / 10000 }')"
					read_ops=$((readers * iterations))
					write_ops=$((writers * iterations))
					read_mops="$(awk -v o="$read_ops" -v d="$duration" \
						'BEGIN { printf "%.9f", o / d / 1000000 }')"
					write_mops="$(awk -v o="$write_ops" -v d="$duration" \
						'BEGIN { printf "%.9f", o / d / 1000000 }')"
					total_mops="$(awk -v r="$read_mops" -v w="$write_mops" \
						'BEGIN { printf "%.9f", r + w }')"
					printf '%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,0,%s,%s,%s\n' \
						"$tier" "$algorithm" "$profile" "$processes" \
						"$trial" "$readers" "$writers" "$iterations" \
						"$duration" "$read_ops" "$write_ops" "$trial" \
						"$read_mops" "$write_mops" "$total_mops" >>"$csv"
				done
			done
		done
	done
done
[[ "$(wc -l <"$csv")" == 451 ]]

python3 "$repo_root/tools/plot_vmem_sw_mpi_scaling.py" "$csv" \
	--rank-png "$tmp_dir/rank.png" --rank-pdf "$tmp_dir/rank.pdf" \
	--summary-png "$tmp_dir/summary.png" \
	--summary-pdf "$tmp_dir/summary.pdf" \
	--balanced-png "$tmp_dir/balanced.png" \
	--balanced-pdf "$tmp_dir/balanced.pdf"
for output in \
	rank.png rank.pdf summary.png summary.pdf balanced.png balanced.pdf
do
	[[ -s "$tmp_dir/$output" ]]
done

expect_rejected()
{
	name="$1"
	input="$2"
	set +e
	python3 "$repo_root/tools/plot_vmem_sw_mpi_scaling.py" "$input" \
		--rank-png "$tmp_dir/$name-rank.png" \
		--rank-pdf "$tmp_dir/$name-rank.pdf" \
		--summary-png "$tmp_dir/$name-summary.png" \
		--summary-pdf "$tmp_dir/$name-summary.pdf" \
		--balanced-png "$tmp_dir/$name-balanced.png" \
		--balanced-pdf "$tmp_dir/$name-balanced.pdf" \
		>"$tmp_dir/$name.out" 2>"$tmp_dir/$name.err"
	status=$?
	set -e
	[[ "$status" == 2 ]]
	grep -q '^ERROR:' "$tmp_dir/$name.err"
	[[ ! -e "$tmp_dir/$name-rank.png" ]]
	[[ ! -e "$tmp_dir/$name-rank.pdf" ]]
	[[ ! -e "$tmp_dir/$name-summary.png" ]]
	[[ ! -e "$tmp_dir/$name-summary.pdf" ]]
	[[ ! -e "$tmp_dir/$name-balanced.png" ]]
	[[ ! -e "$tmp_dir/$name-balanced.pdf" ]]
}

awk 'NR != 2' "$csv" >"$tmp_dir/missing.csv"
expect_rejected missing "$tmp_dir/missing.csv"

cp "$csv" "$tmp_dir/duplicate.csv"
sed -n '2p' "$csv" >>"$tmp_dir/duplicate.csv"
expect_rejected duplicate "$tmp_dir/duplicate.csv"

awk -F, 'BEGIN { OFS="," } NR == 2 { $13 = 1 } { print }' \
	"$csv" >"$tmp_dir/violation.csv"
expect_rejected violation "$tmp_dir/violation.csv"

awk -F, 'BEGIN { OFS="," } NR == 2 { $6 = 99 } { print }' \
	"$csv" >"$tmp_dir/roles.csv"
expect_rejected roles "$tmp_dir/roles.csv"

awk -F, 'BEGIN { OFS="," } NR == 2 { $2 = "unknown" } { print }' \
	"$csv" >"$tmp_dir/category.csv"
expect_rejected category "$tmp_dir/category.csv"

printf 'PASS: vmem MPI plot validation and figure contract\n'
