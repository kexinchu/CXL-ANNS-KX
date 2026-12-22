# W3 迷你批 1 — 逐段替换文本（已应用 2026-12-22；W3-3 撤销）

执行记录：W3-0（3 处）、W3-1、W3-2、W3-4 已应用并编译通过（18 页）。**W3-3 撤销**：目标段（CXL 开环 λ0 "sustains…without saturating"）已被 owner 并行的 E3/NVMe io_uring 实验替换（新 §6.5 + 新 fig:eval-load + 新 tab:eval-load），原句不复存在；其尾部数据（maxima 25–124 s）随旧实验退出正文，如需保留走 W3-5 supplementary。W3-4 相应适配：保留 owner 改的 sec:design-schedule 引用；范围声明收敛为 "persist under both pool organizations"（开环复现声明随旧实验撤除）。
遗留旗标：motivation tab:mot-placement 的 Flash-backed CXL 行仍引用旧 CXL 开环数（T2I 368.9 unsaturated@1.25λ0 [M]、LAION 424.3@1.25λ0 [M]，λ0=295.34/406.01），其支撑实验已不在 §6.5——需 owner 决定该行数据的锚点（保留为 motivation 测量 / 移 supplementary / 换新 NVMe 数）。

日期：2026-12-22。范围：main.tex（摘要）、intro.tex、conclusion.tex、eval.tex（§6.2/§6.4/§6.5）、discussion.tex。
数据来源：/mnt/data/CommitANN-fixed-budget-audit.zip 内五份 CSV（只读，未复跑 audit、未新测）；Demand=16 copy worker 为 owner 事实（2026-12-21）。

## 数值出处（句→格）

| 句中数值 | 出处（audit CSV） |
|---|---|
| q2 CPU 36.714→28.249 / 7.563→4.166 / 40.094→40.025 ms | closed.csv q2 行 `process_cpu_ms_per_query_median` |
| q2 P99 46.52→35.24 / 10.45→8.35 / 49.27→34.04 | closed.csv q2 `p99_logged_ms_median` |
| q2 P99.9 126.89→225.75 / 205.01→272.40 | closed.csv q2 `p999_ms_median` |
| q2 超半窗恰 8 条（min/med/max=8/8/8）、Demand 0、YFCC 0 | closed.csv q2 `over_half_wall_*` |
| q3_t8 CPU 22.730→27.976 / 3.998→4.200 / 31.006→39.742（wise-only→flashanns） | closed.csv q3_t8 `process_cpu_ms_per_query_median`（+23.1/+5.1/+28.2%） |
| q3_t8 超半窗恰 8 条（两系统 min/med/max 全为 8，T2I/LAION；YFCC 0） | closed.csv q3_t8 `over_half_wall_*` |
| slowest-8 占比 44.43/44.64（T2I）、46.44/45.70（LAION）→ 44–46% | closed.csv q3_t8 `slowest8_share_pct_median` |
| 开环 T2I 369.175 offered→368.87 完成、P99 77.66 | open.csv t2i flashanns |
| 开环单次最大中位：T2I 24.87–124.21 s、LAION 22.11–91.89 s（flashanns）；wise-only 24.63–123.02 s、22.14–91.84 s（对称）；YFCC ≤4.28 s | open.csv 全部行 `max_ms_median` |
| 开环最轻载 P99 142.09（T2I flashanns，五个速率中最高） | open.csv t2i flashanns `p99_ms_median` |
| 开环 1.25λ0 YFCC/LAION：3666.51/507.51 offered → 3007.99/424.30 完成，P99 593.17/3794.83 ms | open.csv yfcc/laion flashanns |

对称性检查：开环极端最大值 wise-only ≈ flashanns（两内部系统共有）→ §6.5 用 "under both" 表述；PipeANN 开环行不在包内 CSV，故 S3 只作内部两系统的对称陈述，不涉及 PipeANN。

## W3-0 · 让步句连锁修正（3 处，删 "and copy workers"）

### ① main.tex 摘要
**original**：
```
\sys{} delivers $1.83$--$2.45\times$ the throughput of demand fetching at matched recall and equal search threads, using more active-query slots and copy workers.
```
**new**：
```
\sys{} delivers $1.83$--$2.45\times$ the throughput of demand fetching at matched recall and equal search threads, using more active-query slots.
```

### ② intro.tex bullet 3
**original**：
```
At matched recall and equal search-thread count, using more active-query slots and copy workers, \sys{} achieves $1.83$--$2.45\times$ the throughput of synchronous demand fetching,
```
**new**：
```
At matched recall and equal search-thread count, using more active-query slots, \sys{} achieves $1.83$--$2.45\times$ the throughput of synchronous demand fetching,
```

### ③ conclusion.tex
**original**：
```
it delivers $1.83$--$2.45\times$ the throughput of demand fetching at matched recall and equal search threads, using more active-query slots and copy workers.
```
**new**：
```
it delivers $1.83$--$2.45\times$ the throughput of demand fetching at matched recall and equal search threads, using more active-query slots.
```

## W3-1 · §6.2 Comparison with demand fetching 段整体替换（eval.tex:100）

**original**：
```
\paragraph{Comparison with demand fetching.}
\sys{} achieves $1.83$--$2.45\times$ the throughput of Demand at the primary recall targets while preserving identical candidates and recall (Figure~\ref{fig:eval-main}). Under closed-loop execution, mean latency falls on T2I-10M and YFCC-10M and rises slightly on LAION-10M, from 35.0 to 37.8\,ms, tracking the ratio of active queries to throughput.
```
**new**：
```
\paragraph{Comparison with demand fetching.}
\sys{} achieves $1.83$--$2.45\times$ the throughput of Demand at the primary recall targets while preserving identical candidates and recall (Figure~\ref{fig:eval-main}). The two configurations share the same copy-worker budget of 16 and differ in organization: Demand runs one active slot per search worker, submits the selected list after traversal, and waits for all required pages before scoring, whereas \sys{} runs two slots per search worker with a shared copy pool and one-pass scoring; the ratio therefore compares complete configurations. Per completed query, process CPU time over the full command window, including startup and shutdown, does not increase: 36.7 to 28.2\,ms on T2I-10M, 7.6 to 4.2\,ms on YFCC-10M, and 40.1 to 40.0\,ms on LAION-10M. Under closed-loop execution, mean latency falls on T2I-10M and YFCC-10M and rises slightly on LAION-10M, from 35.0 to 37.8\,ms, tracking the ratio of active queries to throughput. Median P99 latency falls on all three datasets, from 46.5 to 35.2, 10.5 to 8.4, and 49.3 to 34.0\,ms, while median P99.9 rises on T2I-10M and LAION-10M, from 126.9 to 225.8 and 205.0 to 272.4\,ms, where exactly eight requests per run ($0.08\%$ of queries) remain unfinished for more than half the query window under \sys{} and none under Demand; Section~\ref{sec:eval-schedule} shows the same pattern under both pool organizations.
```

要点：①配置标注（16 复制线程持平是 owner 事实；槽位/组织差异照实）；②CPU 公平事实带口径限定（全命令窗口，含启动退出）；③P99 全降 + P99.9 升 + 8 条长尾如实；④前向指引防误读（非共享池引入）。四策略研究 Demand（逐候选，200 dispatch）与本段 Demand（整表提交）的区分由 §6.2 ablate 段已有的 "demand fetching" 定义和四策略名称承担，不再加句（避免与 W2 迷你批 1 的新段重复）。

## W3-2 · §6.4 Shared scheduling 段后新增一段（eval.tex:198 之后）

**original**：（无 —— 新增段）
**new**：
```
The scheduling comparison also carries measurable process-level costs. Per completed query, process CPU time over the full command window, measured as in Section~\ref{sec:eval-main}, rises from 22.7 to 28.0\,ms on T2I-10M, 4.0 to 4.2\,ms on YFCC-10M, and 31.0 to 39.7\,ms on LAION-10M. The extreme tail is likewise not an artifact of sharing: on T2I-10M and LAION-10M, every run of both configurations leaves exactly eight requests, $0.08\%$ of queries, unfinished for more than half the query window, and these eight requests account for 44--46\% of cumulative response time. The throughput gains of sharing the pool should be read together with its per-query CPU cost.
```

要点：与 W3-1 同一 CPU 口径限定词；长尾两臂共有（min=max=8，10/10 次运行）→ 只做否定归因（非共享引入），不做正向根因断言；末句把收益与代价绑定在同一对照上。T=8 的 P99.9 中位数差（如 LAION 536 vs 232 ms）**不引**——五次范围 133–1043 ms，中位差非稳定效应（包内 CSV min/max 列可复核），引了反而误导。

## W3-3 · §6.5 Offered load 段整体替换（eval.tex:223）

**original**：
```
Under open-loop arrivals, \sys{} sustains the highest tested arrival rate on T2I-10M without saturating, delivering 368.9\,QPS with 77.7\,ms P99 latency at $1.25\lambda_0$, whereas PipeANN saturates at 295.0\,QPS (Figure~\ref{fig:eval-load}). Using eight search workers and identical arrival schedules across five runs of 10K queries, we sweep $0.25$, $0.50$, $0.75$, $1.00$, and $1.25$ times a reference rate $\lambda_0$ set to the slower system's recall-matched closed-loop throughput---PipeANN on T2I-10M and Per-thread pipelines on YFCC-10M and LAION-10M (Table~\ref{tab:eval-load}). On YFCC-10M and LAION-10M, PipeANN tracks all offered rates with median P99 latency below 7\,ms, whereas \sys{} reaches 3008.0 and 424.3\,QPS at $1.25\lambda_0$. Relative to Per-thread pipelines at $\lambda_0$, sharing the copy-worker pool lowers P99 latency on T2I-10M and YFCC-10M while raising it on LAION-10M.
```
**new**：
```
Under open-loop arrivals on T2I-10M, \sys{} completes 368.9 queries/s against 369.2 offered at $1.25\lambda_0$, the highest tested rate, with median P99 latency of 77.7\,ms, whereas PipeANN saturates at 295.0\,QPS (Figure~\ref{fig:eval-load}). Using eight search workers and identical arrival schedules across five runs of 10K queries, we sweep $0.25$, $0.50$, $0.75$, $1.00$, and $1.25$ times a reference rate $\lambda_0$ set to the slower system's recall-matched closed-loop throughput---PipeANN on T2I-10M and Per-thread pipelines on YFCC-10M and LAION-10M (Table~\ref{tab:eval-load}). The tail beyond P99 persists across rates: per-run maxima have medians between 25 and 124\,s on T2I-10M and between 22 and 92\,s on LAION-10M under both \sys{} and Per-thread pipelines, YFCC-10M stays below 4.3\,s, and the lightest tested rate on T2I-10M shows the highest P99, 142.1\,ms. On YFCC-10M and LAION-10M, PipeANN tracks all offered rates with median P99 latency below 7\,ms, whereas \sys{} completes 3008.0 and 424.3 queries/s against 3666.5 and 507.5 offered at $1.25\lambda_0$, with median P99 rising to 593\,ms and 3.8\,s. Relative to Per-thread pipelines at $\lambda_0$, sharing the copy-worker pool lowers P99 latency on T2I-10M and YFCC-10M while raising it on LAION-10M.
```

要点：①"sustains…without saturating"→completed/against offered 事实化；②尾部对称表述（两内部系统共有，maxima 中位区间；P99.9 中位数因摆动大不引，maxima 稳定）；③YFCC/LAION 1.25λ0 句补 offered 基准与 P99 代价——原句 "reaches … QPS" 隐含跟得上，实际该两点 offered>completed（过载点）；④λ0 调度对比句经核对与 CSV 一致（T2I 54.75<63.06、YFCC 30.43<54.22、LAION 634.37>530.66），原样保留。

## W3-4 · discussion Load and tail behavior 段替换（discussion.tex:8-10）

**original**：
```
Furthermore, the fetch-batch admission limit ($Q_{\max}=T$) bounds concurrency rather than enforcing strict tail-latency targets under overload (Section~\ref{sec:eval-load}). Adding load-aware admission control and mitigating rare extreme-tail delays beyond P99 remain future work.
```
**new**：
```
Furthermore, the fetch-batch admission limit ($Q_{\max}=T$) bounds concurrency rather than enforcing strict tail-latency targets under overload (Section~\ref{sec:eval-load}). The extreme-tail requests measured beyond P99 (Sections~\ref{sec:eval-main} and~\ref{sec:eval-load}) recur across closed-loop and open-loop executions and under both pool organizations, and the runtime logs do not record per-request slot or wait state, so their root cause remains unlocalized. Adding load-aware admission control and root-cause mitigation for these requests remain future work.
```

要点：泛泛 "rare extreme-tail" → 已测范围声明（跨执行模式、跨池组织、根因未定位）；不复述正文数字；"mitigating rare extreme-tail delays" → "root-cause mitigation for these requests"（对象具体化）。

## W3-5（本批不做）

supplementary 补 slowest-8 名次表/figure9-tail 图 + overlap-bounds 下界 + P99.9 逐速率明细，主文不展开。

## 预期影响

+14 行左右正文（约 0.15 页，现 17 页）；编译后重测页数；无新图新表。
