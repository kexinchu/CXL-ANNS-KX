#!/usr/bin/env python3
"""Validate and plot the complete vmem MPI scaling matrix."""

from __future__ import annotations

import argparse
import csv
import math
import statistics
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt


HEADER = [
    "tier",
    "algorithm",
    "profile",
    "processes",
    "trial",
    "readers",
    "writers",
    "iterations_per_rank",
    "duration_s",
    "read_ops",
    "write_ops",
    "reader_retries",
    "violations",
    "read_mops",
    "write_mops",
    "total_mops",
]
TIERS = ("ram", "ssd")
ALGORITHMS = ("seqlock", "rwlock", "rcu")
PROFILES = ("read-heavy", "balanced", "write-heavy")
PROCESSES = (2, 4, 8, 16, 32)
TRIALS = (1, 2, 3, 4, 5)

ALGORITHM_STYLE = {
    "seqlock": ("#3B6FB6", "o", "-", ""),
    "rwlock": ("#D9822B", "s", "--", "//"),
    "rcu": ("#778C43", "^", "-.", "xx"),
}
OP_STYLE = {
    "read": ("#3B6FB6", "o", "-"),
    "write": ("#D9822B", "s", "--"),
}
TIER_LABEL = {"ram": "RAM tier", "ssd": "SSD-cache tier"}
PROFILE_LABEL = {
    "read-heavy": "Read-heavy",
    "balanced": "Balanced",
    "write-heavy": "Write-heavy",
}
ALGORITHM_LABEL = {
    "seqlock": "Seqlock",
    "rwlock": "Writer-preferred RW lock",
    "rcu": "Double-buffer publish",
}


class ValidationError(ValueError):
    pass


def parse_int(row: dict[str, str], field: str, line: int) -> int:
    try:
        value = int(row[field], 10)
    except (ValueError, TypeError) as error:
        raise ValidationError(f"line {line}: invalid integer {field}") from error
    return value


def parse_float(row: dict[str, str], field: str, line: int) -> float:
    try:
        value = float(row[field])
    except (ValueError, TypeError) as error:
        raise ValidationError(f"line {line}: invalid float {field}") from error
    if not math.isfinite(value):
        raise ValidationError(f"line {line}: non-finite {field}")
    return value


def expected_writers(profile: str, processes: int) -> int:
    if profile == "read-heavy":
        return 1
    if profile == "balanced":
        return processes // 2
    return processes - 1


def close_enough(actual: float, expected: float) -> bool:
    return math.isclose(actual, expected, rel_tol=2e-7, abs_tol=2e-9)


def load_and_validate(path: Path) -> list[dict[str, object]]:
    try:
        source = path.open(newline="", encoding="utf-8")
    except OSError as error:
        raise ValidationError(f"cannot open {path}: {error}") from error

    with source:
        reader = csv.DictReader(source)
        if reader.fieldnames != HEADER:
            raise ValidationError("CSV header does not match the required schema")

        rows: list[dict[str, object]] = []
        seen: set[tuple[str, str, str, int, int]] = set()
        iteration_counts: set[int] = set()
        for line, raw in enumerate(reader, start=2):
            if None in raw or any(value is None for value in raw.values()):
                raise ValidationError(f"line {line}: malformed CSV row")
            tier = raw["tier"]
            algorithm = raw["algorithm"]
            profile = raw["profile"]
            if tier not in TIERS:
                raise ValidationError(f"line {line}: unknown tier {tier!r}")
            if algorithm not in ALGORITHMS:
                raise ValidationError(
                    f"line {line}: unknown algorithm {algorithm!r}"
                )
            if profile not in PROFILES:
                raise ValidationError(f"line {line}: unknown profile {profile!r}")

            processes = parse_int(raw, "processes", line)
            trial = parse_int(raw, "trial", line)
            readers = parse_int(raw, "readers", line)
            writers = parse_int(raw, "writers", line)
            iterations = parse_int(raw, "iterations_per_rank", line)
            read_ops = parse_int(raw, "read_ops", line)
            write_ops = parse_int(raw, "write_ops", line)
            retries = parse_int(raw, "reader_retries", line)
            violations = parse_int(raw, "violations", line)
            duration = parse_float(raw, "duration_s", line)
            read_mops = parse_float(raw, "read_mops", line)
            write_mops = parse_float(raw, "write_mops", line)
            total_mops = parse_float(raw, "total_mops", line)

            if processes not in PROCESSES or trial not in TRIALS:
                raise ValidationError(
                    f"line {line}: process count or trial is outside the grid"
                )
            expected_writer_count = expected_writers(profile, processes)
            if writers != expected_writer_count or readers != processes - writers:
                raise ValidationError(
                    f"line {line}: reader/writer roles do not match {profile}"
                )
            if iterations <= 0:
                raise ValidationError(f"line {line}: iterations must be positive")
            if read_ops != readers * iterations:
                raise ValidationError(f"line {line}: read operation count mismatch")
            if write_ops != writers * iterations:
                raise ValidationError(f"line {line}: write operation count mismatch")
            if retries < 0:
                raise ValidationError(f"line {line}: negative retry count")
            if violations != 0:
                raise ValidationError(f"line {line}: violations={violations}")
            if duration <= 0 or read_mops <= 0 or write_mops <= 0:
                raise ValidationError(
                    f"line {line}: duration and rates must be positive"
                )
            if not close_enough(read_mops, read_ops / duration / 1e6):
                raise ValidationError(f"line {line}: read rate is inconsistent")
            if not close_enough(write_mops, write_ops / duration / 1e6):
                raise ValidationError(f"line {line}: write rate is inconsistent")
            if not close_enough(total_mops, read_mops + write_mops):
                raise ValidationError(f"line {line}: total rate is inconsistent")

            key = (tier, algorithm, profile, processes, trial)
            if key in seen:
                raise ValidationError(f"line {line}: duplicate matrix point {key}")
            seen.add(key)
            iteration_counts.add(iterations)
            rows.append(
                {
                    "tier": tier,
                    "algorithm": algorithm,
                    "profile": profile,
                    "processes": processes,
                    "trial": trial,
                    "iterations": iterations,
                    "read_mops": read_mops,
                    "write_mops": write_mops,
                    "total_mops": total_mops,
                    "retries": retries,
                }
            )

    expected = {
        (tier, algorithm, profile, processes, trial)
        for tier in TIERS
        for algorithm in ALGORITHMS
        for profile in PROFILES
        for processes in PROCESSES
        for trial in TRIALS
    }
    if seen != expected:
        missing = expected - seen
        extra = seen - expected
        raise ValidationError(
            f"matrix mismatch: {len(missing)} missing, {len(extra)} extra"
        )
    if len(rows) != 450:
        raise ValidationError(f"expected 450 rows, got {len(rows)}")
    if len(iteration_counts) != 1:
        raise ValidationError("iterations_per_rank is not consistent")
    return rows


def median_series(
    rows: list[dict[str, object]],
    tier: str,
    algorithm: str,
    profile: str,
    metric: str,
) -> list[float]:
    return [
        statistics.median(
            float(row[metric])
            for row in rows
            if row["tier"] == tier
            and row["algorithm"] == algorithm
            and row["profile"] == profile
            and row["processes"] == processes
        )
        for processes in PROCESSES
    ]


def trial_summary_series(
    rows: list[dict[str, object]],
    tier: str,
    algorithm: str,
    profile: str,
    metric: str,
) -> tuple[list[float], list[float], list[float]]:
    medians: list[float] = []
    minimums: list[float] = []
    maximums: list[float] = []
    for processes in PROCESSES:
        values = [
            float(row[metric])
            for row in rows
            if row["tier"] == tier
            and row["algorithm"] == algorithm
            and row["profile"] == profile
            and row["processes"] == processes
        ]
        medians.append(statistics.median(values))
        minimums.append(min(values))
        maximums.append(max(values))
    return medians, minimums, maximums


def configure_axes(axis: plt.Axes, row: int, column: int) -> None:
    axis.set_xscale("log", base=2)
    axis.set_yscale("log")
    axis.set_xticks(PROCESSES, [str(value) for value in PROCESSES])
    axis.grid(True, which="major", color="#D9DDE3", linewidth=0.7)
    axis.grid(False, which="minor")
    axis.spines["top"].set_visible(False)
    axis.spines["right"].set_visible(False)
    axis.tick_params(colors="#3F4650", labelsize=8)
    if row == 1:
        axis.set_xlabel("MPI ranks", color="#252A31", fontsize=9)
    if column == 0:
        axis.set_ylabel("Total throughput (Mops/s)", color="#252A31", fontsize=9)


def make_rank_figure(
    rows: list[dict[str, object]], png: Path, pdf: Path
) -> None:
    iteration_label = f"{int(rows[0]['iterations']):,}"
    figure, axes = plt.subplots(
        2, 3, figsize=(12.4, 7.1), sharex=True, sharey=True
    )
    for row_index, tier in enumerate(TIERS):
        for column_index, profile in enumerate(PROFILES):
            axis = axes[row_index][column_index]
            for algorithm in ALGORITHMS:
                color, marker, linestyle, _ = ALGORITHM_STYLE[algorithm]
                medians, minimums, maximums = trial_summary_series(
                    rows, tier, algorithm, profile, "total_mops"
                )
                axis.fill_between(
                    PROCESSES,
                    minimums,
                    maximums,
                    color=color,
                    alpha=0.12,
                    linewidth=0,
                )
                axis.plot(
                    PROCESSES,
                    medians,
                    label=ALGORITHM_LABEL[algorithm],
                    color=color,
                    marker=marker,
                    linestyle=linestyle,
                    linewidth=1.8,
                    markersize=5,
                    markerfacecolor="white"
                    if algorithm == "rwlock"
                    else color,
                    markeredgewidth=1.1,
                )
            configure_axes(axis, row_index, column_index)
            axis.set_title(
                f"{TIER_LABEL[tier]} · {PROFILE_LABEL[profile]}",
                loc="left",
                fontsize=9.5,
                color="#252A31",
                pad=7,
            )

    handles, labels = axes[0][0].get_legend_handles_labels()
    figure.legend(
        handles,
        labels,
        loc="upper center",
        bbox_to_anchor=(0.5, 0.925),
        ncol=3,
        frameon=False,
        fontsize=9,
    )
    figure.suptitle(
        "vmem MPI total throughput by characterization and rank",
        x=0.06,
        y=0.985,
        ha="left",
        fontsize=15,
        fontweight="bold",
        color="#1D2228",
    )
    figure.text(
        0.06,
        0.946,
        f"Median with five-trial min-max band; "
        f"{iteration_label} operations per rank; "
        "all stable-snapshot violations must be zero",
        ha="left",
        fontsize=9,
        color="#5A626D",
    )
    figure.subplots_adjust(
        left=0.075, right=0.985, bottom=0.09, top=0.86, hspace=0.34, wspace=0.25
    )
    figure.savefig(png, dpi=180, facecolor="white")
    figure.savefig(pdf, facecolor="white")
    plt.close(figure)


def make_summary_figure(
    rows: list[dict[str, object]], png: Path, pdf: Path
) -> None:
    iteration_label = f"{int(rows[0]['iterations']):,}"
    figure, axes = plt.subplots(2, 3, figsize=(12.4, 7.1))
    x_positions = list(range(len(ALGORITHMS)))
    short_labels = ("Seqlock", "RW lock", "Publish")

    for row_index, tier in enumerate(TIERS):
        for column_index, profile in enumerate(PROFILES):
            axis = axes[row_index][column_index]
            medians: list[float] = []
            minimums: list[float] = []
            maximums: list[float] = []
            for algorithm in ALGORITHMS:
                algorithm_medians, algorithm_minimums, algorithm_maximums = (
                    trial_summary_series(
                        rows, tier, algorithm, profile, "total_mops"
                    )
                )
                medians.append(algorithm_medians[-1])
                minimums.append(algorithm_minimums[-1])
                maximums.append(algorithm_maximums[-1])

            lower_errors = [
                median - minimum
                for median, minimum in zip(medians, minimums)
            ]
            upper_errors = [
                maximum - median
                for median, maximum in zip(medians, maximums)
            ]
            colors = [ALGORITHM_STYLE[value][0] for value in ALGORITHMS]
            bars = axis.bar(
                x_positions,
                medians,
                color=colors,
                edgecolor="#252A31",
                linewidth=0.7,
                width=0.68,
                yerr=[lower_errors, upper_errors],
                capsize=3,
                error_kw={
                    "ecolor": "#3F4650",
                    "elinewidth": 0.9,
                    "capthick": 0.9,
                },
            )
            for bar, algorithm in zip(bars, ALGORITHMS):
                bar.set_hatch(ALGORITHM_STYLE[algorithm][3])

            largest = max(maximums)
            axis.set_ylim(0, largest * 1.24)
            axis.bar_label(
                bars,
                labels=[f"{value:.3g}" for value in medians],
                padding=5,
                fontsize=8,
                color="#252A31",
            )
            axis.set_xticks(x_positions, short_labels)
            axis.grid(True, axis="y", color="#D9DDE3", linewidth=0.7)
            axis.set_axisbelow(True)
            axis.spines["top"].set_visible(False)
            axis.spines["right"].set_visible(False)
            axis.tick_params(colors="#3F4650", labelsize=8)
            if column_index == 0:
                axis.set_ylabel(
                    "Total throughput (Mops/s)",
                    color="#252A31",
                    fontsize=9,
                )
            axis.set_title(
                f"{TIER_LABEL[tier]} · {PROFILE_LABEL[profile]}",
                loc="left",
                fontsize=9.5,
                color="#252A31",
                pad=7,
            )

    figure.suptitle(
        "vmem MPI algorithm throughput at 32 ranks",
        x=0.5,
        y=0.985,
        ha="center",
        fontsize=15,
        fontweight="bold",
        color="#1D2228",
    )
    figure.text(
        0.5,
        0.946,
        f"Median with five-trial min-max error bars; "
        f"{iteration_label} operations per rank; "
        "each panel uses its own zero-based linear scale",
        ha="center",
        fontsize=9,
        color="#5A626D",
    )
    figure.subplots_adjust(
        left=0.075,
        right=0.985,
        bottom=0.09,
        top=0.88,
        hspace=0.38,
        wspace=0.25,
    )
    figure.savefig(png, dpi=180, facecolor="white")
    figure.savefig(pdf, facecolor="white")
    plt.close(figure)


def make_balanced_figure(
    rows: list[dict[str, object]], png: Path, pdf: Path
) -> None:
    iteration_label = f"{int(rows[0]['iterations']):,}"
    figure, axes = plt.subplots(
        2, 3, figsize=(12.4, 7.1), sharex=True, sharey=True
    )
    for row_index, tier in enumerate(TIERS):
        for column_index, algorithm in enumerate(ALGORITHMS):
            axis = axes[row_index][column_index]
            for operation, metric in (
                ("read", "read_mops"),
                ("write", "write_mops"),
            ):
                color, marker, linestyle = OP_STYLE[operation]
                axis.plot(
                    PROCESSES,
                    median_series(
                        rows, tier, algorithm, "balanced", metric
                    ),
                    label=f"{operation} Mops/s",
                    color=color,
                    marker=marker,
                    linestyle=linestyle,
                    linewidth=1.8,
                    markersize=5,
                    markerfacecolor="white"
                    if operation == "write"
                    else color,
                    markeredgewidth=1.1,
                )
            configure_axes(axis, row_index, column_index)
            axis.set_title(
                f"{TIER_LABEL[tier]} · {ALGORITHM_LABEL[algorithm]}",
                loc="left",
                fontsize=9.5,
                color="#252A31",
                pad=7,
            )

    handles, labels = axes[0][0].get_legend_handles_labels()
    figure.legend(
        handles,
        labels,
        loc="upper center",
        bbox_to_anchor=(0.5, 0.925),
        ncol=2,
        frameon=False,
        fontsize=9,
    )
    figure.suptitle(
        "vmem MPI balanced-profile read and write rates",
        x=0.06,
        y=0.985,
        ha="left",
        fontsize=15,
        fontweight="bold",
        color="#1D2228",
    )
    figure.text(
        0.06,
        0.946,
        "Equal reader and writer ranks; five trials per point; "
        f"{iteration_label} operations per rank; "
        "read/write curves overlap because "
        "operation counts are equal",
        ha="left",
        fontsize=8.5,
        color="#5A626D",
    )
    figure.subplots_adjust(
        left=0.075, right=0.985, bottom=0.09, top=0.86, hspace=0.34, wspace=0.25
    )
    figure.savefig(png, dpi=180, facecolor="white")
    figure.savefig(pdf, facecolor="white")
    plt.close(figure)


def output_path(value: str) -> Path:
    path = Path(value)
    if not path.parent.is_dir():
        raise argparse.ArgumentTypeError(
            f"output directory does not exist: {path.parent}"
        )
    return path


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument("input", type=Path)
    parser.add_argument("--rank-png", required=True, type=output_path)
    parser.add_argument("--rank-pdf", required=True, type=output_path)
    parser.add_argument("--summary-png", required=True, type=output_path)
    parser.add_argument("--summary-pdf", required=True, type=output_path)
    parser.add_argument("--balanced-png", required=True, type=output_path)
    parser.add_argument("--balanced-pdf", required=True, type=output_path)
    return parser.parse_args()


def main() -> int:
    arguments = parse_args()
    outputs = (
        arguments.rank_png,
        arguments.rank_pdf,
        arguments.summary_png,
        arguments.summary_pdf,
        arguments.balanced_png,
        arguments.balanced_pdf,
    )
    if len(set(outputs)) != len(outputs):
        print("ERROR: output paths must be distinct", file=sys.stderr)
        return 2
    try:
        rows = load_and_validate(arguments.input)
        make_rank_figure(rows, arguments.rank_png, arguments.rank_pdf)
        make_summary_figure(
            rows, arguments.summary_png, arguments.summary_pdf
        )
        make_balanced_figure(
            rows, arguments.balanced_png, arguments.balanced_pdf
        )
    except (ValidationError, OSError, RuntimeError) as error:
        for output in outputs:
            try:
                output.unlink(missing_ok=True)
            except OSError:
                pass
        print(f"ERROR: {error}", file=sys.stderr)
        return 2
    print(
        f"PASS: validated {len(rows)} rows and wrote three PNG/PDF figures",
        file=sys.stderr,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
