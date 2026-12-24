"""Recompute Figure 6 from the 315 measured repetitions, without a device."""

import csv
import random
from pathlib import Path
from statistics import median
from tempfile import TemporaryDirectory

import numpy as np

from plot_frontier import CONFIG, ROOT, STYLE, load_curves

EVIDENCE = ROOT / "evidence"
AGGREGATE = EVIDENCE / "frontier-closed.csv"


def test_frontier_replay():
    curves = load_curves(AGGREGATE)
    with (EVIDENCE / "frontier-closed-runs.csv").open() as stream:
        runs = list(csv.DictReader(stream))
    assert len(runs) == 315
    assert len({r["trial"] for r in runs}) == 45
    rng = random.Random(20260904)
    draws = np.array([[rng.randrange(5) for _ in range(5)] for _ in range(10000)])
    fields = {
        "qps": "qps",
        "recall_at_10": "recall",
        "mean_latency_ms": "mean_ms",
        "p99_latency_ms": "p99_ms",
        "reads_per_query": "reads_per_query",
    }
    for dataset, (cap, *_) in CONFIG.items():
        selected = [r for r in runs if r["dataset"] == dataset]
        assert len(selected) == 105
        assert len({(r["gt_sha"], r["query_sha"]) for r in selected}) == 1
        # Synchronous Demand, batched CommitANN and PipeANN have distinct binaries.
        assert len({r["exec_sha"] for r in selected}) == 3
        for system in STYLE:
            assert len({r["exec_sha"] for r in selected if r["system"] == system}) == 1
        assert all(
            int(r["cap_mib"]) == cap
            and 0 < float(r["peak_mib"]) <= cap
            and 0 < float(r["rss_mib"]) <= cap
            and int(r["nq"]) == 10000
            for r in selected
        )
        for system in STYLE:
            for point in curves[dataset, system]:
                group = sorted(
                    (
                        r
                        for r in selected
                        if r["system"] == system and r["L"] == point["L"]
                    ),
                    key=lambda r: int(r["repeat"]),
                )
                assert [int(r["repeat"]) for r in group] == list(range(5))
                assert float(point["min_recall"]) == min(
                    float(r["recall"]) for r in group
                )
                for column, field in fields.items():
                    data = [float(r[field]) for r in group]
                    # Order statistics of each 5-element resample give its median.
                    boot = np.sort(np.array(data)[draws], axis=1)[:, 2]
                    low, high = np.quantile(boot, [0.025, 0.975], method="higher")
                    assert float(point[column + "_median"]) == median(data)
                    assert float(point[column + "_ci_low"]) == low
                    assert float(point[column + "_ci_high"]) == high
        for point in curves[dataset, "CommitANN"]:
            controls = [
                r for r in selected if r["system"] != "PipeANN" and r["L"] == point["L"]
            ]
            assert (
                len({(r["result_sha256"], r["reads_per_query"]) for r in controls}) == 1
            )


def test_demand_is_synchronous():
    with (EVIDENCE / "frontier-closed-demand-reads.csv").open() as stream:
        direct = {(r["trial"], r["L"]): r for r in csv.DictReader(stream)}
    with (EVIDENCE / "frontier-closed-runs.csv").open() as stream:
        demand = [r for r in csv.DictReader(stream) if r["system"] == "Demand"]
    assert len(direct) == len(demand) == 105
    for row in demand:
        info = direct.pop((row["trial"], row["L"]))
        assert info["slots"] == info["qd_per_worker"] == "1"
        assert int(info["page_bytes"]) == 4096
        assert int(info["queries"]) == int(row["nq"]) == 10000
        assert int(info["pread_pages"]) / 10000 == float(row["reads_per_query"])
        assert int(info["scored"]) == 10000 * CONFIG[row["dataset"]][2]
    assert not direct


def test_refuse_partial_and_mismatched_sweeps():
    with AGGREGATE.open() as stream:
        rows = list(csv.DictReader(stream))
    with TemporaryDirectory() as directory:
        path = Path(directory) / "subset.csv"
        for invalid in (
            rows[:-1],
            [rows[1], *rows[1:]],
            [dict(rows[0], repeats="4"), *rows[1:]],
            [dict(rows[0], memory_mib="8192"), *rows[1:]],
            [dict(r, min_recall="0.5") if r["anchor"] == "1" else r for r in rows],
        ):
            with path.open("w", newline="") as stream:
                writer = csv.DictWriter(stream, fieldnames=rows[0].keys())
                writer.writeheader()
                writer.writerows(invalid)
            try:
                load_curves(path)
            except ValueError:
                continue
            raise AssertionError("Invalid sweep accepted")


if __name__ == "__main__":
    test_frontier_replay()
    test_demand_is_synchronous()
    test_refuse_partial_and_mismatched_sweeps()
    print("PASS: 315 trials, 63 points, shared input IDs, medians and intervals.")
