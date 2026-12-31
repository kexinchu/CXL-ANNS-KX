#include <assert.h>
#include <stddef.h>
#include <sys/ioctl.h>

#include "shell.h"

int main(void)
{
	_Static_assert(sizeof(struct vmem_info) == 40, "vmem_info ABI changed");
	_Static_assert(sizeof(struct vmem_prefetch_cfg) == 8,
		       "prefetch cfg ABI changed");
	_Static_assert(sizeof(struct vmem_prefetch_hint) == 16,
		       "prefetch hint ABI changed");
	_Static_assert(_IOC_NR(VMEM_IOC_HPS_SUBMIT) == 1, "old ioctl moved");
	_Static_assert(_IOC_NR(VMEM_IOC_GET_INFO) == 2, "old ioctl moved");
	_Static_assert(_IOC_NR(VMEM_IOC_SET_PREFETCH) == 3, "old ioctl moved");
	_Static_assert(_IOC_NR(VMEM_IOC_GET_PREFETCH) == 4, "old ioctl moved");
	_Static_assert(_IOC_NR(VMEM_IOC_PREFETCH_HINT) == 5, "old ioctl moved");
	_Static_assert(_IOC_NR(VMEM_IOC_GET_LAYOUT) == 6, "layout ioctl wrong");
	_Static_assert(_IOC_NR(VMEM_IOC_FLUSH) == 7, "flush ioctl wrong");
	_Static_assert(_IOC_NR(VMEM_IOC_PREFETCH_LOGICAL) == 8,
		       "logical prefetch ioctl wrong");
	_Static_assert(sizeof(struct vmem_layout_info) == 72,
		       "layout ABI size wrong");
	_Static_assert(sizeof(struct vmem_logical_range) == 16,
		       "logical range ABI size wrong");
	assert(VMEM_MODE_SOFTWARE == 3);
	return 0;
}
