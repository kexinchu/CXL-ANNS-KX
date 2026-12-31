#!/usr/bin/env python3
"""Render manuscript figures from the audited CSVs. No hardware access.

Each experiment is a separate function. With no names, render the main figures.
Use frontier-q2 explicitly to regenerate the original supplementary curves.

  python3 tools/plot_candidate.py
  python3 tools/plot_candidate.py io
  python3 tools/plot_candidate.py frontier fetch
  python3 tools/plot_candidate.py --list
"""
import argparse
import csv
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
from matplotlib.lines import Line2D
from matplotlib.patches import Patch
from matplotlib.ticker import MaxNLocator

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "data"
OUT = ROOT / "figures"

NAMES = {"t2i10m": "T2I", "yfcc10m": "YFCC", "laion10m": "LAION"}
STYLES = {
    "demand": ("Demand", "#777777", "s", "--"),
    "pipeann": ("PipeANN", "#222222", "^", ":"),
    "flashanns": ("CommitANN", "#0072B2", "o", "-"),
    "wise-only": ("Per-thread pipelines", "#777777", "s", "--"),
}
FETCH_SERIES = [
    ("serial-t1", "Serialized", ".8", ""),
    ("batch-t1", "Post-commit batch", ".55", "//"),
    ("extent-t1", "Coalesced batch", ".2", "xx"),
]

plt.rcParams.update({
    "font.family": "DejaVu Serif",
    "font.size": 9,
    "axes.labelsize": 9,
    "xtick.labelsize": 8,
    "ytick.labelsize": 8,
    "legend.fontsize": 8,
    "pdf.fonttype": 42,
    "ps.fonttype": 42,
    "axes.spines.top": False,
    "axes.spines.right": False,
})


def load_csv(path):
    with path.open() as handle:
        return list(csv.DictReader(handle))


ROWS = load_csv(DATA / "evaluation.csv")
MOT = load_csv(DATA / "motivation.csv")


def choose(rows, **kw):
    return [row for row in rows if all(row[key] == str(value) for key, value in kw.items())]


def one(**kw):
    rows = choose(ROWS, **kw)
    if len(rows) != 1:
        raise SystemExit(f"expected one row for {kw}, found {len(rows)}")
    return rows[0]


def val(row, metric):
    return float(row[metric + "_median"])


def err(rows, metric):
    low = [val(row, metric) - float(row[metric + "_ci_low"]) for row in rows]
    high = [float(row[metric + "_ci_high"]) - val(row, metric) for row in rows]
    return np.array([low, high])


def finish(fig, name):
    fig.tight_layout(pad=0.4)
    OUT.mkdir(parents=True, exist_ok=True)
    fig.savefig(
        OUT / name,
        bbox_inches="tight",
        pad_inches=0.025,
        metadata={"Author": "", "Title": name, "Creator": "Audited CSV renderer"},
    )
    plt.close(fig)
    print(f"  {name}")


def line(ax, rows, metric, xkey, style, scale=1.0):
    label, color, marker, linestyle = style
    if xkey + "_median" in rows[0]:
        xs = [val(row, xkey) for row in rows]
    else:
        xs = [float(row[xkey]) for row in rows]
    ax.errorbar(
        xs, [val(row, metric) for row in rows], yerr=err(rows, metric),
        label=label, color=color, marker=marker, linestyle=linestyle,
        markersize=3 * scale, linewidth=1 * scale, capsize=1.5 * scale,
        elinewidth=0.7 * scale,
    )
    ax.grid(axis="y", color=".9", linewidth=0.5 * scale)


def plot_frontier():
    """Closed-loop frontier comparison with matched memory limits."""
    if __package__:
        from .plot_frontier import render
    else:
        from plot_frontier import render
    render(OUT)


def plot_original_frontier():
    """Original phase q2 frontiers retained in the supplement."""
    print("frontier-q2")
    for dataset, short in NAMES.items():
        for metric, suffix, ylabel in (
            ("qps", "throughput", "Throughput (QPS)"),
            ("mean_latency_ms", "latency", "Mean latency (ms)"),
        ):
            fig, ax = plt.subplots(figsize=(6.4*0.4, 4.8*0.34))
            for system in ("demand", "pipeann", "flashanns"):
                rows = sorted(
                    choose(ROWS, dataset=dataset, phase="q2", system=system),
                    key=lambda row: val(row, "recall_at_10"),
                )
                line(ax, rows, metric, "recall_at_10", STYLES[system])
            ax.set_xlabel("Recall@10")
            ax.set_ylabel(ylabel)
            ax.set_yscale("log")
            ax.legend(frameon=False, loc="best", handlelength=1.5)
            finish(fig, f"frontier-{short.lower()}-{suffix}.pdf")


def plot_fetch():
    """Page-fetch policies from phase q3_t1."""
    print("fetch")
    for metric, suffix, ylabel in (
        ("qps", "throughput", "Throughput (QPS)"),
        ("latency_p99_ms", "p99", "P99 latency (ms)"),
    ):
        with plt.rc_context({
            "font.size": 11, "axes.labelsize": 11,
            "xtick.labelsize": 10, "ytick.labelsize": 10,
        }):
            fig, ax = plt.subplots(figsize=(2.25, 2.0))
            x = np.arange(3)
            width = 0.23
            for j, (system, label, color, hatch) in enumerate(FETCH_SERIES):
                rows = [one(dataset=dataset, phase="q3_t1", system=system) for dataset in NAMES]
                ax.bar(
                    x + (j - 1) * width, [val(row, metric) for row in rows], width,
                    yerr=err(rows, metric), label=label, color=color, hatch=hatch,
                    edgecolor="black", linewidth=0.5, capsize=1.5,
                )
            ax.set_xticks(x, list(NAMES.values()))
            ax.set_ylabel(ylabel)
            ax.grid(axis="y", color=".9", linewidth=0.5)
            ax.set_axisbelow(True)
            finish(fig, f"wise-ablation-{suffix}.pdf")
    fig, ax = plt.subplots(figsize=(5.0, 0.45))
    ax.axis("off")
    ax.legend(
        handles=[
            Patch(facecolor=color, edgecolor="black", hatch=hatch, label=label)
            for _system, label, color, hatch in FETCH_SERIES
        ],
        loc="center", ncol=3, frameon=False, fontsize=9,
        handlelength=1.5, columnspacing=1.4, handletextpad=0.5,
    )
    finish(fig, "wise-ablation-legend.pdf")


def plot_schedule():
    """Shared pool versus per-thread pipelines from phase q3_t8."""
    print("schedule")
    # Panels are authored at their final printed size: three side-by-side
    # subfigures at 0.32\linewidth of one column (~75 pt each), fonts 1:1.
    with plt.rc_context({
        "font.size": 6, "axes.labelsize": 6.5,
        "xtick.labelsize": 6, "ytick.labelsize": 6,
    }):
        for dataset, short in NAMES.items():
            fig, ax = plt.subplots(figsize=(76 / 72, 56 / 72))
            for system in ("wise-only", "flashanns"):
                rows = sorted(
                    choose(ROWS, dataset=dataset, phase="q3_t8", system=system),
                    key=lambda row: float(row["threads"]),
                )
                line(ax, rows, "qps", "threads", STYLES[system], scale=0.7)
            ax.set_xlabel("Workers (T)", labelpad=1.5)
            ax.set_ylabel("QPS", labelpad=1.5)
            ax.set_xticks([1, 4, 8, 16])
            ax.yaxis.set_major_locator(MaxNLocator(4))
            ax.tick_params(length=1.8, width=0.5, pad=1.4)
            finish(fig, f"batching-ablation-{short.lower()}.pdf")
        fig, ax = plt.subplots(figsize=(160 / 72, 12 / 72))
        ax.axis("off")
        ax.legend(
            handles=[
                Line2D(
                    [], [], label=STYLES[system][0], color=STYLES[system][1],
                    marker=STYLES[system][2], linestyle=STYLES[system][3],
                    markersize=2.4, linewidth=0.8,
                )
                for system in ("wise-only", "flashanns")
            ],
            loc="center", ncol=2, frameon=False, fontsize=7,
            handlelength=1.7, columnspacing=1.1, handletextpad=0.4,
        )
        finish(fig, "batching-ablation-legend.pdf")


def plot_io():
    """T2I placement and coalescing counters. Two bars per panel."""
    print("io")
    controls = [
        ("a", "placement", "requested_pages", 10000.0, "Pages per query",
         one(dataset="t2i10m", phase="q2_original", system="demand-orc", L=400),
         one(dataset="t2i10m", phase="q2", system="demand", L=400),
         ["Original", "Co-use"]),
        ("b", "traffic", "nand_mib_per_query", 1.0, "Traffic (MiB/query)",
         one(dataset="t2i10m", phase="q2_original", system="demand-orc", L=400),
         one(dataset="t2i10m", phase="q2", system="demand", L=400),
         ["Original", "Co-use"]),
        ("c", "extents", "nand_commands_per_query", 1.0, "Block reads per query",
         one(dataset="t2i10m", phase="q3_t1", system="batch-t1"),
         one(dataset="t2i10m", phase="q3_t1", system="extent-t1"),
         ["Post-commit", "Coalesced"]),
    ]
    for letter, suffix, metric, scale, ylabel, left, right, labels in controls:
        fig, ax = plt.subplots(figsize=(6.4*0.25, 4.8*0.4))
        rows = [left, right]
        heights = np.array([val(row, metric) / scale for row in rows])
        yerr = err(rows, metric) / scale
        ax.bar(
            [0, 1], heights, yerr=yerr, color=[".8", ".35"], edgecolor="black",
            linewidth=0.5, capsize=1.5, width=0.66, error_kw={"elinewidth": 0.6},
        )
        ax.set_xlim(-0.75, 1.75)
        ax.set_ylim(0, max(heights + yerr[1]) * 1.2)
        ax.set_xticks([0, 1], labels, fontsize=8, ha="right", rotation=15)
        ax.set_ylabel(ylabel)
        ax.grid(axis="y", color=".9", linewidth=0.5)
        ax.set_axisbelow(True)
        finish(fig, f"figure10{letter}-{suffix}.pdf")


def plot_cache():
    """Software page-cache sweep from phase q4_cache, one axis per metric."""
    print("cache")
    rows = sorted(choose(ROWS, phase="q4_cache"), key=lambda row: float(row["cache_gib"]))
    panels = (
        ("qps", "Throughput (QPS)", ("Throughput", "#222222", "o", "-"),
         "hide-cache-throughput.pdf"),
        ("latency_p99_ms", "P99 latency (ms)", ("P99", "#777777", "s", "--"),
         "hide-cache-latency.pdf"),
    )
    for metric, ylabel, style, name in panels:
        fig, ax = plt.subplots(figsize=(6.4*0.3, 4.8*0.35))
        line(ax, rows, metric, "cache_gib", style)
        ax.set_xlabel("Cache (GiB)")
        ax.set_ylabel(ylabel)
        ax.set_xticks([1, 2, 4, 8])
        finish(fig, name)


def _ratio_label(ratio):
    if abs(ratio - 1.0) < 1e-9:
        return "1.0x"
    if ratio >= 1:
        return f"{ratio:.1f}x"
    return f"{ratio:.3f}x"


def plot_cliff():
    """Access-path latency from motivation.csv phase c1_tier.

    Bar labels are P50 ratios within each dataset. Cache hit is 1.0x.
    Host copy and cache miss are that dataset's P50 divided by its cache-hit P50.
    """
    print("cliff")
    fig, ax = plt.subplots(figsize=(6.4 * 0.6, 4.8 * 0.4))
    x = np.arange(3)
    width = 0.24
    cache_rows = [
        next(row for row in MOT if row["phase"] == "c1_tier" and row["dataset"] == dataset and row["condition"] == "cxl_cache")
        for dataset in NAMES
    ]
    cache_p50 = [val(row, "latency_us_p50") for row in cache_rows]
    series = [
        ("host", "Host copy", ".85", ""),
        ("cxl_cache", "Cache hit", ".55", "//"),
        ("flash", "Cache miss", ".2", "xx"),
    ]
    for j, (condition, label, color, hatch) in enumerate(series):
        rows = [
            next(row for row in MOT if row["phase"] == "c1_tier" and row["dataset"] == dataset and row["condition"] == condition)
            for dataset in NAMES
        ]
        heights = [val(row, "latency_us_p50") for row in rows]
        yerr = err(rows, "latency_us_p50")
        ax.bar(
            x + (j - 1) * width, heights, width, yerr=yerr, label=label,
            color=color, hatch=hatch, edgecolor="black", linewidth=0.5, capsize=1.5,
        )
        for i, height in enumerate(heights):
            ax.annotate(
                _ratio_label(height / cache_p50[i]),
                (x[i] + (j - 1) * width, height + yerr[1, i]),
                textcoords="offset points", xytext=(0, 1.5),
                ha="center", va="bottom", fontsize=6.5, clip_on=False,
            )
    ax.set_yscale("log")
    ax.set_ylim(0.015, 2500)
    ax.set_xticks(x, list(NAMES.values()))
    ax.set_ylabel("Mean Latency (µs)")
    ax.legend(frameon=False, loc="upper left", ncol=3, fontsize=8, bbox_to_anchor=(-0.1, 1.18))
    finish(fig, "mot-cliff.pdf")


EXPERIMENTS = {
    "frontier": plot_frontier,
    "frontier-q2": plot_original_frontier,
    "fetch": plot_fetch,
    "schedule": plot_schedule,
    "io": plot_io,
    "cache": plot_cache,
    "cliff": plot_cliff,
}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out-dir", type=Path, default=ROOT / "figures")
    parser.add_argument("--list", action="store_true", help="print experiment names and exit")
    parser.add_argument(
        "experiments", nargs="*", choices=sorted(EXPERIMENTS),
        help="experiments to render; omit to render the main figures",
    )
    args = parser.parse_args()
    if args.list:
        for name in EXPERIMENTS:
            print(name)
        return
    global OUT
    OUT = args.out_dir
    selected = args.experiments or [k for k in EXPERIMENTS if k != "frontier-q2"]
    for name in selected:
        EXPERIMENTS[name]()


if __name__ == "__main__":
    main()
