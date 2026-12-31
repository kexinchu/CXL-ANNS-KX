#!/usr/bin/env bash
set -euo pipefail

header='tier,algorithm,profile,processes,trial,readers,writers,iterations_per_rank,duration_s,read_ops,write_ops,reader_retries,violations,read_mops,write_mops,total_mops'

usage()
{
	printf 'Usage: %s DEVICE OUTPUT [--binary PATH] [--iterations N] [--trials N] --run\n' \
		"$0" >&2
}

if (($# < 2)); then
	usage
	exit 2
fi

run_gate=0
for argument in "$@"; do
	[[ "$argument" == --run ]] && run_gate=1
done
if ((run_gate == 0)); then
	printf 'FAIL CLI: explicit --run approval is required\n' >&2
	usage
	exit 2
fi

device="$1"
output="$2"
shift 2
binary="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/vmem-sw-mpi-litmus"
iterations=20000
trials=5
while (($#)); do
	case "$1" in
		--binary)
			(($# >= 2)) || { usage; exit 2; }
			binary="$2"
			shift 2
			;;
		--iterations)
			(($# >= 2)) || { usage; exit 2; }
			iterations="$2"
			shift 2
			;;
		--trials)
			(($# >= 2)) || { usage; exit 2; }
			trials="$2"
			shift 2
			;;
		--run)
			shift
			;;
		*)
			usage
			exit 2
			;;
	esac
done

[[ "$iterations" =~ ^[1-9][0-9]*$ ]] || {
	printf 'FAIL CLI: iterations must be positive\n' >&2
	exit 2
}
[[ "$trials" =~ ^[1-9][0-9]*$ ]] || {
	printf 'FAIL CLI: trials must be positive\n' >&2
	exit 2
}
[[ -x "$binary" ]] || {
	printf 'FAIL CLI: binary is not executable: %s\n' "$binary" >&2
	exit 2
}

output_dir="$(dirname "$output")"
[[ -d "$output_dir" ]] || {
	printf 'FAIL CLI: output directory does not exist: %s\n' "$output_dir" >&2
	exit 2
}

umask 077
temporary_output="$(mktemp "$output.tmp.XXXXXX")"
backup_dir="$(mktemp -d "${TMPDIR:-/tmp}/vmem-mpi-backup.XXXXXX")"
current_backup=
mpirun_command="${MPIRUN:-mpirun}"

cleanup()
{
	status=$?
	trap - EXIT INT TERM
	recovery_failed=0
	if [[ -n "$current_backup" && -e "$current_backup" ]]; then
		if ! "$binary" "$device" --recover "$current_backup"; then
			printf 'FAIL recovery: backup preserved at %s\n' \
				"$current_backup" >&2
			recovery_failed=1
		fi
	fi
	rm -f -- "$temporary_output"
	if [[ -d "$backup_dir" ]]; then
		rmdir "$backup_dir" 2>/dev/null || true
	fi
	if ((recovery_failed)); then
		exit 1
	fi
	exit "$status"
}
trap cleanup EXIT INT TERM

printf '%s\n' "$header" >"$temporary_output"

writer_count()
{
	profile="$1"
	processes="$2"
	case "$profile" in
		read-heavy) printf '1\n' ;;
		balanced) printf '%s\n' "$((processes / 2))" ;;
		write-heavy) printf '%s\n' "$((processes - 1))" ;;
		*) return 2 ;;
	esac
}

for tier in ram ssd; do
	for algorithm in seqlock rwlock rcu; do
		for profile in read-heavy balanced write-heavy; do
			for processes in 2 4 8 16 32; do
				writers="$(writer_count "$profile" "$processes")"
				arguments=(
					"$device"
					--tier "$tier"
					--algorithm "$algorithm"
					--profile "$profile"
					--writers "$writers"
					--iterations "$iterations"
					--trials "$trials"
					--no-header
				)
				if [[ "$tier" == ssd ]]; then
					current_backup="$backup_dir/${algorithm}-${profile}-${processes}.page"
					arguments+=(--backup-file "$current_backup")
				else
					current_backup=
				fi
				arguments+=(--run)
				"$mpirun_command" --allow-run-as-root --oversubscribe \
					-np "$processes" "$binary" "${arguments[@]}" \
					>>"$temporary_output"
				if [[ -n "$current_backup" && -e "$current_backup" ]]; then
					"$binary" "$device" --recover "$current_backup"
					printf 'FAIL recovery: MPI run left an SSD backup\n' >&2
					current_backup=
					exit 1
				fi
				current_backup=
			done
		done
	done
done

expected_rows=$((3 * 3 * 2 * 5 * trials))
actual_rows=$(( $(wc -l <"$temporary_output") - 1 ))
if ((actual_rows != expected_rows)); then
	printf 'FAIL output: got %s rows, expected %s\n' \
		"$actual_rows" "$expected_rows" >&2
	exit 1
fi
awk -F, -v expected_fields=16 '
	NR == 1 { next }
	NF != expected_fields {
		printf "FAIL output: row %d has %d fields\n", NR, NF > "/dev/stderr"
		exit 1
	}
	$13 != 0 {
		printf "FAIL output: row %d has violations=%s\n", NR, $13 > "/dev/stderr"
		exit 1
	}
' "$temporary_output"

mv -f -- "$temporary_output" "$output"
temporary_output=
rmdir "$backup_dir"
backup_dir=
trap - EXIT INT TERM
printf 'PASS: wrote %s reviewed rows to %s\n' "$actual_rows" "$output" >&2
