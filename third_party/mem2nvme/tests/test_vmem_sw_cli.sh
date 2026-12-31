#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

cc -std=c11 -Wall -Wextra -Werror -I"$repo_root/host" \
	"$repo_root/tools/vmem_prefetch.c" -o "$tmp_dir/vmem-prefetch"
if "$tmp_dir/vmem-prefetch" >"$tmp_dir/out" 2>&1; then
	exit 1
fi
grep -q 'layout' "$tmp_dir/out"
grep -q 'flush' "$tmp_dir/out"
grep -q 'logical-hint' "$tmp_dir/out"

cc -std=c11 -Wall -Wextra -Werror -I"$repo_root/host" \
	"$repo_root/tools/vmem_sw_smoke.c" -pthread -o "$tmp_dir/vmem-sw-smoke"
if "$tmp_dir/vmem-sw-smoke" >"$tmp_dir/smoke-out" 2>&1; then
	exit 1
fi
grep -q 'info' "$tmp_dir/smoke-out"
grep -q 'classify' "$tmp_dir/smoke-out"
grep -q 'alias' "$tmp_dir/smoke-out"
grep -q 'concurrent-read' "$tmp_dir/smoke-out"
grep -q 'mmap-reject' "$tmp_dir/smoke-out"
grep -q 'write-page' "$tmp_dir/smoke-out"
grep -q 'dirty-page' "$tmp_dir/smoke-out"
grep -q 'mprotect-dirty' "$tmp_dir/smoke-out"
grep -q 'read-page' "$tmp_dir/smoke-out"
