# W2 (novelty) revision plan — re-derived on the current paper, 2026-12-21

Base: HEAD fe1bde0 + applied batches A/B/C (two-sided necessity structure, FPGA voice). GPT's prior plan (W2-reassessment-and-writing-plan.md, written against the discarded 6551a88 rewrite) is the input; this plan re-grounds it. Nothing applied until confirmed; application then proceeds in two mini-batches (text pairs, then gated evidence).

## 1. Diagnosis against the CURRENT version

W2 threat: the runtime's mechanisms read as incremental over known systems — Zoom scores vectors as they arrive; DiskANN 0.7.0's optional reorder path waits for requested vectors before scoring; TriVS/DistVS integrate reading with cross-query work; Orca batches across stages; PipeANN pipelines I/O. "Wait-for-all-then-score" alone is not novel, and the current draft never acknowledges these precedents, never poses the crisp two-decision question (when reads start × when scoring may resume), and never shows that its comparison arms genuinely differ (dispatch counts, first-score-vs-ready evidence).

Strengths already in the current version (verified): the four-policy fixed-resource study on T2I-1M (§6.2, fig:eval-fetch-fixed) already reports D/E/P/C at K=1/8 with the K=1 counterexample (post-commit −3.1% vs Early despite 17.9% fewer reads) and the K=8 dissociation (<0.05% read difference, +9.4%/−17.3% vs Early, +18.0% vs Demand); §6.3–6.4 isolate scheduling; §3.4 (batch A) already frames the contribution as a scheduling contract plus placement feasibility, not single-mechanism novelty.

Composition with W1 (already applied): W1 answers "why this substrate" (two-sided necessity, allocation thesis); W2's fix answers "why this runtime" — the novelty claim is the page-requirement contract executed over variable-cost memory plus the measured two scheduling decisions, explicitly NOT any single mechanism. The precedent acknowledgments below reinforce W1's honesty stance rather than competing with it.

## 2. Disposition of GPT's plan

| GPT item | Disposition |
|---|---|
| Reframe main question as the two scheduling decisions | KEEP (adapted): the four policies already exist in §6.2; add the decision naming in intro/motivation/§6.2 framing |
| Zoom / DiskANN-0.7.0-reorder precedent sentences | KEEP: add to intro ¶3 and related; bib entries must be added (refs.bib has none) |
| TriVS/DistVS integration acknowledgment | KEEP: TriVS is new to related.tex (DistVS already cited); DistVS ¶ extended |
| Four-quadrant table before the 1M figure | ADAPT-DROP as a table (space; the policies are already prose + figure); name the two decisions in text instead |
| K=1 counterexamples (fewer reads ≠ faster; fewer dispatches ≠ faster) | KEEP: reads counterexample already in §6.2; dispatch counts (112.27/31.56/1 per query) [gated: verify from run-summary.csv before citing] |
| Log-derived evidence (first score before all-ready 50,000/50,000 vs 0/50,000; scoring CPU 0.793/0.149 and 1.370/0.329 ms) | KEEP [gated: re-verify from REPORT.md/validation.json/run CSVs before citing — these are GPT-computed] |
| Software-path retreat for §5/figure captions ("FPGA description conflicts with run manifest") | DROP — owner confirmed FPGA path as final (2026-12-21); the manifest-vs-wording question is recorded but not acted on |
| Retitle toward "Scheduling Full-Precision Reranking…" | DROP — W1 convergence fixed the title as a substrate statement ("over Flash-Backed CXL Memory"); W2 is served by the contract framing instead |
| Contribution rewrite (two-decision phrasing) | ADAPT: extend the existing bullet 3 with the controlled comparison; bullet 1 already carries placement feasibility + tradeoff |
| Resource-accounting calibration for the T=1–16 sweep ("slots two per worker, 2T copy workers throughout") | KEEP as [gated-verify]: check evidence/batching-all-T.csv + resource-accounting.csv (GPT: W=16 only at T=8; T=1 shared slots=1); adjust eval §6.4 sentence only if confirmed |
| Admission-limit wording calibration | ALREADY SATISFIED in HEAD (design §4.4: "a configured submission cap, not a measure of device utilization") — no change |
| Experiments A (fixed-pages counterfactual) / B (efficient incremental) | KEEP as prioritized optional hardening with GPT's pre-registered outcome handling; not required for the text revision |

## 3. Per-file revision plan

| Tag | File / location | Change |
|---|---|---|
| [must] N-1 | intro.tex ¶3 | After the tradeoff sentences, one precedent+question sentence pair: scoring policies have both ends in prior systems — "Zoom scores each vector as it arrives, and an optional reorder path in DiskANN waits for the requested vectors before scoring the list; both can use batched reads. When reads begin and when scoring may resume are two separate decisions, and Section 6.2 measures both under fixed resources." (exact text drafted at pair stage; keeps the intro's density cap) |
| [must] N-2 | motivation.tex §3.3 close | One bridging sentence after the C3 box paragraph: once some required pages arrive, two scoring policies are possible — score as pages arrive, or wait and score the list once — and both let the worker serve other queries; §6.2 measures both. Sets up Per-candidate reranking before it appears in eval |
| [must] N-3 | eval.tex §6.2 | (a) Opening sentence names the two decisions explicitly ("Fetch policies at fixed resources" ¶ already lists the four arms — add one framing sentence mapping arms to decisions); (b) [gated] K=1 dispatch-count sentence (112 vs 31.6 vs 1 scoring dispatches per query) after the read-count paragraph; (c) [gated] log-evidence sentences: first exact score preceded observed all-ready in 50,000/50,000 incremental executions vs 0/50,000 whole-list, at both K; scoring CPU per query 0.793/0.149 ms (K=1) and 1.370/0.329 ms (K=8) — three-sentence form per GPT §3.2, numbers verified first |
| [must] N-4 | related.tex | (a) SSD-based ¶: add Zoom's incremental scoring + DiskANN's optional reorder path with version-scoped citation ("the 0.7.0 implementation"); (b) far-memory ¶: add TriVS preprint next to DistVS with the who-holds-scoring-state contrast; (c) sweep the ¶ endings to vary the repeated "after final candidates" pattern (one variant each) |
| [should] N-5 | discussion.tex (new ¶ or extend Static-indexes ¶) | Revalidation positioned as an implementation choice with an analysis bound: a query holds ≤L≤400 candidates, worst-case 2 pages per continuous vector → ≤800 pages per query; two slots ≈ 6.25 MiB against the 128 MiB buffer [D, formula stated]; fixed-pages reservation is the top-priority validation, per GPT §4 — plus the pre-registered interpretation (parity ⇒ implementation choice; advantage only under capacity pressure ⇒ scoped; rare re-eviction ⇒ replacement explains correctness only) |
| [gated-verify] N-6 | eval.tex §6.4 sweep sentence | Verify "slots two per worker, total copy workers 2T throughout" against batching-all-T.csv/resource-accounting.csv; if T=1 deviates, state the T=8 primary point's exact resources and describe the sweep's policy-level symmetry instead of the uniform numbers |
| [must] N-7 | refs.bib | Add zoom, trivs, diskann-reorder (version-scoped) entries; verify citation fields against the sources GPT lists (Zoom arXiv 1809.04067 §6.2/Fig. 10; DiskANN 0.7.0 pq_flash_index.cpp reorder loop; TriVS preprint 2611.29948 §4.3–4.4; DistVS NSDI'26 §4.3 — DistVS already in refs) |
| [should] N-8 | contributions bullet 3 | Append the controlled-comparison clause: "…and a four-policy comparison on T2I-1M under fixed resources isolates fetch timing and scoring dispatch" (numbers already in §6.2, so the bullet stays grounded) |
| [gated, optional] N-9 | Experiments A/B | GPT §7 as written, with pre-registered interpretations; run after W1's E1/E2/E3 queue |

## 4. Red lines (inherited)

FPGA path is the final platform wording — no software-path retreat anywhere. Title unchanged. Node not vertex; no AI-flavor phrasing; no explanatory parentheses; every number traced (existing §6.2 numbers are in-text anchors; GPT-derived numbers are gated until re-verified from the artifacts); no claim of single-mechanism novelty anywhere (precedent sentences enforce this); native-device claims keep scope markers (W1 hygiene rule).

## 5. Gates before citing gated numbers

1. run-summary.csv: per-run io_counters.score_tasks/10000 medians → 112.27 / 31.56 / 1 (P/C at K=1, C at K=8).
2. validation.json + per-run logs: first_score_ns < all_ready_ns counts 50,000/50,000 (P) vs 0/50,000 (C) at both K; E arms 0/100,000.
3. REPORT.md / paired CSVs: scoring CPU per query 0.793/0.149 (K=1), 1.370/0.329 (K=8) ms.
4. batching-all-T.csv + resource-accounting.csv: slot/copy-worker counts per T for N-6.
5. refs.bib additions verified against cited sources.

## 7. Self-assessment against the actual W2 review + amendments (2026-12-21)

The review maps each of the three named mechanisms to a prior system (Zoom→commitment, FusionANNS→fetch organizer, PipeANN→scheduling, Orca→continuous batching). Verdict: the plan defuses the mechanism-level kill but had three gaps; amended:

- **N-4b [must] FusionANNS point-by-point contrast** (related, SSD-based ¶ — the plan previously answered Zoom/TriVS/DistVS but not the review's FusionANNS mapping). Real distinctions to state: (i) timing — FusionANNS dedupes/reuses within traversal-time mini-batches, the fetch organizer works after candidate commitment; (ii) reuse scope — buffered + in-flight pages across queries via the shared pool vs intra-mini-batch; (iii) bounded density-checked coalescing vs layout-driven combination; (iv) Sections 6.2–6.3 isolate each factor's effect separately, which FusionANNS's combined pipeline does not. One concrete contrast sentence, no superiority claim beyond the isolation argument.
- **N-10 [must] explicit novelty ladder** (one sentence pair in intro ¶3/¶4 or the §4.1 contract paragraph — final placement at pair drafting): problem level (the two scheduling decisions are fixed by construction in prior ANNS runtimes and never varied independently), characterization level (controlled measurement yields non-obvious, condition-dependent outcomes: fewer reads ≠ faster, fewer dispatches ≠ faster), artifact level (a runtime implementing the page-requirement contract on the FPGA-emulated device, gains stated with conditions). All mechanisms labeled compositions of known techniques. Precedent acknowledgment ships only together with this ladder — acknowledgment without a re-leveled claim would reinforce the objection.
- **N-11 [must] contribution bullet 2 re-leveling**: the reviewer's "three contributions = three mechanisms" reading comes from this bullet's mechanism list. Rewrite so the contract is the subject and the mechanisms are the composition serving it (e.g., "We design \sys{} as the runtime organization for the contract: co-accessed placement, a fetch organizer, and Continuous Batching — compositions of known techniques — realizing commitment, bounded batches, and readiness over Flash-backed CXL memory."). Exact text at pair stage.

Expected post-revision state: the mechanism-first novelty objection is withdrawn (concede-and-transfer + point-by-point contrasts); a residual "characterization-level novelty" weakness may remain but is no longer Critical-grade, CONDITIONAL on gates 1–3 passing (dispatch counts, first-score counts, CPU times verified from artifacts). If those fail, the defense degrades to "contract + deployment argument + composition of known techniques" — materially weaker, carried by W1's deployment necessity. Not achievable: convincing this reviewer that commitment/fetch-organizer are novel in themselves — the mappings are substantially accurate, and contesting them would fail in rebuttal.

## 8. Execution order after confirmation (updated)

Mini-batch 1 (ungated): N-1, N-2, N-4 text (with bib), N-5, N-8 — original/new pairs drafted then applied. Mini-batch 2 (gated): verify gates 1–4 → N-3 gated sentences + N-6. Experiments A/B queued behind W1's E1/E2/E3. Space: net ≈ +0.15–0.2 pp; W-13's appendix removal already reclaimed headroom; cut order unchanged (W-18 shrink → E3 secondary → W-22 → fig:eval-physical → W-21/Table X last).
