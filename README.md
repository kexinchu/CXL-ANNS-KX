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
