# W1 Batch A draft — intro/motivation two-sided restructure (original/new pairs, 2026-12-21)

Scope: intro.tex ¶2, ¶3, ¶4, contributions bullet 1; motivation.tex opening ¶, §3.3 scoping, new §3.4 (W-16+W-21); adjacent figure-caption wording flag. Each item: verbatim ORIGINAL, proposed NEW, rules applied, flags. Nothing is applied to the .tex files until you approve; after approval each pair applies as one edit. Gated slots are marked ⟨...⟩ and must not ship unfilled.

Conventions applied per consolidated plan §1: hygiene (native scope markers, no interface-as-performance-subject), no defensive sentences, no explanatory parentheses in prose, no em-dash asides (kept where the approved verbatim sentence carries them), number basis fixed (22.5 GiB = vectors + host metadata), LaTeX forms matched to the paper ($11.3$--$20.4\times$, 4\,KiB, \sys, $\lambda_0$).

---

## A1. intro.tex ¶2 — substrate deficiencies (W-19) [must]

**ORIGINAL (current file, verbatim):**

> Existing systems scale ANNS beyond host memory using solid-state drives (SSDs) or Compute Express Link (CXL) DRAM (Figure~\ref{fig:intro-position}a). SSD-based systems issue explicit block reads to Flash: DiskANN searches an SSD-resident graph, SPANN uses an in-memory index to select vector groups on SSD~\cite{diskann,spann}, Starling reorganizes graph layout to improve page utilization~\cite{starling}, and PipeANN pipelines asynchronous reads during traversal to balance early reads against extra I/O~\cite{pipeann}. Because these systems couple search to block I/O, they rely on explicit storage scheduling or speculative reads during traversal. A second class exposes device DRAM through a memory interface: CXL-ANNS combines graph caching, prefetching, and endpoint distance computation~\cite{cxlanns}; Cosmos offloads graph traversal to the device~\cite{cosmos}; and Clone batches queries and coordinates placement across devices~\cite{clone}. Although these CXL systems expand memory and move computation closer to data, they still hold the dataset in costly DRAM.

**NEW:** sentences 1–8 unchanged through "...coordinates placement across devices~\cite{clone}." Final sentence replaced by:

> Each placement binds the deployment on at least one axis. Full-DRAM deployments deliver the best latency but bind the corpus to host capacity: 10M 512-dimension vectors occupy 20.5\,GiB, and with host metadata the footprint reaches 22.5\,GiB; the same corpus at one billion vectors needs 2.25\,TiB, beyond the DRAM capacity of typical serving hosts. CXL-DRAM systems move the corpus behind a memory interface but keep every byte in DRAM-class capacity and cost, which the same scale-up exhausts. Block-I/O systems solve capacity but re-implement the storage function in every application, and every access traverses that software path; the strongest block-I/O system we evaluate meets the LAION target we test while paying this path on every access.

Notes: minimal diff for resubmission diffing; the search-organization claim ("Because these systems couple search...") is retained — it is a different claim from the per-application storage-function claim; "typical serving hosts" = A-v3-2; LAION clause = B-v3-1; evidence: 20.5 GiB [D: 512×4 B×10M], metadata 2.04 GiB [M: eval §6.2], 2.25 TiB [D], 3.84 TB present [M]. The 1B number is [P]-tagged in the table, not in prose (prose carries no tags by rule; tags live in Table~\ref{tab:mot-placement}).

## A2. intro.tex ¶3 — opportunity + challenges (W-20) [must]

**ORIGINAL (verbatim):**

> Flash-backed CXL memory instead lets ANNS store full-precision vectors in Flash behind a memory interface, using a bounded device DRAM cache to serve resident pages~\cite{cxlssd,skybyte,fromblocktobyte,cmmh}. However, a cache miss still triggers a Flash read (Figure~\ref{fig:intro-position}b). Two-stage ANNS confines these Flash reads to reranking by keeping the graph and compact product-quantization (PQ) codes in Host DRAM to select candidates before computing full-precision distances~\cite{pq,fusionanns}. Even so, scheduling the Flash reads for reranking poses a core tradeoff. Fetching missing pages on demand stalls reranking, as a cache miss is $11.3$--$20.4\times$ slower than a cache hit across our evaluated datasets. Fetching early or at coarser granularity overlaps I/O with traversal but transfers unused pages: on LAION-10M, reading the 16\,KiB regions containing the required 4\,KiB pages generates $4.36\times$ as much backing-NVMe traffic as fetching only the required pages (Section~\ref{sec:mot-page}). Waiting until traversal fixes the final candidates identifies the exact required pages, but leaves a single query with an effective NVMe queue depth of only $0.98$, far below the device saturation depth of $974$.

**NEW:**

> Flash-backed CXL memory instead lets ANNS keep full-precision vectors in Flash behind a load/store interface: a bounded device DRAM cache serves resident pages, and a cache miss fetches the page from Flash (Figure~\ref{fig:intro-position}b)~\cite{cxlssd,skybyte,fromblocktobyte,cmmh}. The substrate closes the capacity gap but changes the access contract. Access cost depends on residency: a cache miss is $11.3$--$20.4\times$ slower than a cache hit across our evaluated datasets, so reranking stalls whenever it reaches a missing page. On a native Flash-backed CXL device, the runtime cannot set queue depth, attach priority, or direct device parallelism; under demand fetching, one query sustains an effective NVMe queue depth of only $0.98$ against a saturation depth of $974$ (Section~\ref{sec:mot-qd}). Two-stage ANNS confines Flash reads to reranking by keeping the graph and compact product-quantization (PQ) codes in Host DRAM to select candidates before computing full-precision distances~\cite{pq,fusionanns}, which turns these constraints into one scheduling tradeoff. Fetching missing pages on demand stalls reranking behind synchronous Flash reads. Fetching early or at coarser granularity overlaps I/O with traversal but transfers unused pages: on LAION-10M, reading the 16\,KiB regions containing the required 4\,KiB pages generates $4.36\times$ as much backing-NVMe traffic as fetching only the required pages (Section~\ref{sec:mot-page}). Waiting until traversal fixes the final candidates identifies the exact required pages, but leaves the fetch to a single narrow window at the end of the query.

Notes: the 11.3–20.4× number moves from the first penalty sentence into the challenges sentence and is stated once (repetition rule); the demand-fetching scope lands on the 0.98 sentence (B-v3-2 class fix at intro level); the native no-control claim carries its scope marker inline ("On a native Flash-backed CXL device"); all three original penalties and the two-stage framing are preserved (deletion audit clean); no starvation claim appears (N-2).

## A3. intro.tex ¶4 — conditional concurrency clause (W-3) [must]

**ORIGINAL (first two sentences, verbatim):**

> Our key observation is that \textbf{final candidates identify all vectors needed for reranking without speculation, while independent queries can supply the concurrency needed to hide the fetch wait}. Based on this observation, we present \sys{}, a graph-ANNS runtime that manages this tradeoff over Flash-backed CXL memory.

**NEW (first three sentences; rest of the paragraph unchanged):**

> Our key observation is that \textbf{final candidates identify all vectors needed for reranking without speculation, while independent queries can supply the concurrency needed to hide the fetch wait}. Because a committed query's outstanding reads are bounded, this concurrency must come from independent queries rather than from overlap within one query. Based on this observation, we present \sys{}, a graph-ANNS runtime that manages this tradeoff over Flash-backed CXL memory.

Notes: adds the W-3 contract clause without a starvation claim (N-2); "manages this tradeoff over Flash-backed CXL memory" keeps the "over", never "because of" (hygiene).

## A4. Contributions bullet 1 — two-sided alignment [flagged: included per plan §3.3; drop this edit if you prefer the original bullet]

**ORIGINAL (verbatim):**

> We characterize the scheduling tradeoff of two-stage graph ANNS over Flash-backed CXL memory and observe that final candidates bound reranking pages while independent queries can cover the fetch wait.

**NEW:**

> We characterize the placement feasibility of two-stage graph ANNS and the scheduling tradeoff of running it over Flash-backed CXL memory. At our tested operating points, every host-centric placement binds on a named axis; over Flash-backed CXL memory, final candidates bound the reranking pages while independent queries can cover the fetch wait.

Bullets 2 and 3 unchanged.

## A5. motivation.tex opening ¶ — constraints mapping (W-20 nesting) [must]

**ORIGINAL (verbatim):**

> With full-precision vectors stored in Flash-backed memory, a query finishes candidate selection before its reranking pages arrive, forcing the runtime to decide when to fetch them. Demand fetching reads only required pages but serializes reranking behind synchronous Flash reads, whereas early fetching overlaps I/O with traversal but transfers unused vectors. Below, we quantify both penalties and show how concurrent queries hide the remaining fetch latency.

**NEW (sentences 1–2 unchanged; final sentence replaced):**

> With full-precision vectors stored in Flash-backed memory, a query finishes candidate selection before its reranking pages arrive, forcing the runtime to decide when to fetch them. Demand fetching reads only required pages but serializes reranking behind synchronous Flash reads, whereas early fetching overlaps I/O with traversal but transfers unused vectors. Below, we quantify these penalties and the substrate constraints behind them: residency-dependent access cost, candidate-dependent fetch knowledge, and the absence of programmable device parallelism on native devices. Each becomes one of the requirements C1--C3 that the runtime must meet.

Notes: no re-survey of placements (intro ¶2 owns it); no repetition of the 11.3–20.4× number (stated in §3.1 as today); "on native devices" scope marker present.

## A6. motivation.tex §3.3 — demand-fetching scoping (W-5) [must]

**ORIGINAL (two sentences, verbatim):**

> Figure~\ref{fig:mot-c3}(a) shows how severely a single query underutilizes the storage device. One query sustains an effective NVMe queue depth of just $0.98$, far below the saturation depth of $974$ measured via an independent fio 4\,KiB random-read benchmark on the same drive, leaving nearly three orders of magnitude of device parallelism unused.

**NEW:**

> Figure~\ref{fig:mot-c3}(a) shows how severely a single query underutilizes the storage device. The demand-fetching policy sustains an effective NVMe queue depth of just $0.98$, far below the saturation depth of $974$ that an independent fio 4\,KiB random-read benchmark measures on the same drive, leaving nearly three orders of magnitude of device parallelism unused; Section~\ref{sec:placement} reports the committed path's queue depth.

Notes: B-v3-2 fix; the committed-path number ships after E2 (§5 gate); the ≥10× decision rule governs whether §4.4 keeps the starvation framing. C3 box text unchanged (the surrounding prose now scopes it). Dependency: label \texttt{sec:placement} is created in A7 in this same batch, so the reference resolves.

## A7. motivation.tex new §3.4 — access profile + feasibility table (W-16 + W-21) [must]

Insert after §3.3 (after the C3 box), before Section~\ref{sec:impl}... (position per plan §3.5 recommendation; confirmed).

**NEW LaTeX:**

```latex
\subsection{Placement Feasibility at Our Tested Operating Points}
\label{sec:placement}

Reranking traffic at our serving point is a stream of fine-grained random 4\,KiB fetches from many threads with bounded per-query parallelism, hit-dominant at the deployed cache sizing ⟨W-24-GATED: measured hit ratio + config, fill only after the F3b-counter derivation and the phase-number reconciliation⟩. Serving this profile takes one function set: cache capacity, hit serving, miss fetching, staging, and access-parallelism management. Table~\ref{tab:mot-placement} measures how each placement of this set fares at our tested operating points.

Across these operating points, every host-centric placement binds on a named axis: full-DRAM placements bind corpus capacity at scale, 22.5\,GiB at 10M, vectors plus host metadata, rising to 2.25\,TiB at 1B, beyond the DRAM capacity of typical serving hosts; CXL-DRAM placements bind the same capacity class at DRAM-class cost; and NVMe host-centric stacks bind on the permanent per-access software tax, a measured 7.16\,$\mu$s per hit that scales approximately linearly with the service target, plus a permanent per-application stack, and they saturate below the higher T2I target, 295 against 369\,QPS at 1.25$\lambda_0$. On LAION the best block-I/O configuration meets the target, and we report that: its binding constraints are the tax and the code, not throughput. Flash-backed CXL memory with a committed-dependency runtime is the placement we measure satisfying capacity, throughput, and latency within the envelope, with its CPU axis resting on the device-owned function set native hardware provides.

\begin{table*}[t]
  \centering
  \caption{Placement feasibility at our tested operating points (10M-scale corpora, per-dataset Recall@10 targets, 8 search cores, offered load swept 0.25--1.25$\lambda_0$). Best-configuration baselines. Tags: M measured, D derived, P projected.}
  \label{tab:mot-placement}
  \small
  \setlength{\tabcolsep}{4pt}
  \begin{tabular}{@{}p{0.10\textwidth}p{0.13\textwidth}p{0.24\textwidth}p{0.22\textwidth}p{0.16\textwidth}@{}}
    \toprule
    Placement & Capacity & Throughput (best config) & CPU & Latency (best config) \\
    \midrule
    Full DRAM & 22.5\,GiB @10M; 2.25\,TiB @1B [D, P] & 1{,}054\,QPS @10M [M] \newline $\langle$W-22: cite only after the comparability note$\rangle$ & minimal [M] & 7.16\,ms mean @10M [M] \\
    CXL-DRAM & DRAM-class bytes at DRAM-class cost [P] & 4{,}041\,QPS @1M [M] & minimal [M] & 5.01\,ms P99 @1M [M] \\
    NVMe block I/O (best config) & 3.84\,TB, fits [M] & T2I: 295 $<$ 369\,QPS at 1.25$\lambda_0$ [M]; LAION: meets the target through 1.25$\lambda_0$, median P99 $<$ 7\,ms [M] & 7.16\,$\mu$s per access [M]; $\approx$0.67 core at 406\,QPS [D]; permanent per-application stack (Table~\ref{tab:code-audit}) & LAION P99 $<$ 7\,ms [M]; unmanaged endpoint: 19\,ms serialized, P99 126.9\,ms [M] \\
    Flash-backed CXL + \sys{} & 99\% of vector pages on Flash [M] & 368.9\,QPS, unsaturated at 1.25$\lambda_0$ (T2I) [M] & control-surface cost measured in Section~\ref{sec:eval-placement}; device-owned on a native device [mechanistic, native-scoped] & P99 15.1--33.5\,ms [M] \\
    \bottomrule
  \end{tabular}
\end{table*}

These conclusions are scoped to our tested operating points, not stated as a universal theorem. The capacity and cost bindings are independent of the throughput and core budget; the NVMe per-access tax is the price of the placement at any target; the T2I ceiling of 295\,QPS is a property of the placement, not the offered load, and binds every tested target above it, including the 1.25$\lambda_0$ point.
```

Notes and deliberate deviations from the approved texts:
1. The approved takeaway sentence (v3_r2, reviewer-signed) is split into the subsection's second paragraph, with ONE consistency amendment: "20.5\,GiB at 10M" → "22.5\,GiB at 10M, vectors plus host metadata" (single-basis rule, plan §1.7; the 1B figure 2.25 TiB already includes metadata). Everything else is verbatim, including the LAION concession. Flag if you want the takeaway kept 100% verbatim instead and the basis fixed elsewhere.
2. The sensitivity sentence drops its redundant first clause duplication ("scales approximately linearly... at any target" appears once here; the other instance lives in the second paragraph) and rewrites "(295 QPS)" as "of 295\,QPS" (no explanatory parentheses).
3. The latency cell uses the envelope form (P99 15.1--33.5\,ms) instead of v3_r2's "mean 26.5 ms / P99 15.1 ms" — the paired numbers were from different datasets and read as an inconsistency (mean above P99).
4. Gated slots: ⟨W-24⟩ hit ratio; ⟨W-22⟩ oracle comparability; \ref{sec:eval-placement} and Table~\ref{tab:code-audit} resolve in batches B/C (compile will show ?? until then — apply order: batch C lands the labels, or defer those two cells' refs).
5. "mechanistic, native-scoped" as a bracketed marker inside a table cell follows the caption-tag convention (tags live in captions/cells, not prose).
6. Table formatting (table* span, column widths) is a first cut; final form decided at compile. Grayscale-safe (no color).

## A8. figs/fig_intro_position.tex caption — platform wording (W-11 sweep item, included here since the figure sits in this batch) [must, batch-B/C scope]

**ORIGINAL (verbatim):**

> (a) Placement of the vector dataset $D$ and target access interfaces.
> (b) The target Flash hierarchy. The 10M prototype issues batched
> driver requests to a software cache backed by NVMe SSDs.

**NEW:**

> (a) Placement of the vector dataset $D$ and target access interfaces.
> (b) The target Flash hierarchy. Our FPGA-emulated prototype caches vector
> pages in a host-side cache and reads misses from NVMe SSDs.

And in the \Description block: "The 10M prototype emulates this cache in host memory." → "The FPGA-emulated prototype keeps this cache in host memory."

Notes: found during the figure-alignment check (the check itself passed — panel (a) already shows the three placements, no figure geometry change needed); "software cache" phrasing belongs to the platform-wording sweep (memory: 8 spots pending); matches impl.tex's actual mechanism (host-side page cache; misses through NVMe queues held by the FPGA).

---

## Dependencies and pending items

1. Labels created in this batch: \texttt{sec:placement}, \texttt{tab:mot-placement}. Labels required from later batches: \texttt{sec:eval-placement} (eval subsection, batch C), \texttt{tab:code-audit} (Table X, batch B/C). Compile shows ?? for those two until they land.
2. ⟨W-24⟩ hit-ratio slot: fill only after deriving from F3b journal hit counters AND reconciling the phase-number discrepancy (8.0/1.7 vs 8.322/1.831 ms). If W-24 cannot close before submission, the fallback form is the traced phase-share phrasing (87.6\% to 22.0\%) — decide at fill time.
3. ⟨W-22⟩ oracle cells: cite only with the one-line comparability note; otherwise the row shows the latency-ceiling form only.
4. A4 (contributions) and the §3.4 position are the two flagged items — say the word to drop or move.
5. After application: run the §7 consistency pass on the diff (vertex/software-backend/hygiene/defensive/parentheses/register/number-form) before the reviewer-style self-check.

---

## Application addendum (2026-12-21, applied to tex after the user's parallel rewrite)

The paper was substantially rewritten in parallel (new narrative: read-timing/scoring decisions, T2I-1M service, per-thread-pipeline comparison; platform voice now openly "software backend"). Batch A was applied in adapted form:

- APPLIED (adapted): A1 binding sentence → intro ¶2 closing (current short ¶2). A2 → intro ¶3: native no-control sentence inserted after "A miss still triggers a Flash read (Fig. 1b)"; the 0.98 scoping clause dropped (0.98 no longer appears in intro). A7 → motivation new §3.4 with adaptations: row label "Emulated Flash-backed CXL + \sys{}" (matches impl's software-backend voice); caption notes the row runs on the §5 software emulation; CXL-SSD latency cell = P99 77.7 ms at 1.25λ0 (primary open-loop number, eval sec:eval-load) — replaces the drafted 15.1–33.5 ms envelope (those were ablation/cache-sweep numbers); LAION throughput cell 424.3 QPS added; hit-dominant sentence cites the PUBLISHED 1M axis (13.3→98.7%, 256 MiB→1 GiB, → sec:eval-robustness) config-cited; takeaway "committed-dependency runtime" → "\sys{} over its software emulation". A8 was applied then REVERTED (see below).
- APPLIED verbatim: A8 first (FPGA wording), then REVERTED — the user's rewrite reversed the platform voice to software backend, so the FPGA-wording edit contradicted impl.tex; original caption text restored.
- NOT APPLIED (anchors gone with the rewrite; needs owner decision): A3 (old key-observation ¶ replaced by the user's scheduling-decisions narrative), A4 (contributions now lead with the two-scheduling-decisions bullet; imposing the placement bullet would clash), A5 (current motivation opening already lists the three measurements; mapping to C1–C3 is implicit), A6 (0.98 sentence reframed by the user; which policy the sweep used under the new framing needs confirmation before scoping).
- Build: pdflatex+bibtex clean (exit 0, no errors); only expected undefined refs: tab:code-audit, sec:eval-placement (batch B/C).
- Open inconsistency flagged to owner: title says "Graph ANNS over Flash-Backed CXL Memory" while abstract/impl describe a software backend; the two-sided plan's premise (title claim = target class) still holds, but the owner should confirm the intended final platform voice before batch B/C.
