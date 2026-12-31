#!/usr/bin/env bash
set -euo pipefail

# 无 /dev/vmem0 → busy 检查应跳过（exit 0 的 identity 前半）
# 有 holder → 脚本 --probe-only 必须 exit 3

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
script="$repo_root/tools/bringup_fpga_cxl.sh"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

fail()
{
	echo "FAIL: $*" >&2
	exit 1
}

[[ -e "$script" ]] || fail "missing $script"
# Skip contract: busy only runs when the node exists (无 /dev/vmem0 → 不查 fuser).
grep -q -- '-e /dev/vmem0' "$script" || fail "die_busy must guard on /dev/vmem0 existence"
grep -q 'exit 3' "$script" || fail "busy path must exit 3"

mkdir -p "$tmp_dir/bin"
cat >"$tmp_dir/bin/fuser" <<'EOF'
#!/usr/bin/env bash
# Fake holder: fuser /dev/vmem0 is non-empty and exits 0.
set -euo pipefail
verbose=0
target=""
for arg in "$@"; do
	case "$arg" in
	-v) verbose=1 ;;
	/dev/vmem0) target=/dev/vmem0 ;;
	esac
done
if [[ "$target" == /dev/vmem0 ]]; then
	if [[ "$verbose" == 1 ]]; then
		echo "     USER        PID ACCESS COMMAND" >&2
		echo "/dev/vmem0:    fake       9999 f.... pack_nbr_bundle" >&2
	else
		echo 9999
	fi
	exit 0
fi
exit 1
EOF
chmod +x "$tmp_dir/bin/fuser"

run_probe()
{
	local out="$1" err="$2"
	shift 2
	set +e
	"$@" bash "$script" --probe-only >"$out" 2>"$err"
	echo $?
	set -e
}

# 有 holder（PATH 里的假 fuser 非空）→ 必须 BUSY + exit 3。
# 无 /dev/vmem0 时 die_busy 根本不调 fuser，此分支改测跳过。
if [[ -e /dev/vmem0 ]]; then
	rc="$(run_probe "$tmp_dir/busy.out" "$tmp_dir/busy.err" env PATH="$tmp_dir/bin:$PATH")"
	[[ "$rc" == 3 ]] || fail "holder: expected exit 3, got $rc"
	grep -q BUSY "$tmp_dir/busy.err" || fail "holder: expected BUSY on stderr"
else
	rc="$(run_probe "$tmp_dir/skip.out" "$tmp_dir/skip.err" env PATH="$tmp_dir/bin:$PATH")"
	[[ "$rc" != 3 ]] || fail "no /dev/vmem0 must not exit 3"
	if grep -q BUSY "$tmp_dir/skip.err"; then
		fail "no /dev/vmem0 must skip busy (got BUSY)"
	fi
fi

echo "bringup busy lock: PASS"
