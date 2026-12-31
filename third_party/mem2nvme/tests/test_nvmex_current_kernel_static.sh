#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
pci_c="$repo_root/host/pci.c"
makefile="$repo_root/host/Makefile"

test -f "$pci_c"
test -f "$makefile"

grep -Eq '^nvmex-y[[:space:]]*\+=[[:space:]]*pci\.o[[:space:]]+nvmex_targets\.o$' "$makefile"
! grep -Eq '^nvmex-y.*(core|ioctl|sysfs|pr)\.o' "$makefile"

grep -q 'static char \*target_bdf' "$pci_c"
grep -q 'module_param(target_bdf, charp, 0444)' "$pci_c"
grep -q 'MODULE_PARM_DESC(target_bdf' "$pci_c"
grep -q 'module_param(target_bdfs, charp, 0444)' "$pci_c"
grep -q 'nvmex_target_set_parse' "$pci_c"
grep -q 'nvmex_target_set_index' "$pci_c"
! grep -q 'strcmp(target_bdf, pci_name(pdev))' "$pci_c"

selector_line="$(
	grep -n 'nvmex_target_set_index(&nvmex_targets' "$pci_c" | head -1 | cut -d: -f1
)"
allocation_line="$(
	grep -n 'dev = nvme_pci_alloc_dev(pdev, id)' "$pci_c" |
		head -1 | cut -d: -f1
)"
test -n "$selector_line"
test -n "$allocation_line"
((selector_line < allocation_line))

grep -q 'nvme_ctrl_meta_sgl_supported' "$pci_c"
grep -q 'blk_mq_num_possible_queues' "$pci_c"
grep -q 'nvme_set_queue_count(&dev->ctrl, &total_io_queues)' "$pci_c"
grep -Eq '\.name[[:space:]]*=[[:space:]]*"nvmex"' "$pci_c"
! grep -q 'nvme_core_init' "$pci_c"

grep -q '#define NVMEX_FPGA_QUEUES[[:space:]]*1' "$pci_c"
grep -q '#include "shell.h"' "$pci_c"
grep -q 'u16 fpga_qid;' "$pci_c"
grep -q 'bool fpga_queue_live;' "$pci_c"
grep -q 'total_io_queues = nr_io_queues + NVMEX_FPGA_QUEUES;' "$pci_c"
grep -q 'dev->fpga_qid = total_io_queues;' "$pci_c"
grep -q 'nr_io_queues = total_io_queues - NVMEX_FPGA_QUEUES;' "$pci_c"
grep -q 'if (total_io_queues <= NVMEX_FPGA_QUEUES)' "$pci_c"

grep -q 'shell_driver_get_queue_addr_ntc(0, &cq_addr, 1)' "$pci_c"
grep -q 'shell_driver_get_queue_addr_ntc(0, &sq_addr, 0)' "$pci_c"
grep -q 'cq_addr == U64_MAX' "$pci_c"
grep -q 'sq_addr == U64_MAX' "$pci_c"
grep -q 'cmd.create_cq.opcode = nvme_admin_create_cq;' "$pci_c"
grep -q 'cmd.create_sq.opcode = nvme_admin_create_sq;' "$pci_c"
grep -q 'adapter_delete_sq(dev, dev->fpga_qid)' "$pci_c"
grep -q 'adapter_delete_cq(dev, dev->fpga_qid)' "$pci_c"

grep -q 'pci_resource_start(pdev, 0) + NVME_REG_DBS' "$pci_c"
grep -q 'dev->fpga_qid \* 2 \* dev->db_stride \* sizeof(u32)' "$pci_c"
grep -q 'cq_db = sq_db + dev->db_stride \* sizeof(u32);' "$pci_c"
grep -q 'shell_driver_set_db_reg_addr(0, dev->fpga_qid, sq_db, cq_db)' "$pci_c"
grep -q 'shell_driver_enable_sq(0, BIT(0))' "$pci_c"
grep -q 'shell_driver_enable_sq(0, 0)' "$pci_c"
grep -q 'result = nvmex_create_fpga_io_queue(dev);' "$pci_c"

create_cq_line="$(grep -n 'cmd.create_cq.opcode = nvme_admin_create_cq;' "$pci_c" | head -1 | cut -d: -f1)"
create_sq_line="$(grep -n 'cmd.create_sq.opcode = nvme_admin_create_sq;' "$pci_c" | head -1 | cut -d: -f1)"
set_db_line="$(grep -n 'shell_driver_set_db_reg_addr(0, dev->fpga_qid, sq_db, cq_db)' "$pci_c" | head -1 | cut -d: -f1)"
enable_line="$(grep -n 'shell_driver_enable_sq(0, BIT(0))' "$pci_c" | head -1 | cut -d: -f1)"
test -n "$create_cq_line"
test -n "$create_sq_line"
test -n "$set_db_line"
test -n "$enable_line"
((create_cq_line < create_sq_line))
((create_sq_line < set_db_line))
((set_db_line < enable_line))
