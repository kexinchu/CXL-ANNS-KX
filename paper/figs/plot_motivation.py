#!/usr/bin/env python3
"""Draw the measured Motivation latency and admission figures."""
from __future__ import annotations

from pathlib import Path

import matplotlib as mpl
import matplotlib.pyplot as plt
import numpy as np
from matplotlib.patches import Patch

OUT = Path(__file__).resolve().parent
mpl.rcParams.update(
    {
        "font.family": "serif",
        "font.size": 14,
        "axes.labelsize": 14,
        "axes.titlesize": 14,
        "xtick.labelsize":13,
        "ytick.labelsize": 13,
        "legend.fontsize": 12,
        "pdf.fonttype": 42,
        "ps.fonttype": 42,
        "pdf.use14corefonts": False,
        "text.usetex": False,
        "axes.linewidth": 0.7,
        "xtick.major.width": 0.6,
        "ytick.major.width": 0.6,
    }
)

C_DARK = "#7a7a7a"
C_MID = "#5a5a5a"
C_LIGHT = "#d4d4d4"
C_ACCENT = "#2c5aa0"
C_WARM = "#b85c38"


def style_ax(ax):
    ax.spines["top"].set_visible(False)
    ax.spines["right"].set_visible(False)
    ax.tick_params(direction="out", length=3)


def fig3_cliff():
    # p50 ns/item from probe_item_cliff 2026-09-02b.
    # CXL-DRAM hit = dax0.0 clflush+load; Flash fill = vmem0 cache miss.
    datasets = ["LAION-10M", "T2I-10M"]
    dram_us = np.array([0.666, 0.281])
    ssd_us = np.array([88.713, 88.841])
    x = np.arange(len(datasets))
    w = 0.36

    fig, ax = plt.subplots(figsize=(6.4*0.8, 4.8*0.5))
    ax.tick_params(labelsize=12)
    ax.xaxis.label.set_size(12)
    ax.yaxis.label.set_size(12)
    b0 = ax.bar(
        x - w / 2,
        dram_us,
        width=w,
        color=C_LIGHT,
        edgecolor="black",
        linewidth=0.8,
        label="CXL-DRAM hit",
        zorder=3,
        rasterized=False,
    )
    b1 = ax.bar(
        x + w / 2,
        ssd_us,
        width=w,
        color=C_DARK,
        edgecolor="black",
        linewidth=0.8,
        label="Flash fill",
        zorder=3,
        rasterized=False,
    )
    ax.set_yscale("log")
    ax.set_xticks(x)
    ax.set_xticklabels(datasets)
    ax.set_ylabel(r"Latency ($\mu$s / item)")
    ax.set_ylim(0.08, 400)
    ax.yaxis.set_major_formatter(mpl.ticker.FuncFormatter(lambda v, _p: f"{v:g}"))
    ax.legend(frameon=False, loc="upper left", fontsize=12, ncol=2, bbox_to_anchor=(0.1, 1.1))
    for bar, val in zip(b0, dram_us):
        ax.text(
            bar.get_x() + bar.get_width() / 2,
            val * 1.25,
            f"{val:.2f}",
            ha="center",
            va="bottom",
            fontsize=11,
        )
    for bar, val in zip(b1, ssd_us):
        ax.text(
            bar.get_x() + bar.get_width() / 2,
            val * 1.12,
            f"{val:.2f}",
            ha="center",
            va="bottom",
            fontsize=11,
        )
    style_ax(ax)
    fig.tight_layout(pad=0.35)
    fig.savefig(
        OUT / "mot-cliff.pdf",
        format="pdf",
        bbox_inches="tight",
        pad_inches=0.03,
        dpi=600,
        metadata={"Creator": "matplotlib vector"},
    )
    plt.close(fig)
    print("wrote", OUT / "mot-cliff.pdf")


def fig4_pathology():
    """Two single-column PDFs: spatial admission, then semantic prefetch."""
    rec_qps, page_qps = 33.5, 9.3
    rec_nand, page_nand = 9.858, 36.493
    qps = np.array([25.9, 21.0, 15.2, 5.0])
    names = ["None", "1", "2", "8"]
    prec = ["", "82%", "68%", "29%"]

    fig4_rc = {
        "font.size": 14,
        "axes.labelsize": 14,
        "axes.titlesize": 14,
        "xtick.labelsize": 13,
        "ytick.labelsize": 13,
        "legend.fontsize": 12,
    }
    save = dict(
        format="pdf",
        bbox_inches="tight",
        pad_inches=0.02,
        metadata={"Creator": "matplotlib vector"},
    )

    with mpl.rc_context(fig4_rc):
        fig, ax = plt.subplots(figsize=(6.4*0.6, 4.8*0.55))
        qps_scale = rec_qps
        nand_scale = page_nand
        h = 0.38
        y_qps_rec, y_qps_page = 3.05, 2.52
        y_nand_rec, y_nand_page = 1.18, 0.65
        ax.barh(
            y_qps_rec, rec_qps / qps_scale, height=h,
            color=C_LIGHT, edgecolor="black", linewidth=0.7, zorder=3,
        )
        ax.barh(
            y_qps_page, page_qps / qps_scale, height=h,
            color=C_DARK, edgecolor="black", linewidth=0.7, zorder=3,
        )
        ax.barh(
            y_nand_rec, rec_nand / nand_scale, height=h,
            color=C_LIGHT, edgecolor="black", linewidth=0.7, zorder=3,
        )
        ax.barh(
            y_nand_page, page_nand / nand_scale, height=h,
            color=C_DARK, edgecolor="black", linewidth=0.7, zorder=3,
        )
        # ax.barh(
        #     y_nand_page, (page_nand - rec_nand) / nand_scale, height=h,
        #     left=rec_nand / nand_scale,
        #     color=C_DARK, edgecolor="black", linewidth=0.7, hatch="////",
        #     zorder=3,
        # )
        ax.text(rec_qps / qps_scale + 0.04, y_qps_rec, "33.5", va="center", fontsize=13)
        ax.text(page_qps / qps_scale + 0.04, y_qps_page, "9.3", va="center", fontsize=13)
        ax.text(rec_nand / nand_scale + 0.04, y_nand_rec, "9.9k", va="center", fontsize=13)
        ax.text(1.04, y_nand_page, "36.5k", va="center", fontsize=13)
        ax.set_yticks([(y_qps_rec + y_qps_page) / 2, (y_nand_rec + y_nand_page) / 2])
        ax.set_yticklabels(["QPS", "NAND"])
        ax.set_xlim(0, 1.38)
        ax.set_xticks([])
        ax.set_ylim(0.0, 3.55)
        ax.legend(
            handles=[
                Patch(facecolor=C_LIGHT, edgecolor="black", linewidth=0.6, label="Fine-grained"),
                Patch(facecolor=C_DARK, edgecolor="black", linewidth=0.6, label="Coarse (16 KB)"),
            ],
            loc="upper left",
            frameon=False,
            ncol=2,
            bbox_to_anchor=(-0.24, 1.15),
            handlelength=1.1,
            borderaxespad=0.1,
            fontsize=13,
        )
        style_ax(ax)
        ax.spines["bottom"].set_visible(False)
        # Line stops just under the NAND bars; whitespace below is not stroked.
        ax.spines["left"].set_bounds(0.40, 3.32)
        admission_out = OUT / "mot-pathology-admission.pdf"
        fig.savefig(admission_out, **save)
        plt.close(fig)

        fig, ax = plt.subplots(figsize=(6.4*0.6, 4.8*0.5))
        x = np.arange(len(names))
        colors = [C_LIGHT, "#b5b5b5", "#969696", C_DARK]
        bars = ax.bar(
            x, qps, width=0.62, color=colors, edgecolor="black", linewidth=0.7, zorder=3,
        )
        for bar, val in zip(bars, qps):
            ax.text(
                bar.get_x() + bar.get_width() / 2,
                val + 0.6,
                f"{val:.1f}",
                ha="center",
                va="bottom",
                fontsize=13,
            )
        ax.set_xticks(x)
        ax.set_xticklabels(
            [n if p == "" else f"{n}\n{p}" for n, p in zip(names, prec)]
        )
        ax.set_ylabel("QPS")
        ax.set_ylim(0, 38)
        ax.set_yticks([0, 10, 20, 30])
        # Spine continues a little past 30; it does not run to the axes top.
        ax.spines["left"].set_bounds(0, 33)
        # ax.set_title("(b) Semantic fetch amplification", loc="left", pad=3)
        style_ax(ax)
        prefetch_out = OUT / "mot-pathology-prefetch.pdf"
        fig.savefig(prefetch_out, **save)
        plt.close(fig)

    print("wrote", admission_out)
    print("wrote", prefetch_out)


if __name__ == "__main__":
    fig3_cliff()
    fig4_pathology()
