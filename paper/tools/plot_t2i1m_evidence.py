#!/usr/bin/env python3
"""Render the supplementary T2I-1M figures and service table for the manuscript.

Reads ONLY the frozen data inventory produced by analysis/data-inventory-20261207
in the eval-t2i-20261204 worktree (formal-runs-80.csv, condition-summary-16.csv,
paired-comparisons.csv, f3-phase-summary.csv). Never launches experiments.

Outputs:
  figs/t2i1m-fixed-resource-fetching.pdf|.png
  figs/t2i1m-cxl-latency-stages.pdf|.png
  evaluation_workspace/t2i1m-20261207/tables/cxl-service.tex
  evaluation_workspace/t2i1m-20261207/stats-used-in-text.json
"""
import argparse
import csv
import json
import statistics
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "figs"
WS = ROOT / "evaluation_workspace" / "t2i1m-20261207"

DEFAULT_DATA = Path(
    "/root/chukexin/CXL-ANNS-KX/.worktrees/eval-t2i-20261204/"
    "experiments/t2i_1m_campaign/analysis/data-inventory-20261207"
)

# Display names and grayscale styles follow the manuscript's figure conventions.
STRATEGIES = [
    ("D", "Demand fetching", ".8", ""),
    ("E", "Early fetching", ".6", "//"),
    ("P", "Per-candidate reranking", ".45", "xx"),
    ("C", "Post-commit fetching", ".2", ""),
]
STAGE_GROUPS = [
    ("Queuing before search", ["wait_for_search"], ".88", ""),
    ("Traversal and preparation", ["pq_traversal", "prepare_candidates"], ".62", ""),
    ("Commitment to page read", ["commit_to_first_fetch_submission", "fetch_to_observed_ready"], ".35", "//"),
    ("Readiness to response", ["ready_to_first_score", "first_score_to_response"], ".5", "xx"),
]

plt.rcParams.update({
    "font.family": "DejaVu Serif",
    "font.size": 8,
    "axes.labelsize": 8,
    "xtick.labelsize": 7.5,
    "ytick.labelsize": 7.5,
    "legend.fontsize": 7,
    "pdf.fonttype": 42,
})


def read_rows(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(f))


def r_qps(x):
    return f"{round(x):d}"


def r_ms(x):
    return f"{x:.1f}" if x >= 10 else f"{x:.2f}"


def r_recall(x):
    return f"{x:.4f}"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", type=Path, default=DEFAULT_DATA)
    args = ap.parse_args()
    data = args.data
    WS.joinpath("tables").mkdir(parents=True, exist_ok=True)

    runs = read_rows(data / "formal-runs-80.csv")
    conds = read_rows(data / "condition-summary-16.csv")
    paired = read_rows(data / "paired-comparisons.csv")
    phases = read_rows(data / "f3-phase-summary.csv")

    cond = {(r["matrix"], r["condition"], int(r["concurrency_k"])): r for r in conds}
    pair = {(r["matrix"], r["concurrency_k"], r["numerator"], r["denominator"], r["metric"]): r
            for r in paired}
    stats = {}

    def paired_ratio(matrix, k, num, den, metric):
        r = pair[(matrix, str(k), num, den, metric)]
        return float(r["median"]), float(r["minimum"]), float(r["maximum"])

    # ---- Figure 1: fetch policies at fixed resources (F1) -----------------
    fig, (ax_q, ax_p) = plt.subplots(1, 2, figsize=(6.4*0.6, 4.8*0.3))
    fig.subplots_adjust(left=0.13, right=0.99, bottom=0.13, top=0.80, wspace=0.36)
    ks = [1, 8]
    width = 0.19
    for ax, field, ylabel in ((ax_q, "qps_median", "Throughput (QPS)"),
                              (ax_p, "p99_ms_median", "P99 (ms)")):
        for gi, k in enumerate(ks):
            for si, (code, name, gray, hatch) in enumerate(STRATEGIES):
                c = float(cond[("F1", code, k)][field])
                x = gi + (si - 1.5) * width
                ax.bar(x, c, width=width, color=gray, hatch=hatch, edgecolor="black",
                       linewidth=0.4)
        for gi, k in enumerate(ks):
            for si, (code, *_ ) in enumerate(STRATEGIES):
                pts = [float(r[field.replace("_median", "")]) for r in runs
                       if r["matrix"] == "F1" and r["condition"] == code
                       and int(r["concurrency_k"]) == k]
                x = gi + (si - 1.5) * width
                jitter = [(i - 2) * 0.012 for i in range(len(pts))]
                ax.scatter([x + j for j in jitter], pts, s=2.5, color="black", zorder=3,
                           linewidth=0)
        ax.set_xticks([0, 1])
        ax.set_xticklabels(["$K{=}1$", "$K{=}8$"])
        ax.set_ylabel(ylabel)
    handles = [plt.Rectangle((0, 0), 1, 1, facecolor=gray, hatch=hatch, edgecolor="black",
                             linewidth=0.4) for _, name, gray, hatch in STRATEGIES]
    fig.legend(handles, [name for _, name, _, _ in STRATEGIES], loc="upper center",
               ncol=2, frameon=False, bbox_to_anchor=(0.5, 1.0), columnspacing=0.9,
               handlelength=1.4, handletextpad=0.4, borderaxespad=0.0)
    fig.savefig(OUT / "t2i1m-fixed-resource-fetching.pdf")
    plt.close(fig)

    # ---- Figure 2: response-time stages (F3b flash rows) ------------------
    def stage_sums(condition):
        rows = {r["phase"]: float(r["mean_of_run_means_ms"]) for r in phases
                if r["condition"] == condition}
        return [sum(rows[p] for p in phases_in) for _, phases_in, _, _ in STAGE_GROUPS]

    sums = {c: stage_sums(c) for c in ("flash-c256", "flash-c1g")}
    fig, ax = plt.subplots(figsize=(6.4*0.5, 4.8*0.35))
    fig.subplots_adjust(left=0.13, right=0.99, bottom=0.12, top=0.81)
    tick_labels = []
    for xi, (condition, label) in enumerate(
            [("flash-c256", "256 MiB"), ("flash-c1g", "1 GiB")]):
        bottom = 0.0
        for (name, _, gray, hatch), v in zip(STAGE_GROUPS, sums[condition]):
            ax.bar(xi, v, width=0.5, bottom=bottom, color=gray, hatch=hatch,
                   edgecolor="black", linewidth=0.4)
            bottom += v
        ax.text(xi, bottom + 0.5, r_ms(bottom), ha="center", fontsize=8)
        tick_labels.append(label)
    ax.set_xticks([0, 1])
    ax.set_xticklabels(tick_labels, fontsize=8)
    ax.set_ylabel("Mean response time (ms)", fontsize=8 )
    ax.set_ylim(0, max(sum(v) for v in sums.values()) * 1.14)
    handles = [plt.Rectangle((0, 0), 1, 1, facecolor=gray, hatch=hatch, edgecolor="black",
                             linewidth=0.3) for _, _, gray, hatch in STAGE_GROUPS]
    ax.legend(handles, [name for name, _, _, _ in STAGE_GROUPS], loc="upper left",
              frameon=False, fontsize=7, ncol=2, handlelength=1.2, handletextpad=0.4,
              labelspacing=0.3, bbox_to_anchor=(-0.15, 1.32))
    fig.savefig(OUT / "t2i1m-cxl-latency-stages.pdf")
    plt.close(fig)

    # ---- Service table ----------------------------------------------------
    svc = {r["condition"]: r for r in conds if r["matrix"] == "F3b"}
    rows = [
        (r"\sys{}", "256 MiB", "flash-c256"),
        (r"\sys{}", "1 GiB", "flash-c1g"),
        (r"\shortstack{Resident CPU+CXL\\(NSG)}", "1 GiB", "native-c1g"),
    ]
    lines = [
        r"\begin{table}[t]",
        r"  \centering",
        r"  \caption{Supplementary service comparison on T2I-1M at $K{=}8$"
        r" (conditions in Section~\ref{sec:eval-setup}): five-run medians."
        r" Text ratios are medians of per-seed paired ratios and can differ from"
        r" ratios of the tabulated medians.}",
        r"  \label{tab:eval-cxl-service}",
        r"  \small",
        r"  \setlength{\tabcolsep}{3pt}",
        r"  \begin{tabular}{@{}lrrrr@{}}",
        r"    \toprule",
        r"    Configuration & \shortstack{Total CXL\\budget} & QPS &"
        r" \shortstack{P99\\(ms)} & Recall@10 \\",
        r"    \midrule",
    ]
    for name, budget, key in rows:
        r = svc[key]
        lines.append(
            f"    {name} & {budget} & {r_qps(float(r['qps_median']))} & "
            f"{r_ms(float(r['p99_ms_median']))} & {r_recall(float(r['recall_at_10_median']))} \\\\"
        )
    lines += [r"    \bottomrule", r"  \end{tabular}", r"\end{table}", ""]
    (WS / "tables" / "cxl-service.tex").write_text("\n".join(lines))

    # ---- Numbers used in the text -----------------------------------------
    def pct(ratio):
        return round((ratio - 1) * 100, 1)

    ce8_q, ce8_qmin, ce8_qmax = paired_ratio("F1", 8, "C", "E", "qps_ratio")
    ce8_p, _, _ = paired_ratio("F1", 8, "C", "E", "p99_ratio")
    ce1_q, _, _ = paired_ratio("F1", 1, "C", "E", "qps_ratio")
    ce1_p, ce1_pmin, ce1_pmax = paired_ratio("F1", 1, "C", "E", "p99_ratio")
    cd8_q, _, _ = paired_ratio("F1", 8, "C", "D", "qps_ratio")
    cd8_p, _, _ = paired_ratio("F1", 8, "C", "D", "p99_ratio")
    cp8_q, _, _ = paired_ratio("F1", 8, "C", "P", "qps_ratio")
    cp8_p, _, _ = paired_ratio("F1", 8, "C", "P", "p99_ratio")
    nf_q, _, _ = paired_ratio("F3b", 8, "native-c1g", "flash-c1g", "qps_ratio")

    reads = {}
    f1_summary = read_rows(data.parent / "formal-two-evidence-20261206-v1" /
                           "f1-complete" / "group-summary.csv")
    f3_summary = read_rows(data.parent / "formal-two-evidence-20261206-v1" /
                           "f3-complete" / "group-summary.csv")
    for r in f1_summary:
        if r["metric"] == "file_reads_per_query":
            reads[(r["condition"], int(r["concurrency_k"]))] = float(r["mean"])

    hit = {r["condition"]: round(float(r["mean"]) * 100, 1) for r in f3_summary
           if r["metric"] == "backend_hit_ratio"}

    by_seed = {}
    for r in runs:
        if r["matrix"] == "F3b":
            by_seed.setdefault((r["condition"], int(r["seed"])), {})["qps"] = float(r["qps"])
    c256_to_c1g = [
        by_seed[("flash-c1g", s)]["qps"] / by_seed[("flash-c256", s)]["qps"]
        for s in sorted({s for (c, s) in by_seed if c == "flash-c1g"})
    ]
    budget_ratio = statistics.median(c256_to_c1g)

    med = {c: (float(cond[("F3b", c, 8)]["qps_median"]),
               float(cond[("F3b", c, 8)]["p99_ms_median"])) for c in svc}
    stats.update({
        "ce_k8_qps_pct": pct(ce8_q), "ce_k8_p99_pct": pct(ce8_p),
        "ce_k1_qps_pct": pct(ce1_q),
        "ce_k1_p99_ratio_range": [ce1_pmin, ce1_pmax],
        "cd_k8_qps_pct": pct(cd8_q), "cd_k8_p99_pct": pct(cd8_p),
        "cp_k8_qps_pct": pct(cp8_q), "cp_k8_p99_pct": pct(cp8_p),
        "native_flash_ratio_median_of_medians": round(
            med["native-c1g"][0] / med["flash-c1g"][0], 2),
        "native_flash_ratio_paired": round(nf_q, 2),
        "budget_ratio_paired_per_seed": round(budget_ratio, 2),
        "budget_ratio_median_of_medians": round(
            med["flash-c1g"][0] / med["flash-c256"][0], 2),
        "reads": {f"{c}_k{k}": v for (c, k), v in reads.items()},
        "reads_ce_k1_pct": round((1 - reads[("C", 1)] / reads[("E", 1)]) * 100, 1),
        "reads_ce_k8_pct": round(
            abs(reads[("C", 8)] - reads[("E", 8)]) / reads[("E", 8)] * 100, 2),
        "hit_ratio_pct": hit,
        "service_rows": [
            {"config": name, "budget": budget,
             "qps": r_qps(float(svc[key]["qps_median"])),
             "p99_ms": r_ms(float(svc[key]["p99_ms_median"])),
             "recall": r_recall(float(svc[key]["recall_at_10_median"]))}
            for name, budget, key in rows],
    })
    # stage sums for text
    stats["stages_ms"] = {c: [round(v, 2) for v in sums[c]] for c in sums}
    stats["stage_totals_ms"] = {c: round(sum(sums[c]), 2) for c in sums}

    (WS / "stats-used-in-text.json").write_text(json.dumps(stats, indent=2))
    print(json.dumps(stats, indent=2))


if __name__ == "__main__":
    main()
