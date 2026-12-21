# W1 Batch C — related / discussion / appendix / cover letter (applied 2026-12-21) + gated eval skeleton

Scope per plan §8 batch C. User constraint governing this batch: add only what helps a reviewer understand; no data/settings/claims that could mislead before their experiments land. Applied: C1 (discussion), C2 (related), C3 (appendix removal), C4 (cover letter, honest-now form). NOT applied: C5 (eval subsection — gated on E1/E2).

## C1. discussion.tex ¶1 "Backend and deployment scope" — APPLIED
ORIGINAL: "The evaluation focuses on three 10M-vector datasets on a single server; native Flash-backed CXL.mem devices, direct CXL-DRAM reranking, and larger-scale indexes remain future work. The current admission limit targets single-tenant serving; …"
NEW: inserted between them: "The emulated device's cache is 732 lines of cache policy in the backing store, standing in for the device DRAM cache, so device-internal caching is approximated in software." + % TODO(E1) flip sentence ("Both access surfaces of the emulated device are measured end to end (Section 6.x)") to insert when E1 lands.
Rationale: concretizes what "emulated" means for the reviewer; the measured-claim form is gated, the software-approximation fact is true now.

## C2. related.tex "Far-memory runtimes and Flash-backed memory" ¶ — APPLIED
ORIGINAL closing: "…and ByteFS coordinates host--device caching via a file-system interface~\cite{bytefs}. \sys{} builds on this substrate but obtains exact reranking page dependencies from candidate commitment rather than inferring them from page faults or hotness."
NEW: "…ByteFS coordinates host--device caching through a file-system interface~\cite{bytefs}, moving cache capacity toward the device while per-access request cycles stay on the host. \sys{} builds on this substrate rather than competing with it: it targets devices that present Flash as memory and obtains exact reranking page dependencies from candidate commitment rather than inferring them from page faults or hotness."
Rationale: ByteFS named as the intermediate placement (A5 fix); "builds on rather than competes" answers the reviewer's positioning question in one clause.

## C3. appendix.tex — REMOVED (discovery-driven change vs plan)
Plan premise ("appendix duplicates fig:eval-robustness that the main text already has") was wrong for HEAD: **appendix.tex is not input by main.tex at all** (main inputs background…conclusion only; fig:eval-robustness is defined in eval.tex itself, line 250). The file was a stale standalone duplicate (its tab:eval-tail even carries old "Optimized Demand" naming). Pre-check confirmed no build file references its labels (tab:eval-tail, fig:eval-ablate, app:checklist, app:artifact, tab:app-checklist). Removed via `git rm` — recoverable: `git checkout fe1bde0 -- paper/sections/appendix.tex`.
This also resolves W-15 (the "11-page limit" comment lived only in this file) and W-13 (author-facing Fill-in Checklist + Artifact Outline never appeared in the built PDF; the checklist's own text said to delete before submission).

## C4. osdi27-paper1113 cover letter, item 4 — APPLIED (honest-now form)
After "…reads through NVMe queues held by the FPGA (Table 2)." inserted: the B1 scoping sentences ("The emulated device provides none of the class's device-side features… on a native Flash-backed CXL device it moves into the device.") + % TODO(freeze) gated sentence for E1/E2/E3 ("The revision additionally evaluates both access surfaces … reporting whichever interface wins.") — enabled only when the experiments land. Item 6 unchanged: it already carries the identical concession ("Native Flash-backed CXL.mem devices … remain future work; the resident reference is a calibrated CPU+CXL baseline, not the CXL-ANNS system."), so no text was added there (minimal-diff rule).

## C5. eval subsection — GATED DRAFT, NOT APPLIED
Apply only when E1/E2 numbers exist. Result sentences come from the W-14 templates; tables' columns per plan §3.7 W-8.

```latex
\subsection{Placement of the Storage Function: Cost and Code}
\label{sec:eval-placement}

The two access surfaces of Section~\ref{sec:impl} serve the same address space, and the page
contract of Section~\ref{sec:eval-main} does not name them: every number above is produced through
the batched control surface. Table~\ref{tab:eval-surface} measures both surfaces end to end on the
primary datasets, and Table~\ref{tab:eval-backend} runs the same page contract over a minimal
block-I/O backend on the identical media, decomposing per-page cost into submission, completion,
and copy components.
% RESULT SLOT (W-14): exactly one of R-a / R-a' / R-c1 / R-c2 (verbatim from designer_aff_final.md §4).
% RESULT SLOT (E2): committed-path effective queue depth at K=1/8/16; the >=10x rule decides whether
% Section 3.3's framing stands. Table columns per consolidated plan §3.7: QPS, P99, CPU s/query,
% us/page; hit ratio per arm; backend LoC row (replaces Table X's estimate row).
```

## Build & gates after batch C
- Build: exit 0, no errors; undefined refs = sec:eval-placement ×3 only (motivation table cell, impl, design — resolve when C5 applies).
- Remaining before freeze: E1/E2 → apply C5 + W-14 sentence + discussion TODO flip; E3 → cover-letter TODO sentence + Table X backend row; W-24 → motivation hit-ratio slot; W-22 → oracle comparability note; commit mem2nvme worktree → LoC recount.
