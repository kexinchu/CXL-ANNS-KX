#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source_file="$repo_root/tools/vmem_prefetch.c"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

test -f "$source_file"

cc -std=c11 -Wall -Wextra -Werror \
	-I"$repo_root/host" \
	"$source_file" \
	-o "$tmp_dir/vmem-prefetch"

if "$tmp_dir/vmem-prefetch" >"$tmp_dir/out" 2>&1; then
	echo "vmem-prefetch without arguments unexpectedly succeeded" >&2
	exit 1
fi

grep -q 'Usage:' "$tmp_dir/out"
grep -q 'get' "$tmp_dir/out"
grep -q 'set' "$tmp_dir/out"
grep -q 'hint' "$tmp_dir/out"
