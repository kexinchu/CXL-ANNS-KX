# Host-DRAM Oracle, 2026-09-07

Same `--oracle-dram --image FILE` path as `compare_10m_oracle_T*_nq500.log`.
PQ-64, seed 42, eval-worktree `search_beam` (`--metric`).

## Conflict with the 2026-09-04 table

T2I-10M, L=400, nq=500, same image `serving_t2i_10m/diskann_t2i_10m.bin`:

| T | 2026-09-04 QPS | this run QPS | recall | timed `nvme_read_B` |
|--:|---------------:|-------------:|-------:|--------------------:|
| 1 | 137.34 | 38.33 | 0.920 | 6.3 GiB |
| 8 | 1054.51 | 105.60 | 0.920 | 10.8 GiB |
| 16 | 1889.00 | 393.21 | 0.920 | 6.7 GiB |

Search is unchanged (same `dist=3430946`, recall 0.920). Throughput is not a DRAM oracle:
the 19.07 GiB packed image plus 1.2 GiB graph cannot stay resident on this 30 GiB host
while `llama-server` holds ~9.6 GiB RSS. The 2026-09-04 logs had `nvme_read_B=0`.

L=400 T=8 was measured twice more in the L-sweep (316 QPS, then the first 106 QPS):
QPS is unstable because it tracks page-cache residency, not compute.

## Other datasets

- YFCC-10M L=400 T=8 nq=500: recall 0.9908, 85.5 QPS, 13.8 GiB NAND. Same paging.
- LAION-10M packed image is 39 GiB. Skipped: cannot reside in 30 GiB host DRAM.

Do not put these QPS numbers on a paper frontier in place of PipeANN or the Sep-4 Oracle table.
Re-run after the 397B llama-server is stopped if a true host-DRAM Oracle is required.
