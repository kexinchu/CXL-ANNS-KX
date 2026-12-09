# OSDI 2027 research-track candidate

This directory is the anonymous paper source. Build `main.tex` with `make` or
`latexmk -pdf -interaction=nonstopmode -halt-on-error main.tex`.
The manuscript alias is **CommitANN**; historical record IDs retain their
original system names so evidence identity is not changed.
This `paper` directory is the active editing and build location after merging
the OSDI candidate with the existing evaluation workspace. The merge review
and source comparisons are in `merge-review/README.md`.

The template is the unmodified USENIX style downloaded from
https://files.usenix.org/s3fs-public/usenix2019_v3.sty . Its source hash is in
`evidence/source-bundles.json`. The submission uses US Letter, two columns,
10-point Times-family body text, the style's 7-by-9-inch text block, and page
numbers. The body must end within 12 pages; only references may follow.

Official requirements:
https://www.usenix.org/conference/osdi27/requirements-authors
and https://www.usenix.org/conference/osdi27/call-for-papers .
Both pages were checked on December 2, 2026.
Abstract registration closes December 1, 2026 at 22:59 UTC; the paper deadline
is December 8, 2026 at 22:59 UTC. Preparing and pushing this candidate does not
register or submit a paper in HotCRP.

## Evidence selection

The performance evaluation uses historical software memory-semantic runs over
physical NVMe SSDs. It does not establish FPGA-BAR or CXL.mem ANNS performance.
`evidence/evaluation.csv` contains 116 eligible five-repeat rows projected from
the audited source bundle; figures use the appropriate protocol subsets.
`candidate-cell-manifest.anonymous.json` maps their numeric columns to the
original CSV cells and 580 exact accepted-run hashes. The broader source
manifest and selection ledger retain negative and separate-protocol results.

The merged manuscript additionally includes all 45 open-loop load marks from
`evaluation_workspace/data/supplemental-two-figures.csv`, covering 225 unique
historical runs. `evidence/load-protocol.json` records the exact selection and
source hash. Every selected mark passes the retained source audit and its
overlapping numeric cells are unchanged. This campaign is reported separately
from the primary recall sweep: its T2I internal executable differs, and its
offered rates and search settings are explicitly stated in the load subsection.
No new performance experiments were run during the manuscript merge.

The fixed primary rule selects the smallest tested L reaching recall 0.92 on
T2I or 0.90 on YFCC/LAION, at eight search threads under the recorded cold
protocol. The internal systems share search identities and exact recall;
PipeANN independently covers the threshold, so its actual recall is shown.
No interpolation or best-speedup L selection is used. See `primary-q2.csv`.

- Demand throughput ratios: 2.3392, 2.4454, and 1.8317 for T2I, YFCC, LAION.
- PipeANN wins at the primary YFCC and LAION points. Its SSD hardware and
  original Q2 query order differ; this is not an isolated interface comparison.
- The shared scheduler improves primary throughput by 7.4%, 2.8%, and 3.8%,
  with slightly worse P99 than per-thread pipelines. Lower-thread-count losses
  and cold/warm regressions remain in the evidence ledger.
- OS block-device reads are not internal NAND telemetry. The placement pair
  also uses different binaries; its reduction is qualified accordingly.
- Six legacy hide marks (30 runs) lack newer total-stall/prematerialization
  fields. Their zero counters do not support a zero-stall conclusion.
- The older mixed-path latency plot and selected utilization timelines are
  replaced/omitted. `motivation.csv` is the audited same-backend C1 data and
  explicitly scoped C2 page replay. `motivation-audit.json` retains its hashes.
- The old CPU+CXL HNSW tables are not compiled: their raw receipts are absent
  from the audited workspace. The original source files remain available.
  They are not a substitute for the complete ATC'23 CXL-ANNS artifact.

Regenerate the compiled manuscript's plots with `make figures` (requires
NumPy and Matplotlib). This runs `tools/plot_candidate.py` for the OSDI panels
and `tools/plot_load.py` for the separate load campaign. Both renderers read
bundled CSV measurements without accessing hardware or modifying experiment
records. The historical workspace renderer retains its old presentation;
unused legacy figures and section files are not evidence for the compiled paper.

## Open items before actual submission

1. The compiled manuscript contains no reproduced complete CXL-ANNS baseline.
   Integrate one only with its actual artifact and comparable search-quality
   and resource conditions; a passive-CXL host-search proxy is not that system.
2. The evidence incorporated here does not qualify physical CXL.mem/FPGA
   end-to-end performance. Such claims require a separately measured path.
3. Retained T2I/LAION latency traces include rare queries lasting seconds.
   Their cause is unresolved; P99 does not expose this tail. This is a material
   evaluation limitation, alongside unequal query/copy resources and the lack
   of a measured total host-memory cap.
4. The reported historical CPU model needs an author-owned contemporaneous
   inventory receipt. Do not infer historical installed DRAM from today's
   machine or from the virtual-device RAM allocation.
5. Authors must confirm coding-agent involvement in system implementation and
   add the required disclosure if applicable. This revision edits an existing
   manuscript; it does not attest how the evaluated implementation was made.
6. Authors must confirm the existing abstract registration, supply the HotCRP
   author list and senior-reviewer nomination (or exemption), and complete
   the required resubmission information and improvement summary for the
   prior ASPLOS submission. The local merge does not register or submit a paper.

The manuscript is a reviewable submission candidate with these explicit
limitations, not a certification that the remaining scientific and author
requirements have been satisfied.
