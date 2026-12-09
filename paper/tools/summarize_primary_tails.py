#!/usr/bin/env python3
"""Summarize archived primary-run latency arrays without running experiments."""

import argparse
import csv
import hashlib
import json
from pathlib import Path
import statistics

import numpy as np


PAPER = Path(__file__).resolve().parents[1]


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def write_csv(path, rows):
    with path.open("w", newline="") as output:
        writer = csv.DictWriter(output, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def summarize(run_root, out_dir):
    primary_path = PAPER / "evidence/primary-q2.csv"
    source_path = PAPER / "evidence/source-manifest.anonymous.json"
    primary = list(csv.DictReader(primary_path.open()))
    sources = {r["run_id"]: r for r in json.loads(source_path.read_text())["records"]}
    runs, summary, lineage, unavailable = [], [], [], []
    for point in primary:
        selected = []
        ids = point["run_ids"].split(";")
        if len(ids) != 5:
            raise ValueError("Primary points must contain five archived runs")
        for run_id in ids:
            source = sources[run_id]
            relative = Path(point["dataset"]) / source["campaign_tag"] / "q2" / run_id
            record_path = run_root / "accepted" / relative / "run.json"
            record_hash = sha256(record_path)
            if record_hash != source["run_json_sha256"]:
                raise ValueError(f"Changed archived record: {run_id}")
            record = json.loads(record_path.read_text())
            trace = run_root / "raw" / relative / "trace"
            latency_path = trace / "latency_ns.u64"
            if not latency_path.exists():
                unavailable.append({"run_id": run_id, "system": point["system"],
                                    "reason": "No archived per-query latency array"})
                continue
            latency_hash = sha256(latency_path)
            query_hash = sha256(trace / "query_ids.u32")
            if latency_hash != record["sidecars"]["latency_ns_sha256"]:
                raise ValueError(f"Changed latency array: {run_id}")
            if query_hash != record["sidecars"]["query_ids_sha256"]:
                raise ValueError(f"Changed query IDs: {run_id}")
            ns = np.fromfile(latency_path, dtype="<u8")
            count = int(record["nq"])
            if len(ns) != count or count != 10000 or not np.all(ns > 0):
                raise ValueError(f"Invalid latency count or value: {run_id}")
            row = {"dataset": point["dataset"], "system": point["system"],
                   "L": int(point["L"]), "run_id": run_id, "nq": count,
                   "p999_ms": float(np.percentile(ns / 1e6, 99.9, method="linear")),
                   "maximum_s": float(ns.max() / 1e9),
                   "queries_over_1s": int(np.count_nonzero(ns > 1_000_000_000))}
            selected.append(row)
            runs.append(row)
            lineage.append({"run_id": run_id, "record_sha256": record_hash,
                            "latency_ns_sha256": latency_hash,
                            "query_ids_sha256": query_hash})
        if not selected:
            continue
        if len(selected) != 5:
            raise ValueError(f"Incomplete tail point: {point['dataset']}, {point['system']}")
        summary.append({
            "dataset": point["dataset"], "system": point["system"],
            "L": int(point["L"]), "runs": 5, "queries_per_run": 10000,
            "p999_ms_median": statistics.median(r["p999_ms"] for r in selected),
            "maximum_s_min": min(r["maximum_s"] for r in selected),
            "maximum_s_max": max(r["maximum_s"] for r in selected),
            "queries_over_1s_min": min(r["queries_over_1s"] for r in selected),
            "queries_over_1s_max": max(r["queries_over_1s"] for r in selected),
            "run_ids": ";".join(r["run_id"] for r in selected)})
    if len(runs) != 30 or len(summary) != 6:
        raise ValueError("Expected the six internal primary points and 30 archived runs")
    if len(unavailable) != 15 or any(r["system"] != "pipeann" for r in unavailable):
        raise ValueError("Unexpected missing latency arrays; review evidence scope")
    out_dir.mkdir(parents=True, exist_ok=True)
    write_csv(out_dir / "primary-tail-runs.csv", runs)
    write_csv(out_dir / "primary-tail-summary.csv", summary)
    provenance = {
        "analysis": "Offline recomputation of archived primary-run latency arrays",
        "new_experiments": False, "runs": 30, "queries": 300000,
        "percentile_method": "Per-run numpy.percentile(method='linear'); median over five runs",
        "maximum_and_count_method": "Minimum and maximum across five run-level values; not confidence intervals",
        "tail_threshold": "Strictly greater than 1 second",
        "scope": "Cold closed-loop internal primary points; separate from open-loop load measurements",
        "input_hashes": {"primary-q2.csv": sha256(primary_path),
                         "source-manifest.anonymous.json": sha256(source_path)},
        "records": lineage, "unavailable": unavailable}
    (out_dir / "primary-tail-provenance.json").write_text(json.dumps(provenance, indent=2) + "\n")
    for row in summary:
        print({key: value for key, value in row.items() if key != "run_ids"})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run-root", type=Path,
                        default=PAPER.parent / ".worktrees/eval-flashanns-10m/results/eval/flashanns")
    parser.add_argument("--out-dir", type=Path, default=PAPER / "evidence")
    args = parser.parse_args()
    summarize(args.run_root, args.out_dir)
