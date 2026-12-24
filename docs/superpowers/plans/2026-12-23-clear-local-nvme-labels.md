# Clear mistaken “local NVMe” labels Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Present Figure 6 as the closed-loop frontier and remove the mistaken “local NVMe” platform label from the paper, plotting scripts, paper-facing evidence names, and working records.

**Architecture:** Figure 6 is the six-panel closed-loop frontier: throughput and mean latency versus Recall@10 for CommitANN, Demand, and PipeANN. The phrase “local NVMe” is a labeling error that made reviewers treat this figure as a separate local-SSD study. Cleanup renames the paper-facing artifacts and rewrites the surrounding sentences so the figure is the frontier. Frozen raw run directories stay byte-identical; a correction note records the label change. Legitimate NVMe wording for the FPGA flash backing and for Figure 8 block-device counters stays.

**Tech Stack:** LaTeX (`paper/main.tex`, `paper/supplementary.tex`), Matplotlib plotting scripts, CSV evidence under `paper/evidence/`, `latexmk`, `pdftotext`.

---

## What is wrong today

Current `paper/main.aux` numbers the frontier as Figure 6 (`fig:eval-main`). The compiled caption and several nearby sentences call that comparison “local NVMe.” The panel files are named `figs/nvme-frontier-*.pdf`. The plotting script docstring, PDF creator string, and evidence filenames repeat the same label.

The six panel PDFs themselves do not print the words “local NVMe.” The reviewer-facing error is in the caption, section heading, abstract, introduction, motivation, Table 2 caption, supplementary text, filenames, and working notes.

## What must stay

These uses of NVMe describe the FPGA-emulated device or measured block traffic. Do not edit them as part of this cleanup:

- `paper/sections/eval.tex` Table `tab:setup`: `2× 1.92 TB CD8P NVMe SSDs`
- Figure 8 caption and body: `NVMe read traffic`, `backing-NVMe`
- Motivation sentences about the NVMe per-access tax
- Abstract/introduction sentences that the FPGA device is backed by physical NVMe SSDs

## Platform-sentence gate

Before rewriting any sentence that names the storage device, read one frozen receipt and record the device path in the correction note.

```bash
rg -n 'Lexar|nvme|device|path' /root/chukexin/CommitANN-figure6-nvme/README.md /root/chukexin/CommitANN-figure6-demand/README.md | head
```

The December 22 campaign note currently says the Figure 6 sweeps ran on a Lexar ARES 4 TB SSD and that the ratios must not be attributed to the FPGA path. The December 23 Demand note says Demand was measured on the same SSD.

If those receipts still name that SSD:

- Remove the slogan “local NVMe.”
- Keep one factual device sentence already supported by the receipt: the same index on one Lexar ARES 4 TB SSD, equal memory limits.
- Do not rewrite Figure 6, Figure 10, or the 3.83–6.77× claim as FPGA-path results.

If a receipt shows the sweeps used the FPGA device path, replace the device sentence with that path and record the receipt line in the correction note. Do not invent a device.

## File map

Paper text:

- Modify: `paper/main.tex` abstract sentence
- Modify: `paper/sections/intro.tex` contribution bullet
- Modify: `paper/sections/motivation.tex` Figure 10 sentence
- Modify: `paper/sections/eval.tex` Figure 6 includes, caption, paragraph title, body, Figure 10 body, Table `tab:eval-load` caption
- Modify: `paper/supplementary.tex` two “local NVMe” sentences

Scripts and tests:

- Rename: `paper/tools/plot_nvme_frontier.py` → `paper/tools/plot_frontier.py`
- Rename: `paper/tools/test_nvme_frontier.py` → `paper/tools/test_frontier.py`
- Modify: `paper/tools/plot_candidate.py`
- Modify: `paper/tools/plot_load.py`
- Modify: `paper/tools/test_plot_candidate.py`

Paper-facing evidence and figures. Do not reuse `figs/frontier-{t2i,yfcc,laion}-*.pdf`; those files are the original `q2` supplementary curves.

- Rename: `paper/evidence/frontier-nvme.csv` → `paper/evidence/frontier-closed.csv`
- Rename: `paper/evidence/frontier-nvme-runs.csv` → `paper/evidence/frontier-closed-runs.csv`
- Rename: `paper/evidence/frontier-nvme-demand-reads.csv` → `paper/evidence/frontier-closed-demand-reads.csv`
- Rename: `paper/evidence/frontier-nvme-single-width.csv` → `paper/evidence/frontier-closed-single-width.csv`
- Rename: `paper/evidence/load-nvme.csv` → `paper/evidence/load-openloop.csv`
- Create by regeneration: `paper/figs/frontier-closed-{t2i,yfcc,laion}-{throughput,latency}.pdf`
- Delete after the new panels exist: `paper/figs/nvme-frontier-*.pdf`

Working records:

- Modify: `paper/SUBMISSION.md`
- Modify: `paper/evaluation_workspace/README.md`
- Create: `paper/evidence/frontier-label-correction.md`
- Leave unchanged: `/root/chukexin/CommitANN-figure6-nvme/`, `/root/chukexin/CommitANN-figure6-demand/`, `/root/chukexin/Figure6-sync-paper-20261223/`, and `paper/merge-review/vs-paper.patch`. Those are frozen measurements or historical diffs. The correction note points to them.

Do not commit unless the user later asks.

---

### Task 1: Record the label inventory and the receipt gate

**Files:**
- Create: `paper/evidence/frontier-label-correction.md`

- [ ] **Step 1: Save the current label inventory**

Run:

```bash
rg -n 'local NVMe|Local NVMe|nvme-frontier|frontier-nvme|load-nvme' \
  /root/chukexin/CXL-ANNS-KX/paper \
  --glob '!*.pdf' --glob '!main.log' --glob '!main.aux' --glob '!merge-review/**'
```

Expected: matches in `main.tex`, `intro.tex`, `motivation.tex`, `eval.tex`, `supplementary.tex`, `SUBMISSION.md`, `evaluation_workspace/README.md`, `plot_candidate.py`, `plot_load.py`, `plot_nvme_frontier.py`, `test_nvme_frontier.py`, and `test_plot_candidate.py`.

- [ ] **Step 2: Read the device receipts**

Run:

```bash
sed -n '1,20p' /root/chukexin/CommitANN-figure6-nvme/README.md
sed -n '1,25p' /root/chukexin/CommitANN-figure6-demand/README.md
```

Write the device line into the correction note. Do not change any paper sentence until this note exists.

- [ ] **Step 3: Write the correction note**

Create `paper/evidence/frontier-label-correction.md` with this content, filling the device line from Step 2:

```markdown
# Figure 6 label correction

Figure 6 is the closed-loop frontier: throughput and mean latency versus Recall@10.
The paper-facing phrase “local NVMe” was a labeling error and is removed from the manuscript, scripts, and paper-facing filenames.

Device recorded by the frozen campaigns:
- Figure 6 sweeps: <paste the receipt line>
- Demand remeasure: <paste the receipt line>

Frozen raw directories are unchanged:
- /root/chukexin/CommitANN-figure6-nvme
- /root/chukexin/CommitANN-figure6-demand

Paper-facing names after cleanup:
- evidence/frontier-closed.csv
- evidence/frontier-closed-runs.csv
- evidence/frontier-closed-demand-reads.csv
- evidence/frontier-closed-single-width.csv
- evidence/load-openloop.csv
- figs/frontier-closed-{t2i,yfcc,laion}-{throughput,latency}.pdf
```

---

### Task 2: Rename paper-facing evidence and plotting entry points

**Files:**
- Rename the five evidence CSVs listed above
- Rename: `paper/tools/plot_nvme_frontier.py` → `paper/tools/plot_frontier.py`
- Rename: `paper/tools/test_nvme_frontier.py` → `paper/tools/test_frontier.py`
- Modify: `paper/tools/plot_candidate.py`
- Modify: `paper/tools/plot_load.py`
- Modify: `paper/tools/test_plot_candidate.py`
- Modify: `paper/tools/test_frontier.py` after the rename

- [ ] **Step 1: Rename the CSV files without changing their bytes**

```bash
cd /root/chukexin/CXL-ANNS-KX/paper/evidence
mv frontier-nvme.csv frontier-closed.csv
mv frontier-nvme-runs.csv frontier-closed-runs.csv
mv frontier-nvme-demand-reads.csv frontier-closed-demand-reads.csv
mv frontier-nvme-single-width.csv frontier-closed-single-width.csv
mv load-nvme.csv load-openloop.csv
sha256sum frontier-closed.csv frontier-closed-runs.csv frontier-closed-demand-reads.csv frontier-closed-single-width.csv load-openloop.csv
```

Expected: five files exist. Their SHA-256 values match the pre-rename hashes recorded in Step 1 of this task. Record those hashes in the correction note.

- [ ] **Step 2: Rename the plotting script and point it at the new files**

```bash
cd /root/chukexin/CXL-ANNS-KX/paper/tools
mv plot_nvme_frontier.py plot_frontier.py
mv test_nvme_frontier.py test_frontier.py
```

In `plot_frontier.py`, replace the module docstring, error string, creator string, default CSV, and output names:

```python
"""Six Figure 6 panels from the equal-memory closed-loop frontier sweeps."""
```

```python
        raise ValueError("Expected 63 complete frontier sweep points")
```

```python
            "Creator": "Closed-loop frontier renderer",
```

```python
def render(out_dir, source=ROOT / "evidence/frontier-closed.csv"):
```

```python
                    out_dir / f"frontier-closed-{dataset}-{suffix}.pdf",
```

- [ ] **Step 3: Update the callers**

In `plot_candidate.py`:

```python
def plot_frontier():
    """Closed-loop frontier with matched memory limits."""
    if __package__:
        from .plot_frontier import render
    else:
        from plot_frontier import render
    render(OUT)
```

In `plot_load.py`:

```python
"""Draw Figure 10 from the two-system, equal-memory open-loop sweep."""
```

```python
    parser.add_argument("--csv", type=Path, default=ROOT / "evidence/load-openloop.csv")
```

In `test_frontier.py`, replace every `frontier-nvme` path with the matching `frontier-closed` path, and import from `plot_frontier`.

In `test_plot_candidate.py`, replace `nvme-frontier-` with `frontier-closed-` and `frontier-nvme.csv` with `frontier-closed.csv`.

- [ ] **Step 4: Replay the frontier numbers and regenerate only the six panels**

```bash
cd /root/chukexin/CXL-ANNS-KX/paper
python3 tools/test_frontier.py
OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 MKL_NUM_THREADS=1 python3 tools/plot_candidate.py frontier
OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 MKL_NUM_THREADS=1 python3 tools/plot_load.py
ls figs/frontier-closed-*.pdf
```

Expected: the replay test passes; six `frontier-closed-*.pdf` files exist; Figure 10 panels are rewritten from `load-openloop.csv`. Do not run `plot_candidate.py` with no experiment name.

- [ ] **Step 5: Confirm the new panel text is unchanged**

```bash
pdftotext -layout figs/frontier-closed-t2i-throughput.pdf - | head
```

Expected: axis labels Throughput (QPS) and Recall@10, and the series Demand, PipeANN, CommitANN. No “local NVMe” string.

---

### Task 3: Rewrite the manuscript labels

**Files:**
- Modify: `paper/sections/eval.tex`
- Modify: `paper/main.tex`
- Modify: `paper/sections/intro.tex`
- Modify: `paper/sections/motivation.tex`
- Modify: `paper/supplementary.tex`

Use the device sentence chosen by the Task 1 gate. The replacements below assume the receipts still name the Lexar SSD. If the gate finds a different device, substitute that receipt’s device and keep the rest of each sentence.

- [ ] **Step 1: Point Figure 6 at the new panels and rewrite the caption**

In `eval.tex`, change each include from `figs/nvme-frontier-...` to `figs/frontier-closed-...`.

Replace the caption with:

```latex
  \caption{Closed-loop throughput (a--c) and mean latency (d--f) versus Recall@10 under equal memory limits. Both rows use logarithmic $y$-axes. Large markers identify the selected settings among seven widths per curve. Demand uses the width selected for \sys{} and reads pages synchronously.}
```

- [ ] **Step 2: Rewrite the Figure 6 paragraph**

Replace `\paragraph{Local NVMe.}` with `\paragraph{Closed-loop frontier.}`.

Replace the first two sentences of that paragraph with:

```latex
At the recall targets in Table~\ref{tab:eval-datasets}, the direct-I/O variant of \sys{} delivers $6.77\times$, $3.83\times$, and $5.70\times$ PipeANN's throughput on T2I, YFCC, and LAION, respectively, with lower mean latency (Figure~\ref{fig:eval-main}). Both use eight search workers, the same index on one Lexar ARES 4\,TB SSD, and equal memory limits (Table~\ref{tab:eval-load}).
```

Keep the rest of the paragraph, including the read counts, Single-slot control, and the sentence that the PipeANN comparison measures complete systems.

- [ ] **Step 3: Rewrite the abstract, introduction, and motivation sentences**

In `main.tex`, replace the last abstract sentence with:

```latex
Under equal memory limits, a direct-I/O variant of \sys{} delivers $3.83$--$6.77\times$ PipeANN's throughput at the target recall levels.
```

In `intro.tex`, replace the last contribution sentence with:

```latex
Under equal memory limits, the direct-I/O variant of \sys{} achieves $3.83$--$6.77\times$ PipeANN's throughput at the three recall targets.
```

In `motivation.tex`, replace the Figure 10 sentence with:

```latex
Figure~\ref{fig:eval-load} evaluates both systems under equal memory limits.
```

- [ ] **Step 4: Rewrite the load section and Table 2 caption**

In `eval.tex`, replace:

```latex
We fix the NVMe configurations at the highlighted points in Figure~\ref{fig:eval-main}
```

with:

```latex
We fix the configurations at the highlighted points in Figure~\ref{fig:eval-main}
```

Replace the Table `tab:eval-load` caption with:

```latex
  \caption{Calibrated settings and observed open-loop Recall@10 across both systems. Memory limits are per process.}
```

- [ ] **Step 5: Rewrite the supplementary sentences**

Replace:

```latex
The local NVMe sweeps change both the reranking policy and the storage path.
```

with:

```latex
The closed-loop frontier sweeps change both the reranking policy and the storage path.
```

Replace `\paragraph{Single-width runs on local NVMe.}` with `\paragraph{Single-width frontier runs.}`.

In the following sentence, replace `the same NVMe inputs` with `the same index inputs`.

- [ ] **Step 6: Update the working notes**

In `SUBMISSION.md`, replace `figs/nvme-frontier-*` with `figs/frontier-closed-*`, `evidence/frontier-nvme.csv` with `evidence/frontier-closed.csv`, `frontier-nvme-runs.csv` with `frontier-closed-runs.csv`, `evidence/load-nvme.csv` with `evidence/load-openloop.csv`, `evidence/frontier-nvme-demand-reads.csv` with `evidence/frontier-closed-demand-reads.csv`, `frontier-nvme-single-width.csv` with `frontier-closed-single-width.csv`, `tools/test_nvme_frontier.py` with `tools/test_frontier.py`, and `all NVMe runs` with `all frontier runs`.

In `evaluation_workspace/README.md`, replace `the 84 local NVMe measurements` with `the 84 open-loop measurements`, and `../evidence/load-nvme.csv` with `../evidence/load-openloop.csv`.

---

### Task 4: Rebuild and check that the mistaken label is gone

**Files:**
- Rebuild: `paper/main.pdf`, `paper/supplementary.pdf`
- Delete: `paper/figs/nvme-frontier-*.pdf`

- [ ] **Step 1: Compile the manuscript and the supplement**

```bash
cd /root/chukexin/CXL-ANNS-KX/paper
make
make supplementary
```

Expected: both builds succeed.

- [ ] **Step 2: Check the compiled Figure 6 caption**

```bash
pdftotext -layout main.pdf - | rg -n 'local NVMe|Local NVMe|Figure 6|Closed-loop throughput'
pdfinfo main.pdf | rg Pages
```

Expected: no `local NVMe` or `Local NVMe` in `main.pdf`. The Figure 6 caption begins with `Closed-loop throughput`. Record the page count. The body limit is checked separately against the venue rule already stated in the Makefile.

- [ ] **Step 3: Check the supplement and the source tree**

```bash
pdftotext -layout supplementary.pdf - | rg -n 'local NVMe|Local NVMe' || true
rg -n 'local NVMe|Local NVMe|nvme-frontier|frontier-nvme|load-nvme' \
  /root/chukexin/CXL-ANNS-KX/paper \
  --glob '!*.pdf' --glob '!main.log' --glob '!main.aux' --glob '!supplementary.*' --glob '!merge-review/**'
```

Expected: no remaining paper-facing match. `merge-review/vs-paper.patch` may still contain the old phrase because it is a historical diff.

- [ ] **Step 4: Remove the old panel files**

```bash
rm -f /root/chukexin/CXL-ANNS-KX/paper/figs/nvme-frontier-*.pdf
ls /root/chukexin/CXL-ANNS-KX/paper/figs/frontier-closed-*.pdf
ls /root/chukexin/CXL-ANNS-KX/paper/figs/frontier-t2i-throughput.pdf
```

Expected: the six new panels exist, and the original supplementary `frontier-t2i-throughput.pdf` is still present.

- [ ] **Step 5: Confirm the frozen campaigns were not rewritten**

```bash
sha256sum --quiet --check /root/chukexin/CommitANN-figure6-nvme/SHA256SUMS
```

Expected: the checksum check succeeds. If that campaign has no `SHA256SUMS`, compare the directory mtime with the value recorded in Task 1 and stop if any raw file changed.

---

## Out of scope

- Re-running Figure 6, Demand, or Figure 10.
- Changing QPS, recall, latency, or the 3.83–6.77× ratios.
- Relabeling the FPGA flash backing or Figure 8 block-device counters.
- Editing frozen raw logs in the campaign directories.
- Committing, unless the user asks.
