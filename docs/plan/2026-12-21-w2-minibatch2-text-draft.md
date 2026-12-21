# W2 Mini-batch 2 — eval.tex 逐句替换文本（v1，待确认）

日期：2026-12-21。范围：仅 paper/sections/eval.tex（§6.2 新段落 + §6.4 校准修正）。
写作约束：只增加有助于审稿人理解的内容；不引入防御性句子；术语沿用已确立的 "scoring dispatch"（intro bullet 3）；数字一律数学模式。

## Gate 结果（本轮全部跑完）

| # | 声明 | 证据源 | 结果 |
|---|------|--------|------|
| G1 | 每查询 scoring dispatch 数：Demand 200；Per-candidate 112 (K=1) / 32 (K=8)；Early 1；Post-commit 1 | run-summary.csv `io_counters.score_tasks` ÷ 10000，5 runs 中位数（压缩前已验） | ✅ VERIFIED |
| G2 | 首 score 先于 all-ready：Demand、Per-candidate 各 50,000/50,000（K=1、K=8 都是）；Early、Post-commit 0/50,000 | 30 个 run 的 raw measurement.jsonl.gz 逐条复核（`kind:terminal`，`first_score_ns < all_ready_ns`，measurement phase） | ✅ VERIFIED（本轮） |
| G3 | 每查询 scoring CPU 中位数：Post-commit 0.297 ms (K=8) vs Per-candidate 1.384 ms (K=8) | 同上，`rerank_cpu_ns`，per-run median 再取 5-run median | ✅ VERIFIED（本轮，替换 GPT 旧数 0.329/1.370 —— 其口径不可恢复，弃用） |
| G4 | K=8 C-vs-P paired：+7.9% QPS、−16.4% P99，5/5 seed 双指标 C 占优；K=1：QPS 差 <1%（方向混合）、P99 +2.65% | paired-ratios.csv（压缩前已验） | ✅ VERIFIED |
| G5 | §6.4 sweep 资源：copy pool **两系统、全部 T 均为 16**；query slots **全部 T（含 T=1）均为 2/worker**；q2 主实验 T=8：copy 16=2T ✓、slots 2 ✓ | resource-accounting.csv q3_t8/q2 行（本轮重验） | ✅ VERIFIED |

G5 纠错：压缩前笔记"slots T=1 时为 1"是错的——csv 中 T=1 的 pipe_depth=2（wise-only T=1 的 pool 标 shared 是单线程退化，无碍正文）。因此 §6.4 只需改一处假声明（`2T` copy workers），第二句与 fig caption 均属实、不动。§6.1 的默认 "2T copy workers"（T=8 → 16）与 q2 实测一致，不动。

## 替换对 1 — §6.2 Fetching Policies：backend-read-counts 段（eval.tex:143）之后新增一段

**original**：（无 —— 新增段）

**new**：

```latex
Scoring-dispatch counts show that the four policies also differ in how scoring is dispatched, not only in when reads begin. Five-run medians of runtime records attribute 200 scoring dispatches per query to Demand fetching, one per candidate; 112 to Per-candidate reranking at $K{=}1$ and 32 at $K{=}8$; and one each to Early and Post-commit fetching. The same records show Demand fetching and Per-candidate reranking issue their first score before all required pages are resident in $50{,}000$ of $50{,}000$ measured queries at both values of $K$, whereas Early and Post-commit fetching never score before readiness. Dispatch multiplicity is not free: median per-query scoring CPU rises from 0.297\,ms under Post-commit fetching to 1.384\,ms under Per-candidate reranking at $K{=}8$. In paired per-seed medians, Post-commit fetching delivers $7.9\%$ higher throughput and $16.4\%$ lower P99 across all five seeds; at $K{=}1$ their throughputs differ by less than $1\%$ with mixed per-seed direction, and Post-commit's P99 is $2.7\%$ higher.
```

设计说明：
- 直接回应 W2 审稿人"对比臂可能是稻草人"的疑虑：dispatch 数 + first-score-vs-ready 证明两轴上各臂确实占据不同点，而非空对照。
- 首句接住 line 143 段落的"execution organization rather than reading fewer pages"，延伸到第二个决策。
- CPU 数字替换为实测口径（G3），并只对比同在 commitment 后打分的两臂（P vs C），不对比 E（Early 的 CPU 略高于 C，机制未验证，不引）。
- K=1 的 C-vs-P 结果如实报告方向混合——与 line 141 的 K=1 叙事（无重叠可借）一致，不回避。

## 替换对 2 — §6.4 Query Scheduling 开头句（eval.tex:194）：唯一假声明修正

**original**：

```latex
To isolate cross-worker scheduling from concurrency and copy capacity, we compare \sys{} against \emph{Per-thread pipelines} across $T{=}1$--16 search workers while holding query slots at two per worker and total copy workers at $2T$. Both configurations overlap two queries per search worker, whereas \sys{} shares the copy-worker pool and coordinates fetch admission across workers instead of partitioning copy workers into local pools.
```

**new**：

```latex
To isolate cross-worker scheduling from concurrency and copy capacity, we compare \sys{} against \emph{Per-thread pipelines} across $T{=}1$--16 search workers while holding query slots at two per worker and the copy pool at 16 workers. Both configurations overlap two queries per search worker, whereas \sys{} shares the copy-worker pool and coordinates fetch admission across workers instead of partitioning copy workers into local pools.
```

改动仅一处：`total copy workers at $2T$` → `the copy pool at 16 workers`（G5：两系统全部 T 实测 16）。第二句属实保留；fig:eval-batching caption（"equal query-slot and copy-worker counts throughout"）属实保留；§6.1 默认配置句与 q2 实测一致保留。

## 明确不引的内容（防误导）

- GPT 旧 CPU 数字 0.793/0.149、1.370/0.329（口径不可恢复，与实测中位数不符）。
- P 的 dispatch 触发机制（"one per unblocking page arrival"）——计数无法证实触发语义，删。
- Early 臂的 scoring CPU（0.132/0.440 ms，高于 C，机制未验证）。
- fs−ar 中位提前量（P K=1 仅 −3.09 ms 等）——细节，对审稿人理解无增益。
