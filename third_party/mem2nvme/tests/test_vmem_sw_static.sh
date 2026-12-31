#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
makefile="$repo_root/host/Makefile"
main="$repo_root/host/vmem_sw_main.c"
io="$repo_root/host/vmem_sw_io.c"
cache="$repo_root/host/vmem_sw_cache.c"
fault_live="$repo_root/tests/test_vmem_sw_fault_live.sh"

grep -q 'VMEM_SW_ONLY' "$makefile"
grep -q 'VMEM_SW_TESTING' "$makefile"
grep -Eq '^vmem_sw-y[[:space:]]*:=[[:space:]].*vmem_sw_main\.o' "$makefile"
grep -q 'vmem_sw_io.o' "$makefile"
grep -q 'vmem_sw_cache.o' "$makefile"
test -f "$main"
test -f "$io"
test -f "$cache"
! grep -R -E 'shell_driver_|HPS_PAGE_|pci_resource_|vmf_insert_pfn' \
	"$main" "$io" "$cache"
grep -q 'MODULE_DESCRIPTION("software-striped fault-driven vmem")' "$main"
grep -q 'bdev_file_open_by_path' "$io"
grep -q 'BLK_OPEN_READ | BLK_OPEN_WRITE | BLK_OPEN_EXCL' "$io"
grep -q 'bdev_is_partition' "$io"
grep -q 'dev_is_pci' "$io"
grep -q 'pci_get_domain_bus_and_slot' "$io"
grep -q 'expected_size != detected_size' "$io"
grep -q 'backing PCI BDF mismatch' "$io"
grep -q 'backing capacity mismatch' "$io"
grep -q 'check_mul_overflow' "$main"
grep -q 'check_add_overflow' "$main"
grep -q 'full_stripes.*ram_stripes' "$main"
grep -q 'bio_alloc(backing->bdev, 1' "$io"
grep -q 'bio_add_page' "$io"
grep -q 'submit_bio_wait' "$io"
grep -q 'bio_put' "$io"
grep -q 'blkdev_issue_flush' "$io"
grep -q 'length > dev->layout.ssd_size - offset' "$io"
grep -q 'alloc_chrdev_region' "$main"
grep -q 'class_create(VMEM_SW_NAME)' "$main"
grep -q 'device_create' "$main"
grep -q 'VM_MIXEDMAP' "$cache"
grep -q 'VM_DONTEXPAND' "$cache"
grep -q 'VM_DONTDUMP' "$cache"
grep -q 'vmf_insert_page' "$cache"
grep -q 'xa_cmpxchg' "$cache"
grep -q '__GFP_ZERO' "$cache"
grep -q 'VM_MAYWRITE' "$cache"
grep -q 'try_module_get' "$cache"
grep -q 'module_put' "$cache"
grep -q '\.llseek = noop_llseek' "$main"
! grep -q 'no device registered' "$main"
grep -q 'struct vmem_sw_cache_entry' "$repo_root/host/vmem_sw_internal.h"
grep -q 'xa_load(&dev->ssd_pages' "$cache"
grep -q 'list_move_tail' "$cache"
grep -q 'vmem_sw_page_io(dev, entry->page' "$cache"
grep -q 'VMEM_SW_TIER_SSD' "$cache"
grep -q 'unmap_mapping_range' "$cache"

# READ_BATCH destinations are user mappings.  Never fault them while holding
# cache_lock: another thread can hold mmap_lock while waiting on the cache.
assert_copy_after_cache_unlock() {
	local fn="$1" body unlock_line copy_line
	body="$(sed -n "/^int ${fn}(/,/^}/p" "$cache")"
	unlock_line="$(grep -n 'mutex_unlock(&dev->cache_lock)' <<<"$body" | head -1 | cut -d: -f1)"
	copy_line="$(grep -n 'copy_to_user' <<<"$body" | head -1 | cut -d: -f1)"
	[[ -n "$unlock_line" && -n "$copy_line" && "$unlock_line" -lt "$copy_line" ]]
}
assert_copy_after_cache_unlock vmem_sw_read_batch
assert_copy_after_cache_unlock vmem_sw_read_cached

grep -q 'entry->dirty = true' "$cache"
grep -Eq 'vm_flags[[:space:]]*&[[:space:]]*VM_MAYWRITE' "$cache"
! grep -Eq 'vm_flags[[:space:]]*&[[:space:]]*VM_WRITE.*entry->dirty' "$cache"
grep -q 'atomic64_add(PAGE_SIZE, &dev->dirty_bytes)' "$cache"
grep -q 'vmem_sw_record_alloc_error' "$cache"
grep -q 'SSD writeback failed at offset %llu: %d' "$cache"
grep -q 'vmem_sw_test_fail_read' "$io"
grep -q 'vmem_sw_test_fail_write' "$io"
grep -q 'vmem_sw_test_fail_flush' "$io"
grep -q 'vmem_sw_page_io(dev, entry->page' "$cache"
grep -q 'vmem_sw_issue_flush' "$cache"
grep -q 'case VMEM_IOC_FLUSH' "$main"
grep -q '\.fsync = vmem_sw_fsync' "$main"
grep -q 'case VMEM_IOC_GET_LAYOUT' "$main"
grep -q 'case VMEM_IOC_PREFETCH_HINT' "$main"
grep -q 'case VMEM_IOC_PREFETCH_LOGICAL' "$main"
grep -q 'case VMEM_IOC_HPS_SUBMIT' "$main"
grep -q 'return -EOPNOTSUPP' "$main"
[[ "$(grep -c 'parsed > 2' "$main")" -ge 2 ]]
grep -q 'expected_serial=' "$fault_live"
grep -q '/sys/class/nvme/$nvme_ctrl/serial' "$fault_live"
grep -q '/sys/class/block/${nvme_ctrl}n1/device' "$fault_live"
grep -q '/sys/class/block/${nvme_ctrl}n1/holders' "$fault_live"
grep -q 'findmnt -rn -S "$namespace"' "$fault_live"
grep -q 'wipefs -n "$namespace"' "$fault_live"
grep -q 'read_attr nvme_dev' "$repo_root/tests/test_vmem_sw_userspace_live.sh"
grep -q '/sys/class/block/nvme3n1/device' \
	"$repo_root/tests/test_vmem_sw_userspace_live.sh"
for attr in size backend ram_size ssd_size stripe_size cache_limit \
	cache_used dirty_bytes nvme_dev target_bdf ram_allocated faults \
	evictions read_ios write_ios io_errors; do
	grep -q "dev_attr_${attr}" "$main"
done

module="$repo_root/host/vmem_sw.ko"
if [[ -f "$module" ]]; then
	depends="$(modinfo -F depends "$module")"
	! grep -Eq '(^|,)(mem2nvme|nvmex|vmem)(,|$)' <<<"$depends"
	! nm -u "$module" | grep -E 'shell_driver_|mem2nvme|nvmex'
fi
