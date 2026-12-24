# Figure 6 label correction

Figure 6 is the closed-loop frontier: throughput and mean latency versus Recall@10.
The paper-facing phrase "local NVMe" was a labeling error and is removed from the manuscript, scripts, and paper-facing filenames.
The manuscript sentences were rewritten before this note was created; this note is the backfilled record of that change, per the user's instruction to drop the note-first gate from the plan.

Device recorded by the frozen campaigns:
- Figure 6 sweeps: "Xeon 6710E，Lexar ARES 4 TB，ext4" (`/root/chukexin/CommitANN-figure6-nvme/README.md`, 配置和适用范围, first bullet). The same receipt states the ratios must not be attributed to a single mechanism or to the FPGA access path.
- Demand remeasure: "Demand 于 2026-12-23 UTC 在本机 Lexar ARES 4 TB SSD 上补测" (`/root/chukexin/CommitANN-figure6-demand/README.md`, 数据来源, second bullet).

The manuscript therefore keeps the one factual device sentence "the same index on one Lexar ARES 4 TB SSD" and does not attribute the frontier to the FPGA path.

Frozen raw directories are unchanged:
- /root/chukexin/CommitANN-figure6-nvme
- /root/chukexin/CommitANN-figure6-demand

Paper-facing names after cleanup:
- evidence/frontier-closed.csv
- evidence/frontier-closed-runs.csv
- evidence/frontier-closed-demand-reads.csv
- evidence/frontier-closed-single-width.csv
- evidence/load-openloop.csv
- figs/frontier-closed-{t2i,yfcc,laion}-{throughput,latency}.pdf

Pre-rename SHA-256 (bytes unchanged by the rename):
```
b7a1893cfee23d01d3e1df0c827230fdc86be19cd3b77f6150f952394480a280  frontier-nvme.csv
d5501a32a6a7e6c5527c82f42eb72e6b4e61cc2215a58b93a12d6f4895c9e28a  frontier-nvme-runs.csv
f95368772fe655b549d0002700e5242266e8ec45335ccd6611ad964b070832f6  frontier-nvme-demand-reads.csv
3ff10b6d5e3ed6c7311bc63c2eb340a326d3091cb8ea057dc9f2fbb5049c8c67  frontier-nvme-single-width.csv
f5f34e63afc872cff24dcffa973d2b9ba68c571ed30d40353321a84281ebe1e7  load-nvme.csv
```
