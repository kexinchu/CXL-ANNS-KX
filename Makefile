# Public artifact build. The manuscript stays in the local paper/ tree.
CXX ?= g++
CXXFLAGS ?= -O3 -mavx2 -mfma -std=c++17 -pthread
ROOT := $(abspath .)

.PHONY: all search_beam tests figures driver clean help

all: search_beam

search_beam: serving/search_beam.cpp
	$(CXX) $(CXXFLAGS) -I$(ROOT) $< -o serving/search_beam -lnuma

tests:
	$(MAKE) -C serving/tests test

driver:
	$(MAKE) -C /lib/modules/$(shell uname -r)/build M=$(ROOT)/third_party/mem2nvme/host VMEM_SW_ONLY=1 modules

figures:
	OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 MKL_NUM_THREADS=1 python3 scripts/plot/plot_frontier.py
	OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 MKL_NUM_THREADS=1 python3 scripts/plot/plot_candidate.py
	OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 MKL_NUM_THREADS=1 python3 scripts/plot/plot_load.py
	OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 MKL_NUM_THREADS=1 python3 scripts/plot/plot_t2i1m_evidence.py

clean:
	rm -f serving/search_beam
	$(MAKE) -C serving/tests clean
	rm -rf figures/*.pdf figures/*.png figures/t2i1m

help:
	@echo "Targets:"
	@echo "  make              Build serving/search_beam"
	@echo "  make tests        Run serving unit tests"
	@echo "  make driver       Build third_party/mem2nvme/host/vmem_sw.ko"
	@echo "  make figures      Render paper figures from data/*.csv"
	@echo "  make clean        Remove rebuilt binaries and generated figures"
