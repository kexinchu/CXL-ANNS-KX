#!/usr/bin/env python3
"""Draw Figure 10 from the two-system, equal-memory open-loop sweep."""

import argparse
import csv
from pathlib import Path
import re

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
# Keep the four original PDF MediaBoxes in points, including their small differences.
PANELS = {
    "t2i10m": (182.7963628906, 102.564375, 6500, 2000),
    "yfcc10m": (182.9763628906, 104.005173148, 20000, 5000),
    "laion10m": (182.7963628906, 104.2208198305, 6000, 2000),
}
LEGEND = (304.2, 20.6208)
STYLES = {
    "PipeANN": dict(
        color="#222222", marker="^", mfc="white", ms=3.6, mew=0.78, linestyle=":", linewidth=1.1
    ),
    "CommitANN": dict(
        color="#0072B2", marker="o", ms=2.6, mew=0.5, linestyle="-", linewidth=1.15
    ),
}
IDEAL = dict(color="#91999e", linestyle="--", linewidth=0.95)


def read_curves(path):
    with path.open(newline="") as f:
        rows = list(csv.DictReader(f))
    if len(rows) != 84:
        raise ValueError("Expected 3 datasets, 2 systems and 14 offered rates")
    curves = {}
    for d, (_, _, peak, _) in PANELS.items():
        for name in STYLES:
            group = sorted(
                (r for r in rows if r["dataset"] == d and r["system"] == name),
                key=lambda r: float(r["offered_qps"]),
            )
            if len(group) != 14 or any(
                int(r["repeats"]) != 5
                or int(r["queries_per_repeat"]) != 10000
                or not float(r["minimum_recall"]) >= float(r["target"])
                for r in group
            ):
                raise ValueError(f"Incomplete or ineligible curve for {d} {name}")
            values = np.array(
                [
                    [float(r[k]) for r in group]
                    for k in ("offered_qps", "qps_median", "qps_ci_low", "qps_ci_high")
                ]
            )
            x, y, lo, hi = values
            if (
                not np.isfinite(values).all()
                or not (values > 0).all()
                or not (np.diff(x) > 0).all()
                or x[-1] != peak
                or not ((lo <= y) & (y <= hi)).all()
                or hi.max() > peak * 1.06
            ):
                raise ValueError(f"Invalid load or throughput interval for {d} {name}")
            curves[d, name] = values
        if not np.array_equal(curves[d, "PipeANN"][0], curves[d, "CommitANN"][0]):
            raise ValueError(f"Unpaired offered rates for {d}")
    return curves


def save(fig, out, suffix):
    # No tight crop. Text and ticks fit inside each original fixed rectangle.
    fig.savefig(
        out / f"load-tail-latency-{suffix}.pdf",
        metadata={
            "Creator": "Frozen CSV renderer",
            "CreationDate": None,
            "ModDate": None,
            "Title": f"Open-loop throughput, {suffix}",
        },
    )
    plt.close(fig)


def render(csv_path, out_dir):
    curves = read_curves(csv_path)
    system_name = re.search(
        r"\\newcommand\{\\sys\}\{([^}]+)\}", (ROOT / "macros.tex").read_text()
    ).group(1)
    out_dir.mkdir(parents=True, exist_ok=True)
    with plt.rc_context(
        {
            "font.family": "DejaVu Serif",
            "font.size": 8,
            "axes.labelsize": 8.7,
            "axes.linewidth": 0.65,
            "axes.spines.top": False,
            "axes.spines.right": False,
            "pdf.fonttype": 42,
            "ps.fonttype": 42,
            "savefig.bbox": None,
        }
    ):
        for d, (w, h, peak, step) in PANELS.items():
            fig = plt.figure(figsize=(w / 72, h / 72))
            left = 34 if peak >= 10000 else 29  # Allow a second digit before the k.
            ax = fig.add_axes([left / w, 25 / h, (w - left - 7) / w, (h - 31) / h])
            ax.set_axisbelow(True)
            ax.grid(axis="y", color=".89", linewidth=0.48)
            ax.plot([0, peak], [0, peak], **IDEAL, zorder=1)
            for order, (name, style) in enumerate(STYLES.items()):
                x, y, lo, hi = curves[d, name]
                ax.errorbar(
                    x,
                    y,
                    yerr=(y - lo, hi - y),
                    **style,
                    capsize=1.3,
                    elinewidth=0.65,
                    capthick=0.65,
                    zorder=2 + order,
                )
            ticks = list(range(0, peak + 1, step))
            labels = ["0" if t == 0 else f"{t // 1000}k" for t in ticks]
            ax.set_xticks(ticks, labels)
            ax.set_yticks(ticks, labels)
            ax.tick_params(length=2.5, width=0.6, pad=2)
            ax.set(xlim=(0, peak * 1.06), ylim=(0, peak * 1.06))
            ax.set_xlabel("Offered QPS", labelpad=1.8)
            ax.set_ylabel("Achieved QPS", labelpad=2.0)
            save(fig, out_dir, d.removesuffix("10m"))

        fig = plt.figure(figsize=tuple(pt / 72 for pt in LEGEND))
        handles = [
            Line2D([], [], label="PipeANN", **STYLES["PipeANN"]),
            Line2D([], [], label=system_name, **STYLES["CommitANN"]),
            Line2D([], [], label="Ideal throughput ($y=x$)", **IDEAL),
        ]
        fig.legend(
            handles=handles,
            loc="center",
            ncol=3,
            frameon=False,
            fontsize=8,
            handlelength=2.2,
            columnspacing=1.65,
            handletextpad=0.45,
        )
        save(fig, out_dir, "legend")
    print("Rendered 84 throughput points in three independent panels and a shared legend.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--csv", type=Path, default=ROOT / "evidence/load-openloop.csv")
    parser.add_argument("--out-dir", type=Path, default=ROOT / "figs")
    args = parser.parse_args()
    render(args.csv, args.out_dir)
