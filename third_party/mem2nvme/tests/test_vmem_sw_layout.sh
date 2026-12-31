#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

cc -std=c11 -Wall -Wextra -Werror -I"$repo_root/host" \
	"$repo_root/tests/vmem_sw_abi_test.c" -o "$tmp_dir/abi"
cc -std=c11 -Wall -Wextra -Werror -I"$repo_root/host" \
	"$repo_root/tests/vmem_sw_layout_test.c" -o "$tmp_dir/layout"
"$tmp_dir/abi"
"$tmp_dir/layout"
