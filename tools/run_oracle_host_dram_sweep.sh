#!/usr/bin/env bash
# Host-DRAM Oracle (--oracle-dram --image FILE). Does not run PipeANN.
# T2I uses the same packed image as compare_10m_oracle_T*_nq500.log.
set -euo pipefail
ROOT=/root/chukexin/CXL-ANNS-KX
BIN=${BIN:-$ROOT/.worktrees/eval-flashanns-10m/serving/search_beam}
OUT=${OUT:-$ROOT/results/eval/oracle_host_dram}
STAMP=${STAMP:-$(date +%Y%m%d_%H%M%S)}
RUN=$OUT/raw/$STAMP
mkdir -p "$RUN"
SUMMARY=$RUN/summary.jsonl

if [[ ! -x $BIN ]]; then
  echo "missing binary $BIN" >&2
  exit 2
fi

meminfo() {
  python3 - <<'PY'
import re
t=open("/proc/meminfo").read()
def g(k):
    m=re.search(rf"^{k}:\s+(\d+)", t, re.M)
    return int(m.group(1)) if m else -1
print(f"MemAvailable_kB={g('MemAvailable')} Committed_AS={g('Committed_AS')} CommitLimit={g('CommitLimit')}")
PY
}

run_one() {
  local ds=$1 L=$2 th=$3 nq=$4 image=$5 graph=$6 nav=$7 entry=$8 queries=$9 gt=${10} idmap=${11} piv=${12} cmp=${13} metric=${14}
  local tag=${ds}-T${th}-L${L}-nq${nq}
  local log=$RUN/${tag}.log
  echo "==== $tag $(date -Is) ====" | tee "$log"
  meminfo | tee -a "$log"
  echo "image=$image" | tee -a "$log"
  set +e
  numactl --cpunodebind=0 --membind=0 "$BIN" \
    --diskann-layout --oracle-dram --dram-backend dax \
    --image "$image" \
    --nav-graph "$nav" --graph-file "$graph" \
    --entry "$entry" \
    --queries "$queries" --gt "$gt" \
    --id-map "$idmap" \
    --metric "$metric" \
    --beam "$L" --k 10 --iters 0 \
    --max-q "$nq" --shuffle-seed 42 --cpu-affinity \
    --threads "$th" --shared-window --policy P0 \
    --pq-nav --pq-pivots "$piv" --pq-compressed "$cmp" \
    2>&1 | tee -a "$log"
  local rc=${PIPESTATUS[0]}
  set -e
  python3 - "$SUMMARY" "$ds" "$L" "$th" "$nq" "$rc" "$log" "$image" <<'PY'
import json, re, sys
summary, ds, L, th, nq, rc, log, image = sys.argv[1:]
text = open(log, errors="replace").read()
def grab(pat, cast=float):
    m = re.search(pat, text, re.M)
    return cast(m.group(1)) if m else None
row = {
    "dataset": ds,
    "L": int(L),
    "T": int(th),
    "nq": int(nq),
    "rc": int(rc),
    "image": image,
    "qps": grab(r"throughput_QPS=([0-9.]+)"),
    "recall": grab(r"recall@10=([0-9.]+)"),
    "lat_ms": grab(r"latency_ms mean=([0-9.]+)"),
    "lat_p99_ms": grab(r"p99=([0-9.]+)"),
    "nvme_read_B": grab(r"nvme_read_B=([0-9]+)", int),
    "wall_s": grab(r"wall_s=([0-9.]+)"),
}
open(summary, "a").write(json.dumps(row, sort_keys=True) + "\n")
print("JSON", json.dumps(row, sort_keys=True))
if row["rc"] != 0:
    sys.exit(row["rc"])
if row["qps"] is None or row["recall"] is None:
    sys.exit(3)
if row["nvme_read_B"] not in (None, 0):
    print("WARN timed NAND traffic on host-DRAM oracle", row["nvme_read_B"], file=sys.stderr)
PY
}

t2i_image=/mnt/disk0/chukexin_motivation/serving_t2i_10m/diskann_t2i_10m.bin
t2i_graph=/mnt/disk0/chukexin_motivation/serving_t2i_10m/diskann_t2i_10m.graph.bin
t2i_nav=/root/chukexin/CXL-ANNS-KX/results/paper_figs/nav_10k.bin
t2i_entry=/mnt/disk0/chukexin_motivation/serving_t2i_10m/serving_entry_t2i_10m_pagebin.bin
t2i_q=/mnt/disk0/chukexin_motivation/serving_t2i_10m/query_10k.fbin
t2i_gt=/mnt/disk0/chukexin_motivation/serving_t2i_10m/gt_10k_k10.ibin
t2i_id=/mnt/disk0/chukexin_motivation/serving_t2i_10m/new_to_old_pagebin.bin
t2i_piv=/mnt/disk0/chukexin_motivation/pipeann_t2i10m/idx_t2i64_pq_pivots.bin
t2i_cmp=/mnt/disk0/chukexin_motivation/pipeann_t2i10m/idx_t2i64_pq_compressed.bin

yfcc_image=/mnt/disk0/chukexin_motivation/serving_yfcc_10m/diskann_yfcc_10m.bin
yfcc_graph=/mnt/disk0/chukexin_motivation/serving_yfcc_10m/diskann_yfcc_10m.graph.bin
yfcc_nav=/mnt/disk0/chukexin_motivation/serving_yfcc_10m/nav_10k.bin
yfcc_entry=/mnt/disk0/chukexin_motivation/serving_yfcc_10m/serving_entry_yfcc_10m_pagebin.bin
yfcc_q=/mnt/disk0/chukexin_motivation/serving_yfcc_10m/query_10k.fbin
yfcc_gt=/mnt/disk0/chukexin_motivation/serving_yfcc_10m/gt_10k_k10.ibin
yfcc_id=/mnt/disk0/chukexin_motivation/serving_yfcc_10m/new_to_old_pagebin.bin
yfcc_piv=/mnt/disk0/chukexin_motivation/serving_yfcc_10m/index_pq64_pq_pivots.bin
yfcc_cmp=/mnt/disk0/chukexin_motivation/serving_yfcc_10m/index_pq64_pq_compressed.bin

laion_image=/mnt/disk0/chukexin_motivation/serving_laion_10m/diskann_laion_10m.bin
laion_graph=/mnt/disk0/chukexin_motivation/serving_laion_10m/diskann_laion_10m.graph.bin
laion_nav=/mnt/disk0/chukexin_motivation/serving_laion_10m/nav_10k.bin
laion_entry=/mnt/disk0/chukexin_motivation/serving_laion_10m/serving_entry_laion_10m_pagebin.bin
laion_q=/mnt/disk0/chukexin_motivation/serving_laion_10m/query_10k.fbin
laion_gt=/mnt/disk0/chukexin_motivation/serving_laion_10m/gt_10k_k10.ibin
laion_id=/mnt/disk0/chukexin_motivation/serving_laion_10m/new_to_old_pagebin.bin
laion_piv=/mnt/disk0/chukexin_motivation/serving_laion_10m/index_pq64_pq_pivots.bin
laion_cmp=/mnt/disk0/chukexin_motivation/serving_laion_10m/index_pq64_pq_compressed.bin

cmd=${1:-help}
echo "OUT=$RUN BIN=$BIN" | tee "$RUN/README.txt"
case "$cmd" in
  t2i-conflict)
    nq=${NQ:-500}
    for t in ${TS:-1 8 16}; do
      run_one t2i10m 400 "$t" "$nq" "$t2i_image" "$t2i_graph" "$t2i_nav" "$t2i_entry" \
        "$t2i_q" "$t2i_gt" "$t2i_id" "$t2i_piv" "$t2i_cmp" mips
    done
    ;;
  sweep)
    nq=${NQ:-10000}
    th=${T:-8}
    ds=${2:-all}
    Ls=${LS:-50 100 200 400 800 1600}
    do_t2i=0; do_yfcc=0; do_laion=0
    case "$ds" in
      all) do_t2i=1; do_yfcc=1; do_laion=1 ;;
      t2i10m|t2i) do_t2i=1 ;;
      yfcc10m|yfcc) do_yfcc=1 ;;
      laion10m|laion) do_laion=1 ;;
      *) echo "usage: $0 sweep [all|t2i|yfcc|laion]"; exit 2 ;;
    esac
    if [[ $do_t2i == 1 ]]; then
      for L in $Ls; do
        run_one t2i10m "$L" "$th" "$nq" "$t2i_image" "$t2i_graph" "$t2i_nav" "$t2i_entry" \
          "$t2i_q" "$t2i_gt" "$t2i_id" "$t2i_piv" "$t2i_cmp" mips
      done
    fi
    if [[ $do_yfcc == 1 ]]; then
      for L in $Ls; do
        run_one yfcc10m "$L" "$th" "$nq" "$yfcc_image" "$yfcc_graph" "$yfcc_nav" "$yfcc_entry" \
          "$yfcc_q" "$yfcc_gt" "$yfcc_id" "$yfcc_piv" "$yfcc_cmp" l2
      done
    fi
    if [[ $do_laion == 1 ]]; then
      avail_kb=$(awk '/MemAvailable:/ {print $2}' /proc/meminfo)
      img_kb=$((39 * 1024 * 1024))
      if (( avail_kb < img_kb )); then
        echo "SKIP laion10m: image 39GiB > MemAvailable ${avail_kb}kB" | tee -a "$RUN/README.txt"
        python3 - "$SUMMARY" <<'PY'
import json,sys
open(sys.argv[1],"a").write(json.dumps({
  "dataset":"laion10m","skipped":True,
  "reason":"39GiB packed image cannot reside in 30GiB host DRAM"
})+"\n")
PY
      else
        for L in $Ls; do
          run_one laion10m "$L" "$th" "$nq" "$laion_image" "$laion_graph" "$laion_nav" "$laion_entry" \
            "$laion_q" "$laion_gt" "$laion_id" "$laion_piv" "$laion_cmp" mips
        done
      fi
    fi
    ;;
  *)
    echo "usage: $0 t2i-conflict | sweep [all|t2i|yfcc|laion]"
    echo "  NQ=500 T=8 LS='50 100 200 400 800 1600' TS='1 8 16'"
    exit 2
    ;;
esac
echo "summary $SUMMARY"
