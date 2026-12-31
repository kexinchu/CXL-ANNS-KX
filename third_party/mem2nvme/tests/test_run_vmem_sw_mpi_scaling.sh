#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

cat >"$tmp_dir/fake-mpirun" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
while (($#)); do
	case "$1" in
		--allow-run-as-root|--oversubscribe)
			shift
			;;
		-np)
			export FAKE_NP="$2"
			shift 2
			;;
		*)
			exec "$@"
			;;
	esac
done
exit 2
EOF

cat >"$tmp_dir/fake-litmus" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
device="$1"
shift
if [[ "${1:-}" == --recover ]]; then
	printf 'recover %s %s\n' "$device" "$2" >>"$FAKE_LOG"
	rm -f -- "$2"
	exit 0
fi
tier=
algorithm=
profile=
writers=
iterations=
trials=
backup=
while (($#)); do
	case "$1" in
		--tier) tier="$2"; shift 2 ;;
		--algorithm) algorithm="$2"; shift 2 ;;
		--profile) profile="$2"; shift 2 ;;
		--writers) writers="$2"; shift 2 ;;
		--iterations) iterations="$2"; shift 2 ;;
		--trials) trials="$2"; shift 2 ;;
		--backup-file) backup="$2"; shift 2 ;;
		--no-header|--run) shift ;;
		*) exit 2 ;;
	esac
done
printf 'run %s %s %s %s %s %s\n' \
	"$tier" "$algorithm" "$profile" "$FAKE_NP" "$writers" "$trials" \
	>>"$FAKE_LOG"
if [[ -n "$backup" ]]; then
	: >"$backup"
fi
if [[ "${FAKE_FAIL_ON:-}" == \
	"$tier:$algorithm:$profile:$FAKE_NP" ]]; then
	exit 9
fi
readers=$((FAKE_NP - writers))
for ((trial = 1; trial <= trials; trial++)); do
	read_ops=$((readers * iterations))
	write_ops=$((writers * iterations))
	printf '%s,%s,%s,%s,%s,%s,%s,%s,0.010000000,%s,%s,0,0,1.000000000,1.000000000,2.000000000\n' \
		"$tier" "$algorithm" "$profile" "$FAKE_NP" "$trial" \
		"$readers" "$writers" "$iterations" "$read_ops" "$write_ops"
done
if [[ -n "$backup" ]]; then
	rm -f -- "$backup"
fi
EOF
chmod +x "$tmp_dir/fake-mpirun" "$tmp_dir/fake-litmus"

export FAKE_LOG="$tmp_dir/calls.log"
MPIRUN="$tmp_dir/fake-mpirun" \
	bash "$repo_root/tools/run_vmem_sw_mpi_scaling.sh" \
	/dev/vmem0 "$tmp_dir/results.csv" \
	--binary "$tmp_dir/fake-litmus" --iterations 7 --trials 5 --run

[[ "$(wc -l <"$tmp_dir/results.csv")" == 451 ]]
[[ "$(grep -c '^run ' "$FAKE_LOG")" == 90 ]]
[[ "$(grep -c '^recover ' "$FAKE_LOG" || true)" == 0 ]]
[[ "$(head -n 1 "$tmp_dir/results.csv")" == \
	'tier,algorithm,profile,processes,trial,readers,writers,iterations_per_rank,duration_s,read_ops,write_ops,reader_retries,violations,read_mops,write_mops,total_mops' ]]

for expected in \
	'run ram seqlock read-heavy 2 1 5' \
	'run ssd rwlock balanced 16 8 5' \
	'run ssd rcu write-heavy 32 31 5'; do
	grep -qx "$expected" "$FAKE_LOG"
done

: >"$FAKE_LOG"
export FAKE_FAIL_ON='ssd:seqlock:read-heavy:2'
set +e
MPIRUN="$tmp_dir/fake-mpirun" \
	bash "$repo_root/tools/run_vmem_sw_mpi_scaling.sh" \
	/dev/vmem0 "$tmp_dir/partial.csv" \
	--binary "$tmp_dir/fake-litmus" --iterations 7 --trials 5 --run
status=$?
set -e
[[ "$status" != 0 ]]
[[ ! -e "$tmp_dir/partial.csv" ]]
[[ "$(grep -c '^recover ' "$FAKE_LOG")" == 1 ]]

printf 'PASS: vmem MPI scaling launcher matrix and recovery contract\n'
