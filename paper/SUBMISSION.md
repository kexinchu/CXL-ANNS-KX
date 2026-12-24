# PVLDB Vol. 20 (VLDB 2027) submission

The manuscript alias is **CommitANN**; historical record IDs retain their
original system names so evidence identity is not changed.
This `paper` directory is the active editing and build location. Build
`main.tex` with `make` or
`latexmk -pdf -interaction=nonstopmode -halt-on-error main.tex`.
The merge review and source comparisons are in `merge-review/README.md`.

The template is the official PVLDB author kit
(https://github.com/vldbproceedings/VLDB-Template, acmart.cls v2.19 with
`pvldb.sty`), per the PVLDB Vol. 20 formatting guidelines
(https://vldb.org/pvldb/volumes/20/formatting, checked December 22, 2026).
Any deviation from the template, including omitted mandatory blocks,
risks desk rejection. The regular-paper body limit is 12 pages excluding
references; confirm current limits on the CMT site before upload.

Historical record: the OSDI 2027 candidate previously in this directory
used the unmodified USENIX style downloaded from
https://files.usenix.org/s3fs-public/usenix2019_v3.sty . Its source hash is in
`evidence/source-bundles.json`. That submission used US Letter, two columns,
10-point Times-family body text, the style's 7-by-9-inch text block, and page
numbers, with the body ending within 12 pages. Official requirements:
https://www.usenix.org/conference/osdi27/requirements-authors
and https://www.usenix.org/conference/osdi27/call-for-papers .
Both pages were checked on December 2, 2026. `supplementary.tex` still
builds with that style.

## Figure 6 and the original comparison

Run `python3 tools/plot_candidate.py frontier` to regenerate the six
`figs/frontier-closed-*` panels with individual legends from
`evidence/frontier-closed.csv`. The companion `frontier-closed-runs.csv`
contains all five repetitions, including P99. The closed-loop experiment
varies search width. Figure 10 uses separate open-loop measurements in
`evidence/load-openloop.csv` and varies arrival rate.

The original phase `q2` curves remain in `figs/frontier-*` and appear in
`make supplementary` with the operating points from `evidence/primary-q2.csv`.
Use `python3 tools/plot_candidate.py frontier-q2 --out-dir /tmp/commitann-q2`
to render a separate copy from `evidence/evaluation.csv`.

Run `python3 tools/test_frontier.py` to replay the 63 medians
and their 95% percentile bootstrap intervals from all 315 formal results
(10,000 resamples per point, seed 20260904). Each of the 45 process
launches measures seven widths on the same 10,000 queries. The peak RSS
and memory limits in each set of seven rows describe the whole launch.
The December 22 sweeps supply the PipeANN and CommitANN measurements.
The December 23 sweep uses synchronous on-demand 4 KiB reads, one per
worker at a time. Its 105 observations replace the earlier single-slot
batched series. See `evidence/frontier-closed-demand-reads.csv` for the
read counts and concurrency settings. Demand inherits the CommitANN
search width at the highlighted point for each dataset. The original LAION
self-queries use recomputed ground truth shared by all frontier runs.
The supplement also reports the earlier, independent single-width runs
from `frontier-closed-single-width.csv`. Its `nav` rows denote PipeANN and
`residual` rows denote the direct-I/O variant of CommitANN.
