# CXL-ANNS-KX

Artifact repository for graph ANNS over Flash-backed CXL memory.

The manuscript itself is not included. This tree contains the runtime,
evaluation harness, third-party drivers and baselines, and the frozen summary
CSVs used to redraw the paper figures.

## Layout

```
serving/                 C++17 search runtime
experiments/             Evaluation and motivation harness
motivation_exps/         Userspace motivation probes
tools/                   Index packing and experiment scripts
patches/                 DiskANN --no_pq_nav patch
data/                    Frozen summary CSVs
scripts/plot/            Figure renderers that read data/
third_party/PipeANN      PipeANN baseline (submodule)
third_party/mem2nvme     Paper dual-SSD /dev/vmem0 driver snapshot
```

## Third-party code

Clone with the PipeANN submodule:

```bash
git clone --recurse-submodules <this-repo>
# or, after a plain clone:
git submodule update --init --recursive
```

| Component | Source | Pin |
|---|---|---|
| PipeANN | https://github.com/thustorage/PipeANN.git | `2ec84fe20c37dc3cc236b66f7eba31c0cc80bf1e` |
| mem2nvme | vendored paper snapshot in `third_party/mem2nvme` | dual-SSD `vmem_sw` used by the evaluation |

`third_party/PipeANN` is the unmodified upstream pin used as the paper
baseline (native block I/O). `third_party/mem2nvme` is the dual-SSD driver
tree required by `experiments/eval/flashanns/live-contract.json`
(`backing_count: 2`, `nvme_devs`, `target_bdfs`). The public GitHub `main`
of mem2nvme is single-disk and cannot load that contract.

Build the software backend with the kernel headers for the running kernel:

```bash
make driver
sudo insmod third_party/mem2nvme/host/vmem_sw.ko \
  nvme_devs="$CXL_ANNS_NVME0,$CXL_ANNS_NVME1" \
  target_bdfs="$CXL_ANNS_BDF0,$CXL_ANNS_BDF1" \
  expected_ssd_sizes_bytes=1920383410176,1920383410176 \
  ram_size_gib=28 cache_size_gib=4 stripe_size_mib=2
```

This repository does not set a top-level open-source license.
`vmem_sw` sources carry `SPDX-License-Identifier: GPL-2.0`. PipeANN keeps
its upstream Apache-2.0 license.

## Machine and device IDs

Dataset paths use `CXL_ANNS_DATA` (default `datasets/`). NVMe devices, PCI
BDFs, serials, and the PipeANN disk use the same override style. Defaults
match the original evaluation host and live in `tools/cxl_anns_hw.sh` and
the `${VAR:-default}` placeholders in the evaluation JSON files.

```bash
export CXL_ANNS_DATA=/path/to/cxl-anns-data
export CXL_ANNS_NVME0=/dev/disk/by-id/nvme-...
export CXL_ANNS_NVME1=/dev/disk/by-id/nvme-...
export CXL_ANNS_BDF0=0000:d8:00.0
export CXL_ANNS_BDF1=0000:d9:00.0
export CXL_ANNS_PIPEANN_DEV=/dev/disk/by-id/nvme-...
```

## Build

```bash
make
make tests
```

`serving/search_beam` is the runtime binary. Unit tests live in `serving/tests`.

## Datasets

The 10M-vector corpora and built indexes are not stored here.

- YFCC-10M: [Big ANN Benchmarks YFCC](https://dl.fbaipublicfiles.com/billion-scale-ann-benchmarks/yfcc100M/base.10M.u8bin)
- T2I-10M and LAION-10M: obtain the public sources used by the evaluation
  harness, then place the built artifacts under the data root.

`experiments/eval/flashanns/datasets.json`, the experiment scripts, and the
motivation probes use `CXL_ANNS_DATA` for every dataset and index path. The
default root is `datasets/` in this repository. Override it for another host:

```bash
export CXL_ANNS_DATA=/path/to/cxl-anns-data
```

## Figures

Redraw figures from the frozen CSVs. This does not need the CXL device:

```bash
make figures
```

Outputs go to `figures/`.

## DiskANN no-PQ navigation patch

```bash
cd DiskANN_cpp
git apply /path/to/patches/diskann-no-pq-nav/diskann-no-pq-nav.patch
```

## What this repository does not contain

- Manuscript sources and PDFs
- Internal research notes
- Raw per-run logs and worktrees
- Multi-hundred-GB dataset and index blobs
