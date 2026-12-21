# W2 mini-batch 1 — original/new pairs (ungated items, 2026-12-21; v2 after comprehension pass)

v2 changes per the comprehension rule: defensive formulations removed (W2-5/W2-8 now positive scope statements), version detail kept out of the intro (W2-1), the composition admission lives in §4.1/related only — not in a contribution bullet (W2-6), the redundant CXL-ending variation dropped (W2-4), the FusionANNS contrast split into two sentences (W2-3).

Baseline: current tree (HEAD + batches A/B/C). Items: N-1, N-2, N-4 (+N-4b FusionANNS contrast), N-5, N-8, N-10, N-11. Gated items (N-3 dispatch/log numbers, N-6 sweep calibration, N-7 bib metadata, N-9 experiments) are NOT in this batch; the new \cite keys (zoom, diskann-reorder, trivs) require bib entries — gated on source verification (no fabricated metadata), so the build will show citation warnings until N-7 lands.

---

## W2-1 (N-1). intro.tex ¶3 — precedent + two-decision question [must]

**ORIGINAL (final sentence of ¶3, verbatim):**

> Waiting until traversal fixes the final candidates identifies the exact required pages, but leaves a single query under demand fetching with an effective NVMe queue depth of only $0.98$, far below the device saturation depth of $974$.

**NEW (sentence unchanged; one sentence appended):**

> … far below the device saturation depth of $974$. Prior runtimes adopt both ends of the scoring choice: Zoom scores each vector as its pages arrive~\cite{zoom}, and an optional reorder path in DiskANN scores the list once the requested vectors return; Section~\ref{sec:eval-ablate} isolates this choice from when reads begin.

Notes: compressed v2 — version detail ("0.7.0") appears only in related.tex; the redundant throughput/tail-latency clause is dropped (the decision naming already carries it); still descriptive, no negative claim about prior systems.

## W2-2 (N-2). motivation.tex §3.3 — two scoring policies setup [must]

**ORIGINAL (final prose sentence of §3.3, before the C3 box, verbatim):**

> Because our two-stage pipeline decouples traversal from vector reads, latency hiding must instead come from inter-query concurrency: while one query waits on backing reads, another can run graph traversal or rerank vectors already buffered in host memory.

**NEW (sentence unchanged; one sentence appended):**

> … another can run graph traversal or rerank vectors already buffered in host memory. Within that waiting period two scoring policies are available: score each vector as its pages arrive, or wait until every required page is resident and score the list once; both leave the worker free to serve other queries, and Section~\ref{sec:eval-ablate} measures both under fixed resources.

Notes: introduces Per-candidate reranking before it appears in eval; both-policies-allow-cross-query-work kills the "either/or" misreading the review complained about.

## W2-3 (N-4a). related.tex SSD-based ¶ — Zoom, reorder path, TriVS, FusionANNS contrast [must]

**ORIGINAL (verbatim):**

> DiskANN pairs an SSD-resident index with compact in-memory structures, SPANN selects SSD vector groups via an in-memory index, and Starling reorganizes graph layout for higher page utilization~\cite{diskann,spann,starling}. PipeANN pipelines asynchronous block reads during traversal~\cite{pipeann}, while FlowANN overlaps CPU edge fetches with GPU work~\cite{flowann}. FusionANNS combines CPU/GPU filtering, reranking, and I/O deduplication, and SmartANNS uses CPU--SmartSSD hierarchical search~\cite{fusionanns,smartanns}. Mutable and filtered indexes add update and predicate support~\cite{freshdiskann,spfresh,odinann,filtereddiskann}; we evaluate a static, unfiltered graph. \sys{} instead schedules vector-page fetches after traversal fixes the final candidates.

**NEW (survey sentences unchanged; after the FusionANNS/SmartANNS sentence insert two sentences; closing sentence re-framed):**

> … SmartANNS uses CPU--SmartSSD hierarchical search~\cite{fusionanns,smartanns}. Zoom scores each vector as its pages arrive from batched asynchronous reads~\cite{zoom}, and the optional reorder path in DiskANN 0.7.0 scores the list only after the requested vectors return~\cite{diskann-reorder}. FusionANNS deduplicates I/O within traversal-time mini-batches alongside GPU filtering~\cite{fusionanns}. The fetch organizer differs on three counts: it acts after candidate commitment, it reuses buffered and in-flight pages across queries through a shared pool, and its coalescing is bounded by a density check rather than layout alone (Sections~\ref{sec:eval-ablate} and~\ref{sec:eval-schedule} isolate the factors separately). Mutable and filtered indexes add update and predicate support~\cite{freshdiskann,spfresh,odinann,filtereddiskann}; we evaluate a static, unfiltered graph. \sys{} instead commits to the final candidates first and schedules every vector-page fetch against that fixed set.

Notes: N-4b lives here — the four real distinctions (timing, reuse scope, bounded density-checked coalescing, factor isolation) stated without a superiority claim; TriVS goes to the far-memory ¶ next to DistVS (W2-4); closing sentence re-framed toward the contract (varies the repeated "instead schedules… final candidates" ending).

## W2-4 (N-4b/c). related.tex far-memory ¶ — TriVS + who-holds-state framing [must] (v2: the CXL-ending variation is DROPPED — the far-memory closing already carries the framing and two near-identical endings would repeat it)

**ORIGINAL (far-memory ¶, DistVS sentence + closing, verbatim):**

> Other systems save host memory via tiered or residual representations~\cite{secondtier,fatrq}, CXL-aware vector-database execution (Bauhaus)~\cite{bauhaus}, or multi-tier progressive precision with RDMA batching and decoupled reranking (DistVS)~\cite{distvs}. \sys{} builds on this substrate rather than competing with it: it targets devices that present Flash as memory and obtains exact reranking page dependencies from candidate commitment rather than inferring them from page faults or hotness.

**NEW:**

> Other systems save host memory via tiered or residual representations~\cite{secondtier,fatrq}, CXL-aware vector-database execution (Bauhaus)~\cite{bauhaus}, or multi-tier progressive precision with RDMA batching and decoupled reranking (DistVS)~\cite{distvs}; TriVS merges in-memory candidate filtering, same-page expansion, deduplication, and adjacent-page merging on a single path~\cite{trivs}. \sys{} builds on this substrate rather than competing with it: it targets devices that present Flash as memory, keeps reranking state with the query's own worker, and obtains exact reranking page dependencies from candidate commitment rather than inferring them from page faults or hotness.

Notes: the two "derives exact dependencies" endings are now varied (who-holds-state framing); TriVS placed next to DistVS where the decoupled-reranking contrast is drawn.

## W2-5 (N-10). design.tex §4.1 contract ¶ — explicit novelty ladder [must]

**ORIGINAL (final sentence of the contract paragraph, verbatim):**

> What the interface changes is who owns the transfer machinery: the prototype's exists because the emulated device cannot yet own it, and on a native Flash-backed CXL device that subsystem moves into the device.

**NEW (sentence unchanged; two sentences appended):**

> … on a native Flash-backed CXL device that subsystem moves into the device. Each mechanism composes known techniques that prior runtimes hold at fixed points on both scheduling decisions. The new results are their controlled variation under fixed resources, the resulting characterization, and the runtime organization that realizes the contract over variable-cost memory.

Notes: v2 positive form — the defensive "We do not claim…" formulation is replaced by a scope statement (mechanisms = compositions held at fixed points) followed by the three-level contribution claim (controlled variation, characterization, organization). Same re-leveling, no defensive sentence.

## W2-6 (N-11). intro.tex contributions bullet 2 — contract as subject [must]

**ORIGINAL (verbatim):**

> We design \sys{} to coordinate page fetching and query execution over Flash-backed CXL memory without altering search decisions (Section~\ref{sec:design}). It combines co-accessed vector placement, a \textbf{fetch organizer}, and \textbf{Continuous Batching} to decouple page transfers from reranking and sustain device concurrency.

**NEW (v2):**

> We design \sys{} around a page-requirement contract: candidate commitment fixes the required pages, bounded batches transfer them, and reranking starts only on a readiness condition. Co-accessed vector placement, a \textbf{fetch organizer}, and \textbf{Continuous Batching}~\cite{orca} realize this contract over Flash-backed CXL memory without altering search decisions (Section~\ref{sec:design}).

Notes: v2 — the "each a composition of known techniques" admission moves out of the contribution bullet (it lives in §4.1, W2-5, and related W2-3, where the reviewer expects nuance); the contract sentence already conveys decoupling, so the trailing participial clause is dropped; mechanism functions preserved in §4.

## W2-7 (N-8). intro.tex contributions bullet 3 — controlled-comparison clause [must]

**ORIGINAL (first sentence, verbatim):**

> We implement and evaluate \sys{} on three 10M-vector datasets using an FPGA-emulated CXL device backed by physical NVMe SSDs.

**NEW (rest of the bullet unchanged):**

> We implement and evaluate \sys{} on three 10M-vector datasets using an FPGA-emulated CXL device backed by physical NVMe SSDs, and a four-policy comparison on T2I-1M under fixed resources isolates fetch timing and scoring dispatch.

## W2-8 (N-5). discussion.tex — new short paragraph after "Static indexes and offline placement" [should]

**NEW paragraph (no original; insertion; v2 positive form):**

> \paragraph{Reranking-buffer residency.}
> The readiness recheck in Equation~\eqref{eq:readiness} fits the shared-buffer design: at the primary targets a query holds at most $L{=}400$ candidates spanning at most two adjacent 4\,KiB pages each, so two query slots occupy at most 6.25\,MiB of a worker's 128\,MiB reranking buffer. Reserving required pages at admission is the strongest alternative and the first validation we plan; if replacements prove rare in practice, the recheck explains correctness rather than performance.

Notes: v2 — "is an implementation choice … not a claimed advantage" (defensive) replaced by the positive fit statement; the arithmetic and the pre-registered interpretation are unchanged.

## Gates / follow-ups

1. Bib entries for \cite{zoom}, \cite{diskann-reorder}, \cite{trivs} — metadata must be fetched from the sources (Zoom arXiv 1809.04067; DiskANN 0.7.0 release; TriVS preprint 2611.29948) before compiling cleanly; no fabricated fields.
2. Gated for mini-batch 2 (after artifact verification): N-3 dispatch/log sentences; N-6 sweep-resource calibration.
3. Consistency: no mechanism claimed as individually novel anywhere; native-device scope markers intact; node not vertex.
