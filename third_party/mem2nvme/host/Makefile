# SPDX-License-Identifier: GPL-2.0

ccflags-y				+= -I$(src)
ifeq ($(VMEM_SW_TESTING),1)
ccflags-y				+= -DVMEM_SW_TESTING
endif
vmem_sw-y				:= vmem_sw_main.o vmem_sw_io.o \
					   vmem_sw_cache.o

ifeq ($(VMEM_SW_ONLY),1)
obj-m					+= vmem_sw.o
else ifeq ($(VMEM_ONLY),1)
obj-m					+= mem2nvme.o vmem.o
else
obj-m					+= nvmex.o mem2nvme.o vmem.o vmem_sw.o
nvmex-y				+= pci.o nvmex_targets.o
endif
