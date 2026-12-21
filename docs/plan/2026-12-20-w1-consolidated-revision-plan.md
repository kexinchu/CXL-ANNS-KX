# CommitANN W1 Consolidated Revision Plan (single execution authority)

Consolidates: designer_aff_final.md (allocation thesis, branch rules), designer_v3_r1.md (two-sided restructure W-19/W-20, operating-point model), designer_v3_r2.md (rebuilt feasibility table, takeaway + sensitivity sentences, cut order), and the 2026-12-20 execution addendum (W-23 resolved, V5/V6 found, V4 → W-24). Where documents disagree, the latest verdict wins. **Plan-then-edit: no paper file is touched until this plan is confirmed; every edit then ships as an original/new text pair.**

---

## 1. Binding conventions (checked on every item, per academic-writing + project rules)

1. **Claim hygiene (W-11, amended A2).** No sentence attributes measured emulated-platform performance to the interface (the interface is never the subject of a performance verb). Labeled native-scoped mechanistic claims are permitted, each carrying its scope marker ("on a native Flash-backed CXL device", "class property", "mechanistic, labeled"). Speedups are attributed to fetching/scheduling organization.
2. **Platform wording.** "FPGA path" / "FPGA-emulated Flash-backed CXL device" / "emulated device". Never "software backend". Backend choice for E1 runs is an open owner decision and does not change paper wording (impl.tex stays the FPGA path).
3. **Terminology — one term per concept (binding):** node (never vertex); fetch organizer; Continuous Batching; Flash-backed CXL memory; Flash-backed CXL device; device class; native device; emulated device; device DRAM cache; Host DRAM; page-requirement contract; required set $P_q$; Recall@10; 4 KiB; λ₀; M/D/P tags.
4. **No defensive sentences; no foregrounded weaknesses (shared workflow).** Every concession is a positive, quantified scope statement, never an apology. Canonical forms already converged: "on LAION the best block-I/O configuration meets the target, and we report that: its binding constraints are the tax and the code, not throughput." / "The prototype exploits none of the class's device-side features because the emulated device provides none; the transfer machinery exists precisely because the device cannot yet own it." Drafting must not introduce "we concede / unfortunately / it is worth noting that" forms.
5. **No explanatory parentheses in prose.** Table/figure references and citations stay; justificatory asides in parentheses are rewritten as sentences. M/D/P tags live in captions and table legends, not as prose asides.
6. **No AI-flavor register.** No promotional adjectives, formulaic transitions (Moreover/Furthermore chains), inflated novelty, or repetitive summary sentences. Scan list at §7; the register list in the style reference governs — do not invent additional bans.
7. **Numbers: one basis, one form (consistency pass found two defects — fix during drafting):**
   - **Corpus basis.** 20.5 GiB (vectors only) vs 22.5 GiB (vectors + 2.0 GiB host metadata) are both in circulation; the 1B figure 2.25 TiB includes metadata. Fix: state the basis once ("20.5 GiB of vectors plus 2.0 GiB of host metadata at 10M") and use 22.5 GiB / 2.25 TiB as the paired pair, or 20.5 / 2.05 — pick one basis (recommend corpus+metadata: 22.5 GiB → 2.25 TiB) and apply everywhere (W-19 sentence, W-21 table, takeaway sentence).
   - **Decimal vs binary capacity.** Devices are 1.92 TB (decimal, per impl.tex); "3.84 TiB" in the feasibility row is wrong unit. Use 3.84 TB (and 1.92 TB) consistently.
8. **Figures.** Grayscale only; lean captions; \Description{} blocks preserved; any new figure follows the same conventions.
9. **LaTeX safety.** No compilation claims; verify builds locally before reporting done; preserve macros (e.g., \sys).

## 2. Evidence ledger (number → source; nothing ships untraced)

| Number | Source | Status |
|---|---|---|
| 81.2 µs miss / 7.163 µs hit / 11.3–20.4× | paper/evidence/motivation.csv (c1_tier, laion10m: 81.21/7.163) | traced |
| QD 0.98 vs 974; 4.1× concurrency; window **512 MiB** | results/motivation/c3_io_concurrency README + raw/20260907_215508 | traced; cite 512 MiB |
| Fault-once-then-plain-loads | serving/hide_fill.hpp:282 | verified (access-form wording only) |
| H-cap sweep 1/2/4/8 GiB → 466.13/537.19/595.54/666.12 QPS, P99 50.53→33.49 | paper/evidence/evaluation.csv L77–80 (C{1,2,4,8}G) | found; citable as-is |
| Resident study 4,041/5.01/0.9503; 987.48/15.71; 301.56/54.40 | eval-t2i-20261204 worktree: condition-summary-16.csv + formal-runs-80.csv (F3b native-c1g etc.) | found; citable as-is |
| Hit-ratio axis 13.3→98.7% (256 MiB→1 GiB, T2I-1M, K=8) | **no stored aggregate** → W-24: derive from F3b journal hit counters, or cite traced phase-share form 87.6→22.0% | **GATED** |
| Phase numbers 8.0/1.7 ms (paper) vs 8.322/1.831 ms (traced logs); 26.6/23.3 match | partial_data_findings.md | **GATED — reconcile before citing either form** |
| DRAM oracle 1,054 QPS @ 7.16 ms | compare_10m_oracle_T8_nq500.log | traced; comparability-gated (W-22) |
| LoC 5,962 / 1,433 / 2,399 (= 2,096 .c + 303 .h) | w23_recount.md; impl.tex confirmed exact | resolved; re-verify at freeze after committing mem2nvme worktree |
| Transfer machinery 1,339 / contract 4,257 / supporting 366; vmem_sw_cache 732 | e5_audit.md | traced |
| Feasibility numbers (295.0 vs 369; λ0=406.01; 368.9 QPS; P99 15.1/33.5; 233 pages; 0.987) | eval.tex + traced CSVs (reviewer-verified) | traced |

## 3. Section-by-section plan (paper order; [must]/[should] per prior verdicts)

### 3.1 main.tex — Abstract  [W-1, must]
- Append the scoped class sentence after the memory-interface sentence: "On a native Flash-backed CXL device, which exposes no block I/O interface, the fetch policy can only be expressed through the access pattern itself; our FPGA-emulated device additionally exposes a batched control surface, and both surfaces are evaluated."
- Add the two-sided opening when restructuring §1 lands (abstract mirrors intro ¶2/¶3: one deficiency clause per placement, then the opportunity clause). Keep the abstract's speedup attribution to fetching/scheduling organization.
- Insert exactly one branch sentence per W-14 (R-a / R-a′ / R-c1 / R-c2; branch (c): none). No untriggered templates, no placeholders at submission.

### 3.2 intro.tex ¶2 — Substrate deficiencies  [W-19, must]
Keep the two-class survey sentences (DiskANN/SPANN/Starling/PipeANN; CXL-ANNS/Cosmos/Clone), then replace the closing gap sentence with three deficiency sentences (basis-corrected numbers; tags live in §6 text, not prose):
- DRAM: "Full-DRAM deployments deliver the best latency but bind the corpus to host capacity: 10M 512-dimension vectors already occupy 22.5 GiB including host metadata, and the same corpus at one billion vectors needs 2.25 TiB — beyond the DRAM capacity of typical serving hosts."
- CXL-DRAM: "CXL-DRAM systems move the corpus behind a memory interface but keep every byte in DRAM-class capacity and cost, which the same scale-up exhausts." (One clause; concede measured strength via the Resident study in §6.2.)
- NVMe block: "SSD-based systems solve capacity but re-implement the storage function in every application — resident graphs, entry indexes, pipelined reads — and every access traverses that software path; the best of them meets the LAION target we test, paying this path on every access." (Honest LAION clause per B-v3-1.)

### 3.3 intro.tex ¶3/¶4 — Opportunity, challenges, commitment  [W-20 + W-3, must]
- ¶3 (after fig_intro_position): the opportunity sentence then the challenges sentence: "Flash-backed CXL memory keeps Flash capacity behind a load/store interface with a device-managed cache — but its access cost depends on residency (11.3–20.4× on our platform), it exposes no per-access control on native devices, and under demand fetching one query cannot keep it busy (QD 0.98 vs 974; committed-path queue depth in §6.x)."
- ¶4: key-observation sentence gains the conditional concurrency clause: "because a committed query's outstanding reads are bounded, independent queries must supply the concurrency" — no starvation claim beyond E2.
- Contributions: align bullet 1 with the two-sided structure (add placement-feasibility characterization at the tested operating points); bullets 2–3 unchanged. **[needs confirmation — light-touch drafting]**
- fig_intro_position: verify the figure shows the same placement classes the new ¶2 names; if it shows two classes only, extend or annotate in grayscale. **[consistency check, decide at drafting]**

### 3.4 background.tex §2.2  [W-4, must]
- Keep "the memory interface alone does not determine access cost" honesty; extend with the native-scoped no-control sentence: "the runtime cannot set queue depth, attach priority, or direct device parallelism; outstanding misses are the only concurrency it generates," plus the madvise contrast: "host-kernel stacks offer per-page advice (madvise) without admission or readiness semantics" (or per-page advice without admission or readiness semantics — pick one form, use everywhere).
- Insert the B1 re-scope verbatim: "Our prototype exploits none of the class's device-side features because the emulated device provides none; the transfer machinery of Table X exists precisely because the device cannot yet own it — on a native Flash-backed CXL device that subsystem moves into the device."

### 3.5 motivation.tex  [W-20/W-16/W-5/W-21, must]
- Opening (§3.0 before Measurement Setup): one short paragraph = opportunity + challenges (mirrors intro ¶3; no re-survey). C1–C3 boxes stay; re-nest explicitly as consequences: C1 from variable cost, C2 from page-bound residency, C3 from no programmable queue depth.
- §3.1/§3.2: unchanged except number-basis and window fixes (512 MiB).
- §3.3 (C3): "the demand-fetching policy sustains 0.98…" + committed-path QD forward-ref per E2; ≥10× decision rule governs the framing at run time.
- New access-profile paragraph (W-16, after §3.1 or folded into it): asymmetry (81.2 µs / 11.3–20.4×, traced) + hit-ratio axis **[GATED by W-24 — draft with a placeholder note, fill only after derivation/reconciliation]** + three-way placement + ByteFS clause ("computational-storage designs move cache capacity toward the device but keep per-access request cycles on the host — an intermediate placement, not the boundary") + kernel-page-cache concession ("shared and managed once, which we state plainly") + tension sentence ("the allocation argument is clearest at hit-dominance while CommitANN's fetch contribution is largest at miss-dominance; the allocation argument spans the axis — both block placements tax every fetch").
- New subsection (W-21) "Placement feasibility at our tested operating points": the rebuilt per-dataset best-config table (v3_r2 §ii verbatim cells), takeaway sentence, sensitivity sentence. **Placement decision: end of Motivation (forward-refs to §6) or eval §6.1 — recommend Motivation-end so the substrate story closes before §4; confirm.** Grayscale, lean caption: "Feasibility at our tested operating points (10M-scale, per-dataset recall targets, 8 search cores, offered load 0.25–1.25λ0). Best-config baselines; tags M measured / D derived / P projected."

### 3.6 design.tex §4.1  [W-6, must]
- New "Interface contract" paragraph: page identifiers + bounded batch requests + readiness condition (Eq. 1); "equally implementable over a block-I/O backend (§6.x), so the fetching and scheduling organization does not depend on CXL"; the B1 re-scope sentence (design-loc variant): "The prototype's transfer machinery exists because the emulated device cannot own it; the page-requirement contract is the part of CommitANN that any substrate needs, and it is the part no kernel policy provides."

### 3.7 impl.tex  [W-7 + W-17/W-23, must]
- "Device access path" rewrite (dual-surface ownership): "The emulated device exposes two surfaces over the same address space: a batched control surface (VMEM_IOC_READ_BATCH with admission permits), which makes device parallelism measurable and admission enforceable, and the memory-semantic surface (the mapped region), whose page faults fetch exactly the pages the access stream touches — the surface a native CXL.mem device presents. We evaluate both surfaces (§6.x)." No claim that ioctl is faster.
- **LoC numbers: no change** — 5,962 / 1,433 / 2,399 confirmed exact (w23_recount.md). Fix only the "2399" formatting to match the paper's thousands-separator convention (2{,}399) if that convention is used elsewhere. At freeze: commit the mem2nvme worktree, re-run the recount, keep W-18's 732-LoC exhibit consistent with the committed tree.
- Table X (impl or appendix per space; v3_r2 spec): rows (i) transfer machinery 1,339 / (ii) persistent contract 4,257 / (iii) E3 io_uring backend (estimate 300–600, labeled); delta = device-absorbed quantity; E4 µs/page anchor column; caption footnote: "dram_window's fill machinery shares row-(i) code — counted in row (ii), disclosed"; "the machinery rows exist only because the emulated device lacks a native memory-semantic miss path; on a native device this subsystem is the device's."

### 3.8 eval.tex  [W-8 + W-22 + W-24 gate, must]
- New subsection "Placement of the Storage Function: Cost and Code": E1 table (QPS, P99, CPU s/query, µs/page, hit ratio per surface; T2I primary, LAION secondary), E3 table (with copies/syscalls/DMA decomposition + backend LoC row), E2 sentence (committed-path QD K=1/8/16); the B4 hit-ratio-weighted aggregate row; branch outcome stated in text via the triggered template only.
- Oracle anchor (W-22): 1,054 QPS @ 7.16 ms appears only after the one-line comparability note (oracle arm's search organization matches); else latency-ceiling-only, labeled.
- Number hygiene in existing eval text: λ0=406.01 open-loop LAION claims stay as verified; window 512 MiB; **do not cite the 13.3→98.7% axis or the 8.0/1.7 ms phase numbers until W-24 reconciliation lands** (8.322/1.831 from traced logs; 26.6/23.3 already match).

### 3.9 related.tex  [W-9, should]
- Far-memory ¶: "CommitANN is the runtime layer for devices that present Flash as memory; it does not compete with the device designs it builds on," contrasting fault/hotness inference (and per-page advice without admission/readiness semantics). ByteFS-class named as the intermediate placement.

### 3.10 discussion.tex  [W-10 + W-18, must]
- ¶1: "Both access surfaces are measured on the emulated device; native Flash-backed CXL.mem devices, direct CXL-DRAM reranking, and larger-scale indexes remain future work" — identical wording to the cover letter (W-12).
- Cache-burden exhibit (W-18): "the emulated device cache is 732 lines of kernel-side cache policy standing in for device DRAM" (vmem_sw_cache.c; hot_set.hpp stays cancelled; hotsets.txt never cited).

### 3.11 appendix.tex  [W-13/W-15, must]
- Delete the duplicated fig:eval-robustness block and the author-facing Fill-in Checklist. Reconcile the 11-page vs 12-page limit comments (appendix line 2 vs main.tex line 2). Overflow home for E3 sweep and the optional 100M/1B projection table.

### 3.12 Cover letter (osdi27-paper1113 prior-submission info)  [W-12, must]
- Items 4/6 extend with E1/E2/E3 and the same scoping sentences as W-10, plus the affirmative framing and the standing D5 concession; the B1 re-scope letter-variant: "The prototype exploits none of the class's device-side features because the emulated device provides none; on a native device that machinery is the device's."

## 4. Branch templates (W-14; insert exactly one per trigger; never an untriggered template)
Verbatim texts in designer_aff_final.md §4 / designer_v3_r2.md §ii: R-a, R-a′ (branch a), R-c1 (noise), R-c2 (axes-disagree) (branch b), R-b (E1 mmap-slow). Branch (c): no abstract sentence; the concession plan (2026-12-20-w1-cxl-necessity-defusal-plan.md) reinstates verbatim. B4 rule: C_arm (hit-ratio-weighted per-page cost) AND primary end-to-end point must agree for (a).

## 5. Experiment & gate status

| Item | Status | Gate |
|---|---|---|
| E5 code audit | DONE (1,339/4,257/366; vmem_sw_cache 732; dram_window disclosed) | none |
| W-23 LoC | RESOLVED — impl.tex exact; no restore | freeze-time: commit worktree, recount |
| V5 H-cap; V6 Resident | FOUND — citable as-is | none |
| V4 hit-ratio axis | NOT FOUND → W-24 [must]: derive from F3b journal counters or cite phase-share form (87.6→22.0) | **gates W-16 axis + §6.x hit-ratio columns** |
| Phase numbers | 8.0/1.7 vs 8.322/1.831 discrepancy | **gates all phase-number citations** |
| E1 access-surface A/B | scripts + binary ready on the experiment host | **backend decision: FPGA path (paper wording) vs vmem_sw proxy — owner call** |
| E2 committed-path QD | instrumentation ready on the experiment host | same host/backend decision |
| E3 io_uring backend | dev task (module + recall-identical validation) | pre-registered B4 branches; runs before any CXL-scoped claim ships |
| Oracle comparability | log traced | W-22 note before citing 1,054 QPS |

## 6. Space budget & cut order (declared)
Net ≈ +0.3 pp over the ≈0.3 pp reclaim (W-13). Cut strictly in order: (1) W-18 to one sentence; (2) E3 secondary datasets → appendix; (3) W-22 to latency-ceiling-only; (4) fig:eval-physical → appendix (≈0.25 pp, named backup); (5) W-21/Table X last-to-cut; W-16's tension sentence trims before W-21 loses a column.

## 7. Consistency & style pass (run on the full diff after drafting; fix before review pass)
1. grep vertex → must be zero (node). 2. grep "software backend" → zero. 3. Hygiene: no sentence with Flash-backed CXL/interface as subject of a performance verb; native scope markers present at every mechanistic claim. 4. Defensive-sentence scan ("we concede|unfortunately|worth noting") → rewrite as positive scoped facts. 5. Explanatory parentheses in prose → rewrite; caption tags exempt. 6. Register scan for promotional adjectives and formulaic transitions (Moreover/Furthermore chains, inflated novelty, repeated summary sentences). 7. Number form: 4 KiB, λ0, Recall@10, thousands separators, 1.92 TB/3.84 TB (decimal), 22.5 GiB/2.25 TiB basis fixed, 512 MiB, M/D/P tags only in captions/legends. 8. Cross-document scoping identity: abstract = intro = §2.2 = §4.1 = Limitations = cover letter. 9. Figure/caption/text alignment (fig_intro_position classes; Table X caption footnote; W-21 caption tags). 10. Reviewer pass per academic-writing (sentence walk + figure-only + skim + term + number reads) before any delivery.

## 8. Execution order (after plan confirmation)
1. Draft original/new pairs: batch A = §3.2–3.5 (intro/motivation, the two-sided restructure); batch B = §3.4/3.6/3.7 (B1 sentences, contract, impl); batch C = §3.8–3.12 (eval/related/discussion/appendix/letter). Each batch: user reviews diff → apply.
2. W-24 derivation + phase-number reconciliation (from F3b journal) — before batch C's hit-ratio text is filled.
3. E1/E2 on the experiment host after the backend decision; E3 development; W-14 template insertion per outcome.
4. Freeze: commit mem2nvme worktree → recount → final consistency pass → reviewer-style self-check.
