# Designer V3-R2 — post-review fixes (supersedes designer_v3_r1.md where they differ; all other content of v3_r1 and designer_aff_final.md carries unchanged)

## (i) Point-by-point responses

**B-v3-1 (NVMe row fails against the paper's own best-config numbers): ACCEPT.** The reviewer is right: on LAION-10M at λ0=406.01, PipeANN tracks all offered rates through 1.25λ0 with median P99 < 7 ms [M: eval.tex open-loop] — so "no host-centric placement satisfies… simultaneously" is false at 10M-LAION as written, and quoting Demand's 19 ms/P99 126.9 ms as the NVMe verdict was a straw-man row. Fix applied in full: per-dataset, best-config verdicts (PipeANN-class, polled io_uring — never Demand); the LAION baseline-favoring result enters the table verbatim; Demand's numbers survive only as the labeled unmanaged-endpoint illustration; the takeaway sentence becomes the named-axis binding form; the sensitivity sentence and the tested-target range (0.25–1.25λ0) are added; the claim is scoped to "our tested operating points" — never a universal theorem.

**B-v3-2 (0.98 scoping re-broken): ACCEPT.** The exact failure mode rounds 1–2 closed, reintroduced by my own Step-3/W-20 text. Fixed with the mandated clause verbatim in both places (see (iii)).

**A-v3-1: ACCEPT.** Table X caption gains the dram_window disclosure footnote (text in (iv)).
**A-v3-2: ACCEPT.** "Beyond any single query host" → "exceeds the DRAM capacity of typical serving hosts" in A.1 and W-19; the ≥4× price clause stays quarantined as assumption-with-sensitivity; the 1B conclusion rides on capacity alone.
**A-v3-3: ACCEPT.** W-21/Table X declared last-to-cut; backup reclaim named now: **move fig:eval-physical (three-panel I/O-effects figure, §6.3) to the appendix** (≈0.25 pp; its in-text numbers already bound the claims). Full cut order in (iv).
**A-v3-4: ACCEPT.** Row (iii) 300–600 LoC stays labeled estimate until E3 lands.
**A-v3-5: ACCEPT.** W-22 fallback discipline kept: if oracle comparability fails, the 1,054 QPS point appears only as the labeled latency ceiling.
**A-v3 note (hot_set → vmem_sw_cache): ACCEPT.** W-18's exhibit swaps to `vmem_sw_cache.c` 732 LoC [M] — the emulated device-DRAM cache inside the backing store, unambiguously on the serving path; `hot_set.hpp` stays cancelled (no serving-path references), `hotsets.txt` stays dead.

## (ii) Rebuilt operating-point table spec + rewritten takeaway + sensitivity

**Table "Placement feasibility at our tested operating points"** — rows = four placements; columns = Capacity / Throughput / CPU / Latency / Binding axis; dataset-specific cells where the verdict differs. Every cell tagged [M]/[D]/[P].

| Placement | Capacity | Throughput (best config) | CPU | Latency (best config) | Binding axis |
|---|---|---|---|---|---|
| Full DRAM | 22.5 GiB @10M [D] fits; 2.25 TiB @1B [D] exceeds typical serving hosts [P] | 1,054 QPS @10M [M: oracle, comparability-gated] | minimal [M] | 7.16 ms [M: oracle] | **corpus-to-host capacity at scale [P]** — QPS-independent |
| CXL-DRAM | DRAM-class bytes at DRAM-class cost [P] | 4,041 QPS @1M, 1 GiB [M: Table 4] | minimal | 5.01 ms P99 @1M [M] | **same capacity class at DRAM-class cost [P]** — QPS-independent |
| NVMe host-centric block (best config = PipeANN-class, polled) | ✓ 3.84 TiB [M] | **T2I: saturates at 295.0 QPS < 369 target at 1.25λ0 [M]; LAION: tracks all offered rates through 1.25λ0, median P99 < 7 ms [M] — meets the target, reported as measured** | every access pays the software path: 7.16 µs/hit [M] → 233 pg/q × 0.987 ≈ 1.65 ms/q [D] → ≈0.67 core at 406 QPS [D], ~linear in target [D]; permanent per-application stack (Table X [M]) | LAION P99 < 7 ms [M]; unmanaged endpoint (Demand): 19 ms serialized, P99 126.9 ms [M, illustration only] | **per-access tax + permanent code everywhere [M+D]; additionally T2I saturation below the higher target [M]** |
| CXL-SSD + CommitANN | ✓ 99% flash [M] | 368.9 QPS sustained, unsaturated at 1.25λ0 (T2I) [M] | control-surface cost measured in E1/E4 (pending); native: device-owned [mechanistic, labeled] | mean 26.5 ms / P99 15.1 ms [M] | satisfies all four within the tested envelope [M] |

**Rewritten takeaway sentence (replaces the impossibility sentence, verbatim):**

> "Across our tested operating points — 10M-scale corpora, per-dataset Recall@10 targets, offered load swept 0.25–1.25λ0 on an 8-core search budget — every host-centric placement binds on a named axis: full-DRAM binds corpus-to-host capacity at scale (20.5 GiB at 10M rising to 2.25 TiB at 1B, beyond typical serving hosts — projected), CXL-DRAM binds the same capacity class at DRAM-class cost (projected), and NVMe host-centric stacks bind on the permanent per-access software tax — a measured 7.16 µs per hit, scaling approximately linearly with the service target — plus a permanent per-application stack, and saturate below the higher T2I target (295 vs 369 QPS at 1.25λ0); on LAION the best block-I/O configuration meets the target, and we report that: its binding constraints are the tax and the code, not throughput. CXL-SSD with a committed-dependency runtime is the placement we measure satisfying capacity, throughput, and latency within the envelope, with its CPU axis resting on the device-owned function set native hardware provides."

**Sensitivity sentence (verbatim):**

> "The capacity and cost bindings are independent of the throughput and core budget; the NVMe per-access tax scales approximately linearly with the target throughput and is the price of the placement at any target; the T2I ceiling (295 QPS) is a property of the placement, not the offered load, and binds every tested target above it — including the 1.25λ0 point; conclusions are scoped to these tested operating points, not stated as a universal theorem."

**Figure spec change:** caption becomes "Feasibility at our tested operating points (10M-scale, per-dataset recall targets, 8 search cores, offered load 0.25–1.25λ0). Best-config baselines; tags M measured / D derived / P projected." Grayscale, lean caption, per convention.

## (iii) Corrected Step-3 and W-20 gist (scoped 0.98, verbatim)

**Step 3 challenges sentence (A.1):** "Flash-backed CXL-SSD brings its own challenges: access cost depends on residency (11.3–20.4× [M]); native devices expose no per-access control or programmable queue depth [mechanistic, native-scoped]; and under demand fetching, a single query cannot keep the device busy (QD 0.98 vs 974 [M]; committed-path QD in §6.x per E2)."

**W-20 gist (motivation opening):** "…it exposes no per-access control on native devices, and under demand fetching a single query cannot keep it busy (QD 0.98 vs 974 [M]; committed-path QD in §6.x per E2)." C1–C3 nesting unchanged; the committed-path clause keeps the ≥10× E2 decision rule intact.

## (iv) Plan delta (changes only; all other W-items carry per aff_final + v3_r1)

| Tag | Item | Change |
|---|---|---|
| REWORD | W-19 (intro ¶2 deficiency sentences) | NVMe sentence gains the LAION-favoring clause: "…and its best configuration meets the LAION target, paying a software path on every access"; DRAM sentence: "exceeds the DRAM capacity of typical serving hosts" (A-v3-2) |
| RESCOPE | W-20 (motivation opening) | scoped 0.98 clause verbatim (iii) |
| REBUILD | W-21 operating-point table | per-dataset best-config spec + verbatim cells in (ii); takeaway + sensitivity sentences verbatim; claim scoped to tested operating points |
| SWAP | W-18 exhibit | `hot_set.hpp` (cancelled) → `vmem_sw_cache.c` 732 LoC [M], the emulated device-DRAM cache on the serving path; wording: "the emulated device cache is 732 lines of kernel-side cache policy standing in for device DRAM" |
| REWORD | W-22 | unchanged fallback: oracle point = labeled latency ceiling if comparability fails (A-v3-5 kept) |
| REWORD | W-23 | add: recount at submission freeze, investigating restore-vs-refactor first (−303 may be accidental deletion); re-verify 5,962 and 1,433 in the same pass |
| REWORD | W-17 / Table X caption | footnote: "dram_window's fill machinery shares row-(i) code — counted in row (ii), disclosed" (A-v3-1); row (iii) labeled estimate (A-v3-4) |
| CARRY | W-1…W-17 others, branch rules, B1 sentences, hygiene rule, E1–E5 | unchanged |

**Space budget + declared cut order:** net position ≈ +0.3 pp over the ≈0.3 pp reclaim (W-13). Cut order, executed strictly in this sequence: (1) W-18 shrink to the vmem_sw_cache exhibit (one sentence); (2) E3 secondary datasets → appendix; (3) W-22 → latency-ceiling-only sentence if comparability fails; (4) **named backup reclaim: fig:eval-physical (three panels, §6.3) → appendix** (≈0.25 pp; in-text numbers already bound the claims); (5) W-21/Table X are **last-to-cut** — declared now; if even the backup cannot fund them, W-16's tension sentence is trimmed before W-21 loses a column, and the round's value collapses only if W-21 itself is cut, which the order makes last.

## (v) What changed vs v3_r1

1. NVMe row rebuilt: per-dataset best-config verdicts; Demand demoted to labeled illustration; LAION baseline-favoring result in the table verbatim.
2. Impossibility sentence replaced by the named-axis binding sentence, scoped to tested operating points; sensitivity sentence added (0.25–1.25λ0 range stated).
3. 0.98 re-scoped with the committed-path clause in Step 3 and W-20 (B-v3-2).
4. W-18 exhibit swapped: hot_set.hpp (cancelled) → vmem_sw_cache.c 732 LoC [M].
5. Table X caption gains the dram_window disclosure footnote; row (iii) stays estimate.
6. "Beyond any single query host" → "exceeds the DRAM capacity of typical serving hosts".
7. W-21/Table X declared last-to-cut; named backup reclaim: fig:eval-physical → appendix; extended cut order written.
8. W-23 gains restore-vs-refactor instruction; all branch rules, B1 sentences, hygiene rule, E1–E5 carried unchanged.

## Delta v3-r2→final
Single change per reviewer confirmation: the sensitivity sentence's T2I clause — formerly "the T2I saturation persists across the entire tested 0.25–1.25λ0 range" (falsifiable: PipeANN tracks the low rates; the ceiling binds only targets above it) — is replaced verbatim with the reviewer-supplied text: "the T2I ceiling (295 QPS) is a property of the placement, not the offered load, and binds every tested target above it — including the 1.25λ0 point." No other content touched.

---

## Execution addendum (2026-12-20, post-plan audit results — supersedes affected items)

- **W-23 RESOLVED (was: recount + restore-vs-refactor).** The −303 "drift" was an e5_audit scoping miss (3 header files excluded: backing.h 131 + internal.h 102 + layout.h 70). Recount with e5_audit rules: impl.tex 5,962 (serving/) / 1,433 (vmem.c) / 2,399 (backing store = 2,096 .c + 303 .h) are ALL EXACT. Git history: no deletion commits (creation 4284e3e; growth 60e4365 +859/−55); working tree has uncommitted changes (5 files, +158/−13, incl. vmem_sw_cache.c 651→732). No RESTORE-CANDIDATE. Residual action: commit the mem2nvme worktree before freeze, then re-run the recount so published numbers match the committed artifact (keeps W-18's 732 LoC exhibit consistent). Supersedes e5_audit V8: FAILED → VERIFIED.
- **V5 H-cap sweep: FOUND, citable as-is.** paper/evidence/evaluation.csv L77–80: t2i10m q4_cache cache_gib=1/2/4/8 → QPS 466.13/537.19/595.54/666.12, P99 50.53→33.49 ms, run IDs C{1,2,4,8}G.
- **V6 Resident CPU+CXL study: FOUND, citable as-is.** eval-t2i-20261204 worktree: condition-summary-16.csv + formal-runs-80.csv; F3b native-c1g = 4,040.86 QPS / 5.007 ms / 0.95032 (= Table 4's 4,041/5.01/0.9503); flash-c1g 987.48/15.71; flash-c256 301.56/54.40; config fields match (H=2 GiB, C 256 MiB/1 GiB, K=8, 4+4 threads, 5 repeats). (task63 dir = gem5 CXL-ANNS reproduction, unrelated.)
- **V4 hit-ratio axis: NOT FOUND as stored aggregates → new [must] item W-24.** F1/F3b runs are hash-receipted but no CSV stores a hit-ratio column. Closure paths: (a) derive from F3b journal hit counters, or (b) cite the traced phase-share form (87.6%→22.0%). GATING INCONSISTENCY (must reconcile before citing either form): paper phase numbers 8.0/1.7 ms vs traced log decomposition 8.322/1.831 ms (26.6/23.3 match).
- **QD 0.98/4.1× campaign window: VERIFIED 512 MiB** ("this host cannot MAP_SHARED 2 GiB") — cite 512 MiB.
- results-Mar5.tar.xz = GUPS logs, different project — irrelevant (hotsets.txt dead end confirmed again).
- **Platform readiness:** experiment host ≠ this machine (no PCI 0000:15:00.0 FPGA, no 0000:d8:00.0 CD8P here). serving/search_beam binary built. E1/E2 run on the experiment host (env_fpga_cxl.sh). OPEN DECISION: E1 backend = FPGA path (matches impl.tex wording) vs vmem_sw software proxy (restore_vmem_sw.sh; "NOT FPGA BAR / vmem.ko") — wording-sensitive, needs owner decision before running E1.
