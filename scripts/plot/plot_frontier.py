"""Six Figure 6 panels from the equal-memory closed-loop frontier sweeps."""

import csv
from pathlib import Path
import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D
from matplotlib.ticker import LogFormatterMathtext, LogLocator, NullFormatter
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "data"
# Preserve the original per-panel PDF dimensions in points.
SIZES = {
    "t2i10m": (180.4068411967, 180.3626151327),
    "yfcc10m": (180.3457378906, 180.3007378906),
    "laion10m": (180.3457378906, 180.5257378906),
}
WIDTHS = {
    "t2i10m": (50, 100, 200, 310, 350, 500, 800),
    "yfcc10m": (25, 35, 45, 60, 80, 150, 300),
    "laion10m": (50, 100, 180, 250, 350, 500, 800),
}
LIMITS = {"qps": (100, 22000), "mean_latency_ms": (0.45, 59)}
# Demand shares the CommitANN width chosen on disjoint calibration queries.
CONFIG = {
    "t2i10m": (3072, 0.92, 32, 32, 310, 350),
    "yfcc10m": (3072, 0.90, 16, 16, 45, 80),
    "laion10m": (4608, 0.90, 16, 32, 250, 350),
}
STYLE = {
    "Demand": dict(
        color="#7a7a7a", marker="s", mfc="white", ms=3.55, mew=0.85, ls="--", lw=1.05
    ),
    "PipeANN": dict(
        color="#222222", marker="^", mfc="white", ms=3.85, mew=0.85, ls=":", lw=1.15
    ),
    "CommitANN": dict(color="#0072B2", marker="o", ms=3.0, mew=0.6, ls="-", lw=1.2),
}
METRICS = (
    ("qps", "throughput", "Throughput (QPS)"),
    ("mean_latency_ms", "latency", "Mean latency (ms)"),
)


def load_curves(path):
    with path.open() as f:
        rows = list(csv.DictReader(f))
    if len(rows) != 63:
        raise ValueError("Expected 63 complete frontier sweep points")
    curves = {}
    for d, (cap, target, m, mem, pipe, commit) in CONFIG.items():
        for system in STYLE:
            subset = sorted(
                (r for r in rows if r["dataset"] == d and r["system"] == system),
                key=lambda r: int(r["L"]),
            )
            if tuple(int(r["L"]) for r in subset) != WIDTHS[d]:
                raise ValueError(f"Incomplete or duplicate sweep for {d} {system}")
            for r in subset:
                is_pipe = system == "PipeANN"
                calibrated = int(r["L"]) == (pipe if is_pipe else commit)
                if (
                    int(r["nq"]) != 10000
                    or int(r["threads"]) != 8
                    or int(r["repeats"]) != 5
                    or int(r["memory_mib"]) != cap
                    or float(r["recall_target"]) != target
                    or int(r["slots"]) != (2 if system == "CommitANN" else 1)
                    or int(r["mem_L"] if is_pipe else r["M"]) != (mem if is_pipe else m)
                    or int(r["anchor"]) != int(calibrated)
                    or (calibrated and float(r["min_recall"]) < target)
                ):
                    raise ValueError(f"Unexpected configuration for {d} {system}")
                for key in ["qps", "mean_latency_ms", "recall_at_10"]:
                    low, center, high = (
                        float(r[key + x]) for x in ("_ci_low", "_median", "_ci_high")
                    )
                    if (
                        not 0 < low <= center <= high
                        or not np.isfinite(high)
                        or (key == "recall_at_10" and high > 1)
                    ):
                        raise ValueError(f"Invalid {key} interval")
            curves[d, system] = subset
        for a, b in zip(curves[d, "Demand"], curves[d, "CommitANN"]):
            if (
                a["recall_at_10_median"] != b["recall_at_10_median"]
                or a["reads_per_query_median"] != b["reads_per_query_median"]
            ):
                raise ValueError("Internal controls disagree")
    return curves


def numbers(rows, k):
    return np.array([float(r[k]) for r in rows])


def draw(ax, d, metric, curves):
    all_x = []
    lows = []
    highs = []
    ax.grid(axis="y", which="major", lw=0.46, color=".87")
    ax.set_axisbelow(True)
    for z, (name, style) in enumerate(STYLE.items()):
        rows = curves[d, name]
        x = numbers(rows, "recall_at_10_median")
        y = numbers(rows, metric + "_median")
        lo = numbers(rows, metric + "_ci_low")
        hi = numbers(rows, metric + "_ci_high")
        all_x.extend(x)
        lows.extend(lo)
        highs.extend(hi)
        ax.errorbar(
            x,
            y,
            yerr=(y - lo, hi - y),
            capsize=1.45,
            capthick=0.6,
            elinewidth=0.7,
            zorder=3 + z,
            **style,
        )
        i = next(i for i, r in enumerate(rows) if int(r["anchor"]))
        ax.plot(
            x[i],
            y[i],
            marker=style["marker"],
            ms=style["ms"] + 2.3,
            mfc=style["color"],
            mec="white",
            mew=0.5,
            zorder=6 + z,
        )
    xmin, xmax = min(all_x), max(all_x)
    dx = (xmax - xmin) * 0.065
    step = 0.05 if xmax - xmin < 0.24 else 0.10
    ticks = np.arange(0, 1.001, step)
    ticks = ticks[(ticks >= xmin - dx) & (ticks <= xmax + dx)]
    ax.set_xticks(ticks, [f"{x:.2f}" for x in ticks])
    ax.set_xlim(xmin - dx, xmax + dx)
    low, high = LIMITS[metric]
    if min(lows) <= low or max(highs) >= high:
        raise ValueError(f"Clipped interval on {d} {metric}")
    ax.set_yscale("log", base=10)
    ax.set_ylim(low, high)
    ax.yaxis.set_major_locator(LogLocator(base=10, subs=(1.0,), numticks=10))
    ax.yaxis.set_major_formatter(LogFormatterMathtext(10))
    ax.yaxis.set_minor_locator(
        LogLocator(base=10, subs=np.arange(2, 10) * 0.1, numticks=30)
    )
    ax.yaxis.set_minor_formatter(NullFormatter())
    ax.tick_params(length=2.4, width=0.6, pad=2)
    ax.tick_params(axis="y", which="minor", length=1.35, width=0.4)
    ax.tick_params(axis="y", which="major", length=2.55, pad=1.75)
    ax.set_xlabel("Recall@10", labelpad=2)
    handles = [Line2D([], [], label=k, **style) for k, style in STYLE.items()]
    legend = ax.legend(
        handles=handles,
        loc="lower left" if metric == "qps" else "upper left",
        handlelength=1.72,
        handletextpad=0.44,
        borderaxespad=0.44,
        borderpad=0.14,
        labelspacing=0.23,
        fontsize=7.35,
        frameon=False,
    )
    legend.set_zorder(12)


def save(fig, path, title):
    fig.savefig(
        path,
        metadata={
            "Title": title,
            "Creator": "Closed-loop frontier renderer",
            "CreationDate": None,
            "ModDate": None,
        },
    )
    plt.close(fig)


def render(out_dir, source=DATA / "frontier-closed.csv"):
    draw_panels(out_dir, load_curves(source))
    print("Figure 6: 63 verified points, six panels with individual legends.")


def draw_panels(out_dir, curves):
    out_dir.mkdir(parents=True, exist_ok=True)
    with plt.rc_context(
        {
            "font.family": "DejaVu Serif",
            "font.size": 8,
            "axes.labelsize": 8.6,
            "axes.spines.top": False,
            "axes.spines.right": False,
            "axes.linewidth": 0.65,
            "xtick.labelsize": 8,
            "ytick.labelsize": 8,
            "pdf.fonttype": 42,
            "ps.fonttype": 42,
            "savefig.bbox": None,
            "mathtext.fontset": "dejavuserif",
        }
    ):
        for row, (metric, suffix, ylabel) in enumerate(METRICS):
            for col, (d, sizes) in enumerate(SIZES.items()):
                w, h = sizes[row], 113.81275
                fig = plt.figure(figsize=(w / 72, h / 72))
                ax = fig.add_axes([33.2 / w, 25.7 / h, (w - 41) / w, (h - 32.5) / h])
                draw(ax, d, metric, curves)
                ax.set_ylabel(ylabel, labelpad=1.5)
                dataset = d.removesuffix("10m")
                letter = "abcdef"[3 * row + col]
                save(
                    fig,
                    out_dir / f"frontier-closed-{dataset}-{suffix}.pdf",
                    f"Figure6{letter}-{dataset.upper()}-10M-{suffix}",
                )


if __name__ == "__main__":
    render(ROOT / "figures")
