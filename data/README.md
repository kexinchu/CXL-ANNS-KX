# Frozen summary tables

These CSV files are the paper's aggregate measurements. Plot scripts in
`scripts/plot/` read only this directory and do not launch experiments.

| File | Used for |
|---|---|
| `frontier-closed.csv` | Closed-loop Recall@10 frontier |
| `frontier-closed-runs.csv` | Five repetitions behind each frontier point |
| `frontier-closed-demand-reads.csv` | Demand read counts and concurrency |
| `evaluation.csv` | Fetch, schedule, placement, cache sweep, original q2 curves |
| `motivation.csv` | Access-path latency |
| `load-openloop.csv` | Open-loop load / tail latency |
| `primary-q2.csv` | Earlier closed-loop q2 operating points |
| `t2i1m/*.csv` | T2I-1M fetch-policy and latency-stage figures |

Raw per-run logs are not stored in this repository.
