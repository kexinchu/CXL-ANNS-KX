#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
shell_h="$repo_root/host/shell.h"
mem2nvme_c="$repo_root/host/mem2nvme.c"
vmem_c="$repo_root/host/vmem.c"
gitignore="$repo_root/.gitignore"
host_makefile="$repo_root/host/Makefile"

test -f "$shell_h"
test -f "$mem2nvme_c"
test -f "$vmem_c"
test -f "$host_makefile"

grep -q "struct vmem_bar_info" "$shell_h"
grep -q "shell_driver_get_vmem_bar" "$shell_h"
grep -q "shell_driver_put_vmem_bar" "$shell_h"
grep -q "VMEM_INFO_F_NVMEX_BAR" "$shell_h"

grep -q "shell_driver_get_vmem_bar" "$mem2nvme_c"
grep -q "shell_driver_put_vmem_bar" "$mem2nvme_c"
grep -q "EXPORT_SYMBOL_GPL(shell_driver_get_vmem_bar)" "$mem2nvme_c"
grep -q "EXPORT_SYMBOL_GPL(shell_driver_put_vmem_bar)" "$mem2nvme_c"
grep -q "pci_resource_start(pdev, 0)" "$mem2nvme_c"
grep -q "pci_resource_len(pdev, 0)" "$mem2nvme_c"
grep -q 'static char \*target_bdf' "$mem2nvme_c"
grep -q 'module_param(target_bdf, charp, 0444)' "$mem2nvme_c"
grep -q 'MODULE_PARM_DESC(target_bdf' "$mem2nvme_c"
grep -q 'strcmp(target_bdf, pci_name(pdev))' "$mem2nvme_c"

selector_line="$(
	grep -n 'if (target_bdf\[0\].*strcmp(target_bdf, pci_name(pdev))' \
		"$mem2nvme_c" | cut -d: -f1
)"
enable_line="$(grep -n 'err = pcim_enable_device(pdev)' "$mem2nvme_c" | cut -d: -f1)"
test -n "$selector_line"
test -n "$enable_line"
((selector_line < enable_line))

grep -q "shell_driver_get_vmem_bar" "$vmem_c"
grep -q "shell_driver_put_vmem_bar" "$vmem_c"
grep -q "VMEM_INFO_F_NVMEX_BAR" "$vmem_c"
! grep -q "pci_register_driver(&vmem_driver)" "$vmem_c"
! grep -q "pci_request_region(pdev, 0, VMEM_DRIVER_NAME)" "$vmem_c"

grep -q "!host/vmem.c" "$gitignore"

grep -q "VMEM_ONLY" "$host_makefile"
grep -q "mem2nvme.o vmem.o" "$host_makefile"
