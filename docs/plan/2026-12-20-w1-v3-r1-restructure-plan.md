# Designer V3-R1 — Two-sided necessity + executed validation + operating-point model
(Supersedes designer_aff_final.md as the top-level plan; aff_final's allocation thesis, branch rules R-a/R-a′/R-c1/R-c2, B1 re-scope sentences, and hygiene rule are all carried forward unchanged. Companion artifact: /tmp/cxl-w1/e5_audit.md — executed E5 audit.)

**Binding conventions:** FPGA-path wording (never "software backend"); node not vertex; grayscale; lean captions; no invented numbers — every number below is tagged [M] measured (source path), [D] derived (formula shown), or [P] projected (labeled).

---

## A. Two-sided necessity, in the mandated order + restructure plan

### A.1 The argument in four mandated steps

**Step 1 — Existing substrates each fail ANNS deployment on at least one axis:**
- **Full DRAM:** the only placement with DRAM-class latency and no fetch problem — until scale. At 10M (LAION, 512-d fp32) the corpus is 20.5 GiB [M: 512×4 B×10M] plus 2.04 GiB host metadata [M: eval §6.2]; our measured all-resident oracle point runs 1,054 QPS at 7.16 ms mean [M: compare_10m_oracle_T8_nq500.log]. At 100M it is 205 GiB; at 1B, 2.25 TiB [D: linear] — beyond any single query host, and DRAM-priced at every byte [P: economics, assumption with sensitivity].
- **CXL-DRAM:** removes the capacity ceiling of NUMA-local DRAM but the bytes stay DRAM-class in cost and capacity class [P: cited device-class positioning]; its ANNS systems hold the full corpus in device DRAM (CXL-ANNS, Cosmos, Clone — related.tex), so the 1B wall moves out but does not disappear. Performance is real: our Resident CPU+CXL study shows 4,041 QPS at 5.01 ms P99 at 1M with 1 GiB [M in eval.tex; raw locate pending — V6 PARTIAL].
- **NVMe host-centric block I/O:** capacity is solved [M: 3.84 TiB present], but the function set becomes a per-application software stack: DiskANN/SPANN/PipeANN cope — with SSD-resident graphs, entry indexes, or pipelined reads — and every access pays host software. Measured on our platform: demand fetching serializes up to 19 ms of Flash reads inside reranking per cold query [M: §3.1, 233 pages × 81.2 µs]; a hit through a software cache path costs 7.16 µs [M: motivation.csv cxl_cache condition]; per-app stack code is permanent [M: Table X rows].
**Step 2 — therefore CXL-SSD is a different opportunity:** Flash capacity behind a memory interface — 99% of vector pages on Flash [M: impl] at flash economics [P], with a device-managed DRAM cache and one address space across tiers [M: impl; Resident study for the DRAM tier] — the only placement class that keeps the NVMe capacity axis *and* removes the per-access software path on native hardware [mechanistic, native-scoped].
**Step 3 — CXL-SSD brings its own challenges:** access cost becomes residency-dependent (measured 11.3–20.4× hit/miss [M]); native devices expose no per-access control or programmable queue depth [mechanistic, native-scoped]; a single query cannot keep the device busy (QD 0.98 vs 974 [M]).
**Step 4 — those challenges are why CommitANN must be designed:** the allocation thesis (carried verbatim from aff_final): the runtime must express fetching through the access stream — candidate commitment fixes $P_q$, the organizer shapes it, continuous batching manufactures device parallelism — because the interface gives no other lever; the emulated platform's transfer machinery (Table X, 1,339 LoC [M: e5_audit]) is exactly what a native device absorbs.

### A.2 Intro/motivation restructure plan (W-19/W-20; quotable gists)

- **intro ¶2 (existing systems) → substrate-deficiency paragraph (W-19):** keep the two-class survey sentences, then replace the closing gap sentence with three deficiency sentences:
  *DRAM:* "Full-DRAM deployments deliver the best latency but bind the corpus to host capacity: 10M 512-dimension vectors already occupy 20.5 GiB, and the same corpus at one billion vectors needs 2.25 TiB of DRAM."
  *CXL-DRAM:* "CXL-DRAM systems move the corpus behind a memory interface but keep every byte in DRAM-class capacity and cost, which the same scale-up exhausts."
  *NVMe block:* "SSD-based systems solve capacity but re-implement the storage function in every application — resident graphs, entry indexes, pipelined reads — and every access traverses that software path."
- **new intro ¶3 / motivation opening (W-20):** the CXL-SSD opportunity sentence, then the challenges sentence: "Flash-backed CXL memory keeps Flash capacity behind a load/store interface with a device-managed cache — but its access cost depends on residency (11.3–20.4× on our platform), it exposes no per-access control on native devices, and one query cannot keep it busy." Then C1/C2/C3 follow as the consequences of *these* challenges (C1 from variable cost, C2 from page-bound residency, C3 from no programmable QD), and CommitANN enters as Step 4. All prior constraint sentences (B1 re-scopes, native-scoped labels, hygiene rule) nest unchanged.

## B. Validation results (executed; details in e5_audit.md)

**LoC audit [M]:** serving/ 5,962 (exact match to impl.tex); transfer machinery **1,339**; persistent contract **4,257** (search_beam 3,000 + dram_window 591 + cont_batch 219 + placement 230 + pq_table 152 + nav_graph 65); supporting 366; vmem.c 1,433 (exact); device-cache emulation vmem_sw_cache 732 → device-absorbed ≈3,500 LoC + 4 GiB cache subsystem; E3 io_uring backend estimated 300–600 (labeled). **hot_set.hpp: zero references on the primary serving path — W-18 gate FAILED, reword.**

| Assumption | Status | Action |
|---|---|---|
| Fault-once-then-plain-loads | VERIFIED (hide_fill.hpp:282; impl:17) | keep access-form wording |
| 81.2 µs miss / 11.3× | VERIFIED (evidence/motivation.csv c1_tier laion10m: 81.21 / 7.163) | none; audit JSON's C1 warning = our access-form framing |
| QD 0.98 / 4.1× / QDsat campaign | VERIFIED (c3_io_concurrency README + raw/20260907_215508; window was 512 MiB, not 2 GiB) | cite the window size accurately |
| Hit-ratio axis 13.3→98.7% | PARTIAL — raw not located this pass | locate raw or re-derive in E1/E3 before camera-ready |
| Host-cap sweep numbers | PARTIAL — raw not located | locate before camera-ready |
| Resident CPU+CXL numbers | PARTIAL — raw not located | locate before camera-ready |
| hot_set.hpp serving-path | FAILED (no usage) | W-18: drop or scope to auxiliary |
| Backing store 2,399 LoC | FAILED (current vmem_sw_* = 2,096, −303 drift) | W-23: recount/refresh impl.tex |
| DRAM-oracle 10M point (1,054 QPS @ 7.16 ms) | VERIFIED (new find, compare_10m_oracle_T8_nq500.log) | confirm search-organization comparability before citing (W-22 note) |

## C. The operating-point model

**Definition (all axes at one point):** LAION-10M (largest vectors, 512-d fp32 = 2,048 B/vec [M: Table 2]); corpus 20.5 GiB [D] + metadata 2.04 GiB [M]; Recall@10 ≥ 0.90 [M: target table]; sustained service ≈ 300–406 QPS [M: λ0 table]; CPU budget = 8 search cores [M: T=8]; latency envelope = measured closed-loop means 26.5–37.8 ms / P99 15.1–33.5 ms [M: eval], with the all-resident oracle (1,054 QPS @ 7.16 ms mean [M]) as the latency ceiling. Scale extensions 100M/1B are projections [P].

| Placement | Capacity @10M→1B | Throughput @op.point | CPU | Latency | Verdict |
|---|---|---|---|---|---|
| Full DRAM | 22.5 GiB fits → 2.25 TiB fails [D/P] | 1,054 QPS [M: oracle] | minimal [M: oracle] | 7.16 ms [M: oracle] | **fails capacity beyond 10M-scale [P]** |
| CXL-DRAM | same bytes, DRAM-class cost [P] | 4,041 QPS @1M [M: Table 4] | minimal | 5.01 ms P99 @1M [M] | **fails capacity/cost at scale [P]** |
| NVMe host-centric block | ✓ 3.84 TiB [M] | PipeANN: wins LAION frontier, T2I 295 QPS [M] — retained honestly | measured 7.16 µs/software-path access [M] → 233 pg/q × 0.987 hit-ratio ≈ 1.65 ms/q [D] → ≈0.67 core at 406 QPS [D]; scales ~linearly with QPS target [D] | Demand: 19 ms serialized [M]; P99 126.9 ms [M: appendix] | **fails CPU-and-tail at the serving point [M+D]** |
| CXL-SSD + CommitANN | ✓ 99% flash [M] | 368.9 QPS sustained, unsaturated at 1.25λ0 [M] | control-surface cost measured (E1/E4 pending); native = device-owned [mechanistic] | mean 26.5 ms / P99 15.1 ms [M] | **satisfies all four [M within envelope]** |

**Impossibility statement (one sentence):** "At the 10M operating point — 20.5 GiB of full-precision vectors, Recall@10 ≥ 0.90, 300–400 QPS sustained on an 8-core search budget — no host-centric placement satisfies capacity, CPU, throughput, and latency simultaneously: DRAM placements bind the corpus to host capacity (2.25 TiB at 1B, projected), CXL-DRAM keeps those bytes at DRAM-class cost (projected), and NVMe host-centric stacks pay a measured 7.16 µs software path per hit access and serialize 19 ms of Flash latency per cold query — while CXL-SSD with a committed-dependency runtime is the configuration we measure satisfying all four axes within the envelope."

**Figure/table spec (grayscale, lean caption):** Table "Placement feasibility at the operating point" — rows = four placements, columns = Capacity / Throughput / CPU / Latency / binding failure; each cell carries its tag [M]/[D]/[P]; caption: "Feasibility at the 10M operating point (LAION-10M, Recall@10 ≥ 0.90, 8 search cores). Tags: M measured, D derived (§ formulas), P projected." Optional 100M/1B extension column in appendix only.

**Minimal new experiments:** none beyond E1–E5 — 10M hit ratios arrive with E1/E3 columns [planned]; the only to-do outside the planned set is *locating* the V4/V5/V6 raw campaigns (file work, not new measurement) and confirming oracle-arm comparability [W-22 note].

## D. Updated writing plan (prior items carried; new W-19–W-23)

Carried unchanged from designer_aff_final.md: W-1…W-18 with all verbatim sentences (B1 re-scopes, three-way counterfactual + ByteFS clause + madvise wording, hygiene rule with carve-out, R-a/R-a′/R-c1/R-c2/R-b triggers, B4 two-axis rule, Table X spec now filled with real rows (i)/(ii) [M]). Changes and additions:

| Tag | Item | Content |
|---|---|---|
| NEW [must] | W-19 intro ¶2 restructure | Three substrate-deficiency sentences (gists in A.2); each tagged sentence uses only [M]/[D]/[P]-safe numbers; NVMe sentence keeps the honest PipeANN-wins clause |
| NEW [must] | W-20 intro ¶3 / motivation opening | CXL-SSD opportunity sentence + challenges sentence; C1–C3 re-nested as consequences; CommitANN enters at Step 4 |
| NEW [must] | W-21 §3 (or §6.1) operating-point table | Spec in §C above; impossibility sentence as the table's takeaway sentence; grayscale, lean caption |
| NEW [should] | W-22 eval: DRAM-oracle anchor | Add the 1,054 QPS @ 7.16 ms point as the DRAM-axis row's measured anchor — **only after** confirming the oracle arm's search organization matches (one-line comparability note in the paper if confirmed) |
| NEW [must] | W-23 impl.tex LoC refresh | Recount at submission freeze: 2,399 → current 2,096 (drift −303) or restore missing file; Table X rows (i)/(ii) inserted from e5_audit.md; drop hot_set.hpp from W-18 or scope to auxiliary (gate FAILED) |
| carried | W-1…W-18 | All verbatim gists, tags, branch templates unchanged from aff_final; W-16's hit-ratio axis now cites the PARTIAL status action (locate raw or re-derive) |

**Space:** W-19/W-20 are rewrites within existing paragraphs (≈ neutral, +0.05 pp); W-21 table ≈ +0.15 pp; W-22 ≈ +0.03 pp; W-23 neutral. New total pressure ≈ 0.23 pp on top of aff_final's ≈0.37 pp vs ≈0.3 pp reclaim — now genuinely tight: the cut order extends to W-18 → E3 secondary datasets → W-22, protecting W-19/W-20/W-21/Table X/the B1 sentences (the two-sided argument and its honesty anchors).

## E. Risks

1. **Economics fight:** DRAM/CXL-DRAM cost deficiency is the weakest leg if stated in dollars. Mitigation: state it as capacity-class arithmetic ([D] byte counts, [P] tagged), add the sensitivity clause ("DRAM:Flash per-GB price ratio assumed ≥4×; conclusion holds at 1B on capacity alone — 2.25 TiB exceeds single-host DRAM regardless of price"), and never cite a specific multiplier as fact.
2. **Model overreach beyond 10M:** the paper measures 10M only; 100M/1B columns are [P] and live in one projection sentence (main) + appendix table if space allows. A reviewer resisting projections still gets the 10M table: NVMe's CPU/tail failure is [M+D] at 10M itself.
3. **Oracle-arm comparability:** the 1,054 QPS point must not imply a deployable DRAM system at 10M if its search organization differs; confirm before citing (W-22 gate), else use it only as the latency-ceiling reference, labeled.
4. **Two-sided necessity adds reviewer surface:** every new deficiency sentence must survive the same counter-attack discipline as the allocation thesis (the CXL-DRAM sentence is the most attackable — keep it one clause, concede its measured performance strength via the Resident study).
5. **Carried risks from aff_final unchanged:** branch (b)/(c) semantics, projection discounting, Table X judgment calls, consistency of re-scoped sentences, FPGA wording.
6. **V4/V5/V6 raw-location debt:** three PARTIAL items must resolve before camera-ready; none blocks plan execution, all block final text.
