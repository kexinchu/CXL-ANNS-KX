# E5 Code-Architecture Audit (executed 2026-12-20) — real numbers, documented judgment

## Method
`wc -l` over `serving/*.hpp`, `serving/search_beam.cpp`, `mem2nvme/host/*.c`. Classification by file role, read from file headers/structure; every judgment call listed below. Total cross-checked against impl.tex claims.

## Headline: totals reconcile exactly
- `serving/` = **5,962 LoC** — matches impl.tex "5,962 lines of C++17" **exactly** (2,962 headers + 3,000 `search_beam.cpp`).
- Kernel module `mem2nvme/host/vmem.c` = **1,433 LoC** — matches impl.tex "kernel module adds 1,433 lines" **exactly**.
- Backing store: impl.tex says **2,399**; current `vmem_sw_main.c` 903 + `vmem_sw_cache.c` 732 + `vmem_sw_io.c` 461 = **2,096** → **drift −303 vs impl.tex**. → Rewording/refresh item W-23 (recount at submission freeze or update the number).

## Table X rows (i)/(ii) — the split (judgment per file)

**Row (i): Transfer machinery — exists only because the emulated device lacks a native memory-semantic miss path**
| File | LoC | Role | Judgment note |
|---|---|---|---|
| hide_fill.hpp | 671 | Fill SSD pages into the host window off the score path; batch formation (pages/dests/frames), completion flags | header: "Fill SSD pages into DramWindow off the scoring path. Score only after install." |
| prefetch.hpp | 202 | Early-fetch policy variants P0–P3 moving vector pages ("Prefetch neighbor vector pages into the CXL-DRAM window") | machinery (page-movement policy; also implements the Early-fetching baseline) |
| promote_pipe.hpp | 187 | Bounded promote pipeline: workers copy vmem → host DRAM staging | header confirms |
| vmem_prefetch.hpp | 126 | Batched ioctl submission (VMEM_IOC_PREFETCH_BATCH / READ_BATCH / READ_CACHED), `hit[]` flags | the control-surface client |
| page_copy_pool.hpp | 131 | "Persistent workers for CXL-SSD (vmem) → host page copies", per-page ready flags | header confirms |
| score_cache.hpp | 22 | Hit/miss partition by vmem software-cache flag; "hits score from the ioctl bounce" | |
| **Row (i) total** | **1,339** | | |

**Row (ii): Persistent contract — required on any substrate (the paper's design)**
| File | LoC | Role | Judgment note |
|---|---|---|---|
| search_beam.cpp | 3,000 | Search kernels: traversal, candidate selection, reranking | the core contribution |
| dram_window.hpp | 591 | Host reranking window: residency, replacement, `reserve_fill`/`commit_fill`, readiness | implements Eq. (1) $P_q\subseteq\mathcal{R}_H$ (design §4.5) — required by the contract on any substrate; its fill coupling shares machinery — counted here, disclosed |
| cont_batch.hpp | 219 | "Cross-query interleave… Keep T queries in flight" — Continuous Batching | |
| placement.hpp | 230 | Co-accessed vector placement (layout format + packer) | |
| pq_table.hpp | 152 | PQ-64 codes (DiskANN/PipeANN FixedChunk) | |
| nav_graph.hpp | 65 | Vamana graph structure | |
| **Row (ii) total** | **4,257** | | |

**Supporting/instrumentation (neither row; disclosed):** metrics.hpp 253 + inflight_trace.hpp 62 + hot_set.hpp 51 = **366**. Sum check: 1,339 + 4,257 + 366 = 5,962 ✓.

**Device-side emulation (would be the device's on native hardware):** vmem.c 1,433 (control path of the emulated device) + vmem_sw_cache.c 732 (the software device-DRAM cache inside the backing store) ≈ **2,165 LoC**, plus row (i)'s 1,339 exists to drive it. Machine-absorbed quantity on a native device ≈ row (i) + these ≈ **3,500 LoC + the 4 GiB cache subsystem**; the contract's 4,257 persists.
**Row (iii) (E3 io_uring backend, minimal page store implementing the same contract):** not yet built; estimate **300–600 LoC** (label estimate until E3 lands).

## hot_set.hpp verdict (A4 gate)
`grep -rn "HotSet\|hot_set"` across search_beam.cpp, dram_window.hpp, hide_fill.hpp: **zero references** — it is NOT on the primary serving path. It is a real frequency/aging tracker (`aging_period`, per-query counters), but the W-18 gate **fails**: do not cite it as serving-path software-cache-burden evidence; cite only as "auxiliary policy code" or drop. `hotsets.txt` remains dead (other project's GUPS microbenchmarks).

## Assumption-validation table (for designer_v3_r1 §B)
| # | Assumption | Status | Source |
|---|---|---|---|
| V1 | Fault-once-then-plain-loads (mmap surface) | **VERIFIED** (access-form only) | hide_fill.hpp:282 comment; impl.tex:17 "the only path that triggers page faults" |
| V2 | Miss latency 81.2 µs; 11.3× asymmetry (LAION) | **VERIFIED** | paper/evidence/motivation.csv: c1_tier laion10m flash latency_us_mean_median = 81.21; cxl_cache = 7.163 → ratio 11.34; audit JSON warning confirms "cxl_cache = software VMEM cache hit with a page fault, not physical CXL DRAM" (supports access-form framing; mot-cliff caption concession correct) |
| V3 | QD_eff 0.98; 4.1× from 1→8 queries; QDsat fio | **VERIFIED** (QDsat 974 value in paper; campaign raw present) | results/motivation/c3_io_concurrency/README.md + raw/20260907_215508 (81.8→336.2 QPS = 4.11×; QD 0.98→3.79); note: run used 512 MiB window ("this host cannot MAP_SHARED 2 GiB") — cite window size accurately |
| V4 | Hit-ratio axis 13.3%→98.7% (§6.5) | **PARTIAL** | number exists only in eval.tex within this pass's coverage; raw campaign not located (the giga plan doc is future work, not source) → locate raw or re-derive in E1/E3 before camera-ready |
| V5 | Host-cap contention sweep (466→666 QPS; 50.5→33.5 ms) | **PARTIAL** | paper numbers; per-point raw logs not located this pass → locate before camera-ready |
| V6 | Resident CPU+CXL (4,041 QPS; 5.01 ms; 4.15×) | **PARTIAL** | same status as V5 |
| V7 | hot_set.hpp on primary serving path | **FAILED** (gate) | zero usage references → reword W-18 |
| V8 | Backing store 2,399 LoC | **FAILED** (drift) | current vmem_sw_* = 2,096 → W-23 recount/refresh |
| V9 | serving/ 5,962; vmem.c 1,433 | **VERIFIED** (exact) | wc -l |
| V10 | DRAM-placement performance point at 10M | **VERIFIED** (new find) | results/paper_figs/compare_10m_oracle_T8_nq500.log: 1,054.51 QPS, mean 7.156 ms, Recall@10 0.92, T=8, 500 queries — the all-pages-resident oracle arm; confirm comparability of search organization before citing in the paper |
