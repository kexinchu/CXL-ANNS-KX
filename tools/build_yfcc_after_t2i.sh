#!/usr/bin/env bash
# Wait without load; build YFCC only after the complete T2I campaign is sealed.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
UNIT=flashanns-eval-t2i-68c6.service
ACCEPTED=$ROOT/results/eval/flashanns/accepted/t2i10m/68c6

source "$ROOT/tools/eval_host_cold_lib.sh"
eval_wait_for_accepted_count "$UNIT" "$ACCEPTED" 275
[[ "$(systemctl show "$UNIT" -p Result --value)" == success ]]
exec /bin/bash "$ROOT/tools/build_eval_dataset_artifacts.sh" yfcc10m
