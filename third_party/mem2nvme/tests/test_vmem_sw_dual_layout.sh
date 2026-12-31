#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
out="$(mktemp /tmp/vmem-sw-backing-test.XXXXXX)"
trap 'rm -f "$out"' EXIT

cc -std=c11 -Wall -Wextra -Werror -I"$repo_root/host" \
	"$repo_root/tests/vmem_sw_backing_test.c" -o "$out"
"$out"

echo "vmem_sw dual backing mapper: PASS"
