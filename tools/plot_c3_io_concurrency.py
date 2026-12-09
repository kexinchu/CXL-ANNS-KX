#!/usr/bin/env python3
"""C3 motivation figures: throughput and effective NVMe queue depth versus
concurrent search workers, as two single-axis plots. The saturation depth
is a caption fact, not a second axis: it is ~1000x the measured depth."""
import argparse
import json
from pathlib import Path

import matplotlib as mpl
import matplotlib.pyplot as plt

mpl.rcParams.update(
    {
        "font.family": "serif",
        "font.size": 9,
        "axes.labelsize": 9,
        "xtick.labelsize": 8,
        "ytick.labelsize": 8,
        "legend.fontsize": 8,
        "pdf.fonttype": 42,
        "ps.fonttype": 42,
        "axes.linewidth": 0.7,
        "xtick.major.width": 0.6,
        "ytick.major.width": 0.6,
    }
)

C_MID = "#5a5a5a"
C_DARK = "#222222"


def load_summary(run: Path):
    rows = []
    for line in (run / "summary.jsonl").read_text().splitlines():
        if line.strip():
            rows.append(json.loads(line))
    by_tag = {r["tag"]: r for r in rows}
    out = []
    for t, tag in [(1, "T1"), (2, "T2"), (4, "T4"), (8, "T8"), (16, "T16")]:
        if tag in by_tag:
            r = dict(by_tag[tag])
            r["T"] = t
            out.append(r)
    return out


def style_ax(ax):
    ax.tick_params(direction="out", length=3)
    ax.spines["top"].set_visible(False)
    ax.spines["right"].set_visible(False)


def save(fig, path: Path):
    path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(path, format="pdf")
    fig.savefig(path.with_suffix(".png"), format="png", dpi=200)
    plt.close(fig)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("run", type=Path)
    ap.add_argument("--throughput", type=Path,
                    default=Path("paper/figs/mot-c3-qps.pdf"))
    ap.add_argument("--qd", type=Path,
                    default=Path("paper/figs/mot-c3-qd.pdf"))
    args = ap.parse_args()
    rows = load_summary(args.run)
    if not rows:
        raise SystemExit(f"no T rows in {args.run}/summary.jsonl")
    xs = [r["T"] for r in rows]
    qps = [r.get("qps") for r in rows]
    qd = [r.get("QD_eff") for r in rows]
    if any(v is None for v in qps) or any(v is None for v in qd):
        raise SystemExit("qps or QD_eff missing; refuse to plot empty points")
    qdsat = rows[0].get("QDsat")
    x = list(range(len(xs)))
    labels = [str(t) for t in xs]

    fig, ax = plt.subplots(figsize=(6.4*0.4, 4.8*0.5))
    ax.bar(x, qps, width=0.55, color=C_MID)
    ax.set_xticks(x)
    ax.set_xticklabels(labels)
    ax.set_xlabel("Concurrent queries")
    ax.set_ylabel("Throughput (QPS)")
    ax.set_ylim(0, max(qps) * 1.22)
    style_ax(ax)
    fig.subplots_adjust(left=0.20, right=0.99, top=0.99, bottom=0.16)
    save(fig, args.throughput)

    fig, ax = plt.subplots(figsize=(6.4*0.4, 4.8*0.5))
    ax.plot(x, qd, color=C_DARK, marker="o", markersize=4.5, linewidth=1.1)
    for i, value in enumerate(qd):
        ax.annotate(f"{value:.2f}", (x[i], value),
                    textcoords="offset points", xytext=(0, 5),
                    ha="center", va="bottom", fontsize=7.5)
    ax.set_xticks(x)
    ax.set_xticklabels(labels)
    ax.set_xlabel("Concurrent queries")
    ax.set_ylabel("Effective queue depth")
    ax.set_ylim(0, max(qd) * 1.55)
    if qdsat:
        ax.text(0.02, 0.96,
                rf"Device saturation $QD_{{\mathrm{{sat}}}}={qdsat:.0f}$",
                transform=ax.transAxes, ha="left", va="top", fontsize=8)
    style_ax(ax)
    fig.subplots_adjust(left=0.20, right=0.99, top=0.99, bottom=0.16)
    save(fig, args.qd)
    print(f"wrote {args.throughput} and {args.qd} "
          f"QD_eff={qd} QDsat={qdsat} qps={qps}")


if __name__ == "__main__":
    main()
