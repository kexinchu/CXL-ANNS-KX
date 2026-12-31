#!/usr/bin/env python3
"""Render the reviewed vmem mmap latency sweep as a static scaling figure."""

from __future__ import annotations

import argparse
import csv
import math
import statistics
import sys
from pathlib import Path


EXPECTED_SIZES = (4096, 16384, 65536, 262144, 1048576, 2097152)
EXPECTED_SAMPLES = 11
SERIES = {
    "ram_hot_read": {
        "label": "RAM hot read",
        "tier": "ram",
        "color": "#2F6FAE",
        "linestyle": "-",
        "marker": "o",
        "fill": "#2F6FAE",
    },
    "ram_cold_fault_read": {
        "label": "RAM cold fault + read",
        "tier": "ram",
        "color": "#2F6FAE",
        "linestyle": "--",
        "marker": "^",
        "fill": "white",
    },
    "ssd_cache_hot_read": {
        "label": "SSD cache hot read",
        "tier": "ssd",
        "color": "#D97706",
        "linestyle": "-",
        "marker": "s",
        "fill": "#D97706",
    },
    "ssd_cold_fault_read": {
        "label": "SSD cold fault + read",
        "tier": "ssd",
        "color": "#D97706",
        "linestyle": "--",
        "marker": "D",
        "fill": "white",
    },
}
BOUNDED_METRICS = {
    "ssd_cached_write": {"tier": "ssd", "sizes": (4096,)},
    "ssd_fsync": {"tier": "ssd", "sizes": (4096,)},
}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Plot median vmem mmap latency by transfer size."
    )
    parser.add_argument("--input", required=True, type=Path)
    parser.add_argument("--png", required=True, type=Path)
    parser.add_argument("--pdf", required=True, type=Path)
    return parser.parse_args()


def load_medians(path: Path) -> dict[str, list[float]]:
    grouped: dict[
        tuple[str, int], list[tuple[int, float, float]]
    ] = {}
    required = {
        "metric",
        "tier",
        "size_bytes",
        "sample",
        "latency_us",
        "bandwidth_mib_s",
    }

    with path.open(newline="", encoding="utf-8") as source:
        reader = csv.DictReader(source)
        if reader.fieldnames is None or set(reader.fieldnames) != required:
            raise ValueError(
                "CSV header must be "
                "metric,tier,size_bytes,sample,latency_us,bandwidth_mib_s"
            )
        for line_number, row in enumerate(reader, start=2):
            if None in row or any(value is None for value in row.values()):
                raise ValueError(
                    f"line {line_number}: wrong CSV field count"
                )
            metric = row["metric"]
            if metric in SERIES:
                expected_tier = SERIES[metric]["tier"]
                expected_sizes = EXPECTED_SIZES
            elif metric in BOUNDED_METRICS:
                expected_tier = BOUNDED_METRICS[metric]["tier"]
                expected_sizes = BOUNDED_METRICS[metric]["sizes"]
            else:
                raise ValueError(
                    f"line {line_number}: unexpected metric {metric}"
                )
            try:
                size = int(row["size_bytes"])
                sample = int(row["sample"])
                latency = float(row["latency_us"])
                bandwidth = float(row["bandwidth_mib_s"])
            except ValueError as error:
                raise ValueError(
                    f"line {line_number}: invalid numeric field"
                ) from error
            if row["tier"] != expected_tier:
                raise ValueError(
                    f"line {line_number}: {metric} has wrong tier"
                )
            if size not in expected_sizes:
                raise ValueError(
                    f"line {line_number}: unexpected size {size}"
                )
            if (
                sample < 1
                or sample > EXPECTED_SAMPLES
                or not math.isfinite(latency)
                or latency <= 0.0
                or not math.isfinite(bandwidth)
                or bandwidth <= 0.0
            ):
                raise ValueError(
                    f"line {line_number}: invalid sample measurement"
                )
            grouped.setdefault((metric, size), []).append(
                (sample, latency, bandwidth)
            )

    medians: dict[str, list[float]] = {}
    expected_groups = {
        **{metric: EXPECTED_SIZES for metric in SERIES},
        **{
            metric: values["sizes"]
            for metric, values in BOUNDED_METRICS.items()
        },
    }
    for metric, sizes in expected_groups.items():
        if metric in SERIES:
            medians[metric] = []
        for size in sizes:
            samples = grouped.get((metric, size), [])
            observed_ids = sorted(sample for sample, _, _ in samples)
            if (
                len(samples) != EXPECTED_SAMPLES
                or observed_ids != list(range(1, EXPECTED_SAMPLES + 1))
            ):
                raise ValueError(
                    f"{metric} size {size}: expected 11 samples, "
                    f"found {len(samples)}"
                )
            if metric in SERIES:
                medians[metric].append(
                    statistics.median(
                        latency for _, latency, _ in samples
                    )
                )
    return medians


def render(
    medians: dict[str, list[float]], png_path: Path, pdf_path: Path
) -> None:
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    plt.rcParams.update(
        {
            "font.family": "DejaVu Sans",
            "font.size": 10,
            "axes.titlesize": 14,
            "axes.labelsize": 11,
            "axes.edgecolor": "#3F4650",
            "axes.linewidth": 0.9,
            "xtick.color": "#3F4650",
            "ytick.color": "#3F4650",
            "text.color": "#20252B",
        }
    )
    figure, axis = plt.subplots(figsize=(8.2, 4.8), dpi=180)
    figure.patch.set_facecolor("white")
    axis.set_facecolor("#FCFCFD")

    for metric, style in SERIES.items():
        axis.plot(
            EXPECTED_SIZES,
            medians[metric],
            label=style["label"],
            color=style["color"],
            linestyle=style["linestyle"],
            linewidth=1.9,
            marker=style["marker"],
            markersize=6.0,
            markerfacecolor=style["fill"],
            markeredgecolor=style["color"],
            markeredgewidth=1.3,
        )

    axis.set_xscale("log", base=2)
    axis.set_yscale("log")
    axis.set_xticks(EXPECTED_SIZES)
    axis.set_xticklabels(("4K", "16K", "64K", "256K", "1M", "2M"))
    axis.set_xlabel("Transfer Size (Bytes)")
    axis.set_ylabel("Median Latency (\N{MICRO SIGN}s)")
    axis.set_title("vmem0 Read Latency Scaling", loc="left", pad=29)
    axis.text(
        0.0,
        1.025,
        "d8-backed /dev/vmem0 \N{BULLET} 11 samples per point "
        "\N{BULLET} prefetch off for cold paths",
        transform=axis.transAxes,
        fontsize=9,
        color="#5D6672",
        va="bottom",
    )
    axis.grid(True, which="major", color="#D9DDE3", linewidth=0.8)
    axis.grid(
        True,
        which="minor",
        color="#ECEEF1",
        linewidth=0.55,
        linestyle=":",
    )
    axis.spines["top"].set_visible(False)
    axis.spines["right"].set_visible(False)
    axis.legend(
        loc="upper left",
        bbox_to_anchor=(0.0, 0.985),
        frameon=True,
        framealpha=1.0,
        facecolor="white",
        edgecolor="#D2D6DC",
        ncol=2,
        fontsize=9,
        columnspacing=1.5,
        handlelength=2.6,
    )
    figure.text(
        0.09,
        0.018,
        "Cold = first scan of fresh tier-backed stripes; hot = repeated scan "
        "of an already faulted mapping. Source: live vmem benchmark.",
        fontsize=7.8,
        color="#5D6672",
    )
    figure.subplots_adjust(left=0.105, right=0.985, top=0.82, bottom=0.19)

    figure.savefig(png_path, dpi=180, facecolor="white")
    figure.savefig(pdf_path, facecolor="white")
    plt.close(figure)


def main() -> int:
    args = parse_args()
    try:
        medians = load_medians(args.input)
        if args.png.resolve() == args.pdf.resolve():
            raise ValueError("PNG and PDF output paths must differ")
        for output in (args.png, args.pdf):
            if not output.parent.is_dir():
                raise ValueError(
                    f"output directory does not exist: {output.parent}"
                )
        render(medians, args.png, args.pdf)
    except (OSError, ValueError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
