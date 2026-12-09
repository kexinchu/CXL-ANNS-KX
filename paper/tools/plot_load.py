#!/usr/bin/env python3
"""Render the separate open-loop campaign from frozen CSVs; no experiment runs."""

import argparse
import csv
from pathlib import Path
import re

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D


ROOT = Path(__file__).resolve().parents[1]
DATASETS = {"t2i10m": "T2I-10M", "yfcc10m": "YFCC-10M", "laion10m": "LAION-10M"}


def render(csv_path, out_dir):
    with csv_path.open(newline="") as src:
        rows = [row for row in csv.DictReader(src) if row["kind"] == "load"]
    if len(rows) != 45:
        raise ValueError("Expected 45 frozen load marks, including every offered rate")
    system_name = re.search(r"\\newcommand\{\\sys\}\{([^}]+)\}",
                            (ROOT / "macros.tex").read_text()).group(1)
    styles = {
        "wise-only": ("Per-thread pipelines", "#777777", "s", "--"),
        "pipeann": ("PipeANN", "#222222", "^", ":"),
        "flashanns": (system_name, "#0072B2", "o", "-"),
    }
    style = {"font.family": "DejaVu Serif", "font.size": 8,
             "axes.labelsize": 8, "axes.titlesize": 8,
             "xtick.labelsize": 8, "ytick.labelsize": 8,
             "legend.fontsize": 8, "pdf.fonttype": 42, "ps.fonttype": 42,
             "axes.spines.top": False, "axes.spines.right": False}
    meta = {"Author": "", "Creator": "Frozen CSV renderer",
            "CreationDate": None, "ModDate": None}
    out_dir.mkdir(parents=True, exist_ok=True)
    with plt.rc_context(style):
        for dataset in DATASETS:
            fig, ax = plt.subplots(figsize=(6.4*0.4, 4.8*0.3))
            for system, (label, color, marker, line) in styles.items():
                group = sorted((row for row in rows
                                if row["dataset"] == dataset and row["system"] == system),
                               key=lambda row: float(row["offered_qps"]))
                if len(group) != 5 or [float(r["rate_fraction"]) for r in group] != [0.25, 0.5, 0.75, 1.0, 1.25]:
                    raise ValueError(f"Incomplete offered-rate sweep: {dataset}, {system}")
                x = [float(r["qps_median"]) for r in group]
                y = [float(r["latency_p99_ms_median"]) for r in group]
                lower = [v - float(r["latency_p99_ms_ci_low"]) for v, r in zip(y, group)]
                upper = [float(r["latency_p99_ms_ci_high"]) - v for v, r in zip(y, group)]
                ax.errorbar(x, y, yerr=(lower, upper),
                            color=color, marker=marker, linestyle=line,
                            markersize=3.5, linewidth=1.1, capsize=1.5, elinewidth=0.7)
                if system == "flashanns":
                    offsets = [(4, 7), (4, 7), (0, -11), (0, -11), (-4, 7)]
                    if dataset == "t2i10m":
                        offsets = [(4, 7), (-3, 8), (0, 8), (4, -4), (-4, 7)]
                    for px, py, row, offset in zip(x, y, group, offsets):
                        fraction = float(row["rate_fraction"])
                        ax.annotate(f"{fraction:g}×", (px, py),
                                    xytext=offset, textcoords="offset points",
                                    ha="left" if offset[0] > 0 else
                                       "right" if offset[0] < 0 else "center",
                                    va="bottom" if offset[1] > 0 else "top",
                                    fontsize=8, color=color)
            ax.set_yscale("log")
            ax.set_xlabel("Achieved throughput (QPS)")
            ax.set_ylabel("P99 latency (ms)")
            ax.grid(axis="y", color=".9", linewidth=0.5)
            ax.set_axisbelow(True)
            fig.tight_layout(pad=0.3)
            short = dataset.removesuffix("10m")
            fig.savefig(out_dir / f"load-tail-latency-{short}.pdf",
                        bbox_inches="tight", pad_inches=0.02,
                        metadata={**meta, "Title": f"Open-loop service curve, {short}"})
            plt.close(fig)
        fig, ax = plt.subplots(figsize=(5.4, 0.32))
        ax.axis("off")
        handles = [
            Line2D([0], [0], color=color, marker=marker, linestyle=line,
                   markersize=3.5, linewidth=1.1, label=label)
            for label, color, marker, line in styles.values()
        ]
        ax.legend(handles, [handle.get_label() for handle in handles],
                  loc="center", ncol=3, frameon=False, fontsize=8,
                  handlelength=2.2, columnspacing=1.2, handletextpad=0.4)
        fig.savefig(out_dir / "load-tail-latency-legend.pdf",
                    bbox_inches="tight", pad_inches=0.02,
                    metadata={**meta, "Title": "Open-loop service curve legend"})
        plt.close(fig)
    print("Rendered all 45 open-loop marks from the separate frozen campaign.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--csv", type=Path,
                        default=ROOT / "evaluation_workspace/data/supplemental-two-figures.csv")
    parser.add_argument("--out-dir", type=Path, default=ROOT / "figs")
    args = parser.parse_args()
    render(args.csv, args.out_dir)
