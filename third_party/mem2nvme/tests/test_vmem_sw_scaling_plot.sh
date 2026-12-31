#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

csv="$tmp_dir/input.csv"
printf '%s\n' \
	'metric,tier,size_bytes,sample,latency_us,bandwidth_mib_s' >"$csv"

metrics=(
	ram_hot_read
	ram_cold_fault_read
	ssd_cache_hot_read
	ssd_cold_fault_read
)
sizes=(4096 16384 65536 262144 1048576 2097152)

metric_index=0
for metric in "${metrics[@]}"; do
	tier=ram
	if [[ "$metric" == ssd_* ]]; then
		tier=ssd
	fi
	for size in "${sizes[@]}"; do
		for sample in $(seq 1 11); do
			latency=$(( (metric_index + 1) * sample + size / 4096 ))
			printf '%s,%s,%s,%s,%s.25,%s.5\n' \
				"$metric" "$tier" "$size" "$sample" \
				"$latency" "$((size / latency))" >>"$csv"
		done
	done
	metric_index=$((metric_index + 1))
done

# Non-scaling metrics must be validated even though they are not plotted.
for sample in $(seq 1 11); do
	printf 'ssd_cached_write,ssd,4096,%s,1.0,4096.0\n' \
		"$sample" >>"$csv"
	printf 'ssd_fsync,ssd,4096,%s,100.0,40.96\n' \
		"$sample" >>"$csv"
done

MPLCONFIGDIR="$tmp_dir/matplotlib" \
python3 "$repo_root/tools/plot_vmem_sw_scaling.py" \
	--input "$csv" \
	--png "$tmp_dir/scaling.png" \
	--pdf "$tmp_dir/scaling.pdf"

[[ -s "$tmp_dir/scaling.png" ]]
[[ -s "$tmp_dir/scaling.pdf" ]]
python3 - "$tmp_dir/scaling.png" <<'PY'
import struct
import sys

with open(sys.argv[1], "rb") as image:
    signature = image.read(24)
assert signature[:8] == b"\x89PNG\r\n\x1a\n"
width, height = struct.unpack(">II", signature[16:24])
assert width >= 1200, (width, height)
assert height >= 700, (width, height)
PY

awk -F, '!($1 == "ssd_cold_fault_read" && $3 == "2097152" && $4 == "11")' \
	"$csv" >"$tmp_dir/incomplete.csv"
set +e
MPLCONFIGDIR="$tmp_dir/matplotlib" \
python3 "$repo_root/tools/plot_vmem_sw_scaling.py" \
	--input "$tmp_dir/incomplete.csv" \
	--png "$tmp_dir/incomplete.png" \
	--pdf "$tmp_dir/incomplete.pdf" \
	>"$tmp_dir/incomplete.out" 2>"$tmp_dir/incomplete.err"
status=$?
set -e
[[ "$status" == 2 ]]
grep -q 'expected 11 samples' "$tmp_dir/incomplete.err"
[[ ! -e "$tmp_dir/incomplete.png" ]]
[[ ! -e "$tmp_dir/incomplete.pdf" ]]

awk -F, '!($1 == "ssd_fsync" && $4 == "11")' \
	"$csv" >"$tmp_dir/missing-bounded.csv"
set +e
MPLCONFIGDIR="$tmp_dir/matplotlib" \
python3 "$repo_root/tools/plot_vmem_sw_scaling.py" \
	--input "$tmp_dir/missing-bounded.csv" \
	--png "$tmp_dir/missing-bounded.png" \
	--pdf "$tmp_dir/missing-bounded.pdf" \
	>"$tmp_dir/missing-bounded.out" 2>"$tmp_dir/missing-bounded.err"
status=$?
set -e
[[ "$status" == 2 ]]
grep -q 'ssd_fsync size 4096: expected 11 samples' \
	"$tmp_dir/missing-bounded.err"
[[ ! -e "$tmp_dir/missing-bounded.png" ]]

cp "$csv" "$tmp_dir/unknown.csv"
printf 'unknown_metric,ssd,4096,1,1.0,1.0\n' >>"$tmp_dir/unknown.csv"
set +e
MPLCONFIGDIR="$tmp_dir/matplotlib" \
python3 "$repo_root/tools/plot_vmem_sw_scaling.py" \
	--input "$tmp_dir/unknown.csv" \
	--png "$tmp_dir/unknown.png" \
	--pdf "$tmp_dir/unknown.pdf" \
	>"$tmp_dir/unknown.out" 2>"$tmp_dir/unknown.err"
status=$?
set -e
[[ "$status" == 2 ]]
grep -q 'unexpected metric unknown_metric' "$tmp_dir/unknown.err"
[[ ! -e "$tmp_dir/unknown.png" ]]

cp "$csv" "$tmp_dir/duplicate.csv"
grep '^ssd_cached_write,ssd,4096,11,' "$csv" \
	>>"$tmp_dir/duplicate.csv"
set +e
MPLCONFIGDIR="$tmp_dir/matplotlib" \
python3 "$repo_root/tools/plot_vmem_sw_scaling.py" \
	--input "$tmp_dir/duplicate.csv" \
	--png "$tmp_dir/duplicate.png" \
	--pdf "$tmp_dir/duplicate.pdf" \
	>"$tmp_dir/duplicate.out" 2>"$tmp_dir/duplicate.err"
status=$?
set -e
[[ "$status" == 2 ]]
grep -q 'ssd_cached_write size 4096: expected 11 samples' \
	"$tmp_dir/duplicate.err"
[[ ! -e "$tmp_dir/duplicate.png" ]]

sed 's/^ssd_fsync,ssd,4096,1,[^,]*/ssd_fsync,ssd,4096,1,broken/' \
	"$csv" >"$tmp_dir/malformed.csv"
set +e
MPLCONFIGDIR="$tmp_dir/matplotlib" \
python3 "$repo_root/tools/plot_vmem_sw_scaling.py" \
	--input "$tmp_dir/malformed.csv" \
	--png "$tmp_dir/malformed.png" \
	--pdf "$tmp_dir/malformed.pdf" \
	>"$tmp_dir/malformed.out" 2>"$tmp_dir/malformed.err"
status=$?
set -e
[[ "$status" == 2 ]]
grep -q 'invalid numeric field' "$tmp_dir/malformed.err"
[[ ! -e "$tmp_dir/malformed.png" ]]
