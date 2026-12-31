#!/usr/bin/env python3
"""Draw Figure 10 from the two-system, equal-memory open-loop sweep."""

import argparse
import csv
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "data"
# Panels are authored at their final printed size: three side-by-side subfigures
# at 0.32\linewidth of one column (~75 pt each), fonts rendering 1:1.
PANELS = {
    "t2i10m": (76, 56, 6500, 2000),
    "yfcc10m": (76, 56, 20000, 5000),
    "laion10m": (76, 56, 6000, 2000),
}
LEGEND = (228, 13)
STYLES = {
    "PipeANN": dict(
        color="#222222", marker="^", mfc="white", ms=2.4, mew=0.55, linestyle=":", linewidth=0.85
    ),
    "CommitANN": dict(
        color="#0072B2", marker="o", ms=1.9, mew=0.4, linestyle="-", linewidth=0.9
    ),
}
IDEAL = dict(color="#91999e", linestyle="--", linewidth=0.7)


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
    system_name = "CommitANN"
    out_dir.mkdir(parents=True, exist_ok=True)
    with plt.rc_context(
        {
            "font.family": "DejaVu Serif",
            "font.size": 6,
            "axes.labelsize": 6.5,
            "xtick.labelsize": 6,
            "ytick.labelsize": 6,
            "axes.linewidth": 0.5,
            "axes.spines.top": False,
            "axes.spines.right": False,
            "pdf.fonttype": 42,
            "ps.fonttype": 42,
            "savefig.bbox": None,
        }
    ):
        for d, (w, h, peak, step) in PANELS.items():
            fig = plt.figure(figsize=(w / 72, h / 72))
            left = 21  # Rotated y-label plus two-digit k ticks.
            ax = fig.add_axes([left / w, 16 / h, (w - left - 3) / w, (h - 16 - 4) / h])
            ax.set_axisbelow(True)
            ax.grid(axis="y", color=".90", linewidth=0.35)
            ax.plot([0, peak], [0, peak], **IDEAL, zorder=1)
            for order, (name, style) in enumerate(STYLES.items()):
                x, y, lo, hi = curves[d, name]
                ax.errorbar(
                    x,
                    y,
                    yerr=(y - lo, hi - y),
                    **style,
                    capsize=1.0,
                    elinewidth=0.5,
                    capthick=0.5,
                    zorder=2 + order,
                )
            ticks = list(range(0, peak + 1, step))
            labels = ["0" if t == 0 else f"{t // 1000}k" for t in ticks]
            ax.set_xticks(ticks, labels)
            ax.set_yticks(ticks, labels)
            ax.tick_params(length=1.8, width=0.5, pad=1.4)
            ax.set(xlim=(0, peak * 1.06), ylim=(0, peak * 1.06))
            ax.set_xlabel("Offered QPS", labelpad=1.2)
            ax.set_ylabel("Achieved QPS", labelpad=1.4)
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
            fontsize=7,
            handlelength=1.7,
            columnspacing=1.1,
            handletextpad=0.4,
        )
        save(fig, out_dir, "legend")
    print("Rendered 84 throughput points in three independent panels and a shared legend.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--csv", type=Path, default=DATA / "load-openloop.csv")
    parser.add_argument("--out-dir", type=Path, default=ROOT / "figures")
    args = parser.parse_args()
    render(args.csv, args.out_dir)
