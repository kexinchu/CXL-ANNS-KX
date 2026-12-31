#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
pci_c="$repo_root/host/pci.c"
targets_c="$repo_root/host/nvmex_targets.c"
targets_h="$repo_root/host/nvmex_targets.h"
makefile="$repo_root/host/Makefile"

test -s "$targets_c"
test -s "$targets_h"

grep -Eq '^nvmex-y[[:space:]]*\+=[[:space:]]*pci\.o[[:space:]]+nvmex_targets\.o$' "$makefile"
grep -q 'module_param(target_bdf, charp, 0444)' "$pci_c"
grep -q 'module_param(target_bdfs, charp, 0444)' "$pci_c"
grep -q 'nvmex_target_set_parse' "$pci_c"
grep -q 'nvmex_target_set_index' "$pci_c"
grep -q 'dev->cxl_queue_index = target_index;' "$pci_c"
grep -q '#define NVMEX_MAX_TARGETS[[:space:]]*2' "$targets_h"
grep -q '#define NVMEX_BDF_TEXT_LEN[[:space:]]*12' "$targets_h"

grep -q 'strlen(text) != NVMEX_BDF_TEXT_LEN' "$targets_c"
grep -q 'sscanf(text, "%4x:%2x:%2x.%1x%n"' "$targets_c"
grep -q 'bus > 0xff' "$targets_c"
grep -q 'slot > 0x1f' "$targets_c"
grep -q 'function > 7' "$targets_c"
grep -q 'strcmp(text, canonical)' "$targets_c"
grep -q 'parsed.count != NVMEX_MAX_TARGETS' "$targets_c"
grep -q 'strcmp(parsed.bdf\[0\], parsed.bdf\[1\])' "$targets_c"

parse_line="$(grep -n 'nvmex_target_set_parse(&nvmex_targets' "$pci_c" | cut -d: -f1)"
register_line="$(grep -n 'pci_register_driver(&nvmex_driver)' "$pci_c" | cut -d: -f1)"
match_line="$(grep -n 'nvmex_target_set_index(&nvmex_targets' "$pci_c" | cut -d: -f1)"
alloc_line="$(grep -n 'nvme_pci_alloc_dev(pdev, id)' "$pci_c" | head -1 | cut -d: -f1)"

test -n "$parse_line"
test -n "$register_line"
test -n "$match_line"
test -n "$alloc_line"
((parse_line < register_line))
((match_line < alloc_line))

! grep -q 'strcmp(target_bdf, pci_name(pdev))' "$pci_c"

echo "nvmex dual-target static contract: PASS"
