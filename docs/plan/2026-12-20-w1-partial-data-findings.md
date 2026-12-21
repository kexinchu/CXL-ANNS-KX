# PARTIAL Data-Location Findings (executed 2026-12-20, read-only)

Search coverage: CXL-ANNS-KX/results/ (full), paper/evidence/*.csv, .worktrees/eval-t2i-20261204/experiments/{t2i_1m_campaign,t2i_campaign,eval,motivation}, cxlanns-independent-arm-task63-*/ (v1–v9), CXL-ANNS-KX-t1-oracle, CaL-ANNS-KX, amem_prefetcher (incl. results-Mar5.tar.xz), docs/. No fabrication; verdicts below.

## V4 — Hit-ratio axis 13.3%→98.7% (§6.5, device cache 256 MiB→1 GiB, T2I-1M, K=8, 4+4 threads): **NOT FOUND as a stored aggregate**
- The runs that produced it are FOUND and hash-verified: `analysis/data-inventory-20261207/formal-runs-80.csv` and `condition-summary-16.csv` carry the F1/F3b flash-c256 / flash-c1g campaigns (config fields match the paper exactly: host_budget_bytes=2147483648 = H=2 GiB, cxl budgets 268435456/1073741824, concurrency_k=8, cores [4..11], 4 search + 4 copy threads, 5 repeats, per-run SHA256 receipts). The per-query journals behind them are decomposed and verified in `analysis/two-evidence-20261206/README.md` (30,000 queries, stage sums == response time, receipt hashes checked).
- But no CSV/JSON in this coverage stores a backend hit-ratio column or the 13.3/98.7 values (nearest hits were coincidental digits, e.g., HNSW calibration recall 0.9873; the task63-v8 "98.7/13.3" matches are gem5 stats noise — task63 is the gem5 CXL-ANNS reproduction, not this study).
- **Action:** derive the two hit ratios from the F3b journals' backend hit counters (file work, no new run), or add hit-ratio columns to E1/E3 outputs. Until then the paper may keep citing the numbers only with the full config citation (as planned in W-16) plus, preferably, the traced stage-share alternative below.
- **Traced alternative that IS verified:** the same README's stage table gives commitment→readiness shares 23.301 ms (87.6% of 26.605 ms) at 256 MiB vs 1.831 ms (22.0% of 8.322 ms) at 1 GiB — citable today if the paper wants a fully-traced form of the same point.

**Discrepancy to reconcile before camera-ready:** the paper's stage figure says totals 26.6 → 8.0 ms and the commitment-to-readiness interval 23.3 → 1.7 ms; the traced journal decomposition says 26.605 → 8.322 ms and 23.301 → 1.831 ms. 26.6 and 23.3 match exactly; 8.0-vs-8.322 and 1.7-vs-1.831 differ — likely interval grouping or an earlier decomposition. Reconcile the grouping (or restate the paper numbers to the traced ones) before citing.

## V5 — Host-cap contention sweep (§6.5: 466→666 QPS, P99 50.5→33.5 ms, T2I-10M, T=8, cache 1→8 GiB): **FOUND**
- `paper/evidence/evaluation.csv` rows 77–80: `t2i10m,q4_cache,flashanns,cold,extent,L=400,threads=8,cache_gib=1/2/4/8` → QPS medians **466.13 / 537.19 / 595.54 / 666.12**, P99 medians **50.53 / 38.76 / 34.85 / 33.49**, recall 0.9293, with run_ids `t2i10m-q4_cache-L400-r0..r4-cold-flashanns-C{1,2,4,8}G-4ad7-c3ef`. Exact match to the paper (my earlier "not located" pass had not searched paper/evidence). Config metadata matches §6.5's stated sweep; citable as-is.

## V6 — Resident CPU+CXL study (§6.2 Table 4): **FOUND**
- `analysis/data-inventory-20261207/condition-summary-16.csv` + `formal-runs-80.csv` (eval-t2i-20261204 worktree):
  - `F3b,native-c1g,8,5,full_service,H=2147483648,C=1073741824`: QPS median **4,040.86** (Table 4: 4,041 ✓), P99 **5.007 ms** (5.01 ✓), recall **0.95032** (0.9503 ✓) — the Resident row.
  - `F3b,flash-c1g`: **987.48 QPS / 15.71 ms** (987 / 15.7 ✓); `F3b,flash-c256`: **301.56 QPS / 54.40 ms** (302 / 54.4 ✓); `F1,C,k8`: 300.31 / 54.93 (the near-duplicate C-config row).
  - Config metadata all match the paper's stated study (H=2 GiB, C 256 MiB/1 GiB, K=8, 4+4 threads, 5 repeats). Table 4 citable as-is. (The `F3a` rows 805–841 QPS are the separate single-thread CXL-ANNS software-mechanism study, not Table 4.)

## Window check — QD 0.98 / 4.1× campaign: **VERIFIED (512 MiB)**
- `results/motivation/c3_io_concurrency/README.md`: "raw/20260907_215508/ — T2I-10M PQ-64, beam 400, seed 42, nq=500, **512 MiB host window (this host cannot MAP_SHARED 2 GiB)**", QPS 81.8→336.2 (= 4.11×), QD_eff 0.98→3.79; QDsat from fio 4K randread io_uring qd=128, 8 jobs. Cite the window as 512 MiB.

## Side notes
- `results-Mar5.tar.xz` = amem_prefetcher GUPS prefetcher logs (different project) — irrelevant to CommitANN; do not cite.
- `oracle_eval/` and `snapshots/` do not exist at the repo root paths listed in the task (not present); `oracle_host_dram` lives under `results/eval/oracle_host_dram/` (already the source of the 1,054-QPS oracle point).
- Bottom line: **V5 and V6 upgrade to VERIFIED — §6.5's cache sweep and §6.2's Table 4 are citable as-is. V4 remains PARTIAL (runs verified, aggregate not stored) with two concrete closure paths: derive from F3b journals, or cite the traced stage-share form; plus one stage-number reconciliation (8.0/1.7 vs traced 8.322/1.831).**
