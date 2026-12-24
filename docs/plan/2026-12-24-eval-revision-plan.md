# Evaluation 整体调整计划（2026-12-24）

范围：`paper/sections/eval.tex`（§6 全部）+ `paper/supplementary.tex` 中与 eval 对应的三节。
配合 skill：systems-paper-evaluation + academic-writing。
流程：本计划确认后，逐节（6.1 → 6.2 → 6.3 → 6.4 → 6.5 → supplementary）诊断表 → 讨论 → 编辑 → 复查编译。

## 总体判断

骨架是健康的：每个 subsection 有明确的研究问题，数字基本能追溯到图表，机制归因段落（backend read counts、scoring dispatch、response-time breakdown）是亮点。主要问题不在单段写作，而在**跨节的实验归属（哪个实验跑在哪条后端路径上）叙述分散**、**协议术语不统一（run/seed、slot/K）**、以及**若干结果段是数据罗列而非结论先行**。

## 跨节问题（每节都会碰到，先统一定）

### C1. 实验归属 / provenance（最高优先级）
- 现状：两条后端路径 —— ①FPGA-emulated CXL 设备（Table 4 平台）；②Lexar ARES 4TB 直连 NVMe + direct I/O（Figure 6 / Figure 9）。
- setup 段用一句话带过归属（"These runs include the original comparison with Demand, the fetching and scheduling studies, and the cache-capacity sweep"），但读者在 6.3（batch fetching、placement、coalescing 用 NVMe 计数器）和 6.4（scheduling study）无法立即判断跑在哪条路径。
- 方案：setup 重构为"两条路径"结构（各自一段或表格分组）；每个结果段/图注首句点明所在路径。需要向 owner 逐个确认 6.3/6.4 各实验的路径（见待确认清单）。
- 禁止 blanket default（"unless stated otherwise…"式），按 skill 要求分组标注。

### C2. 协议术语统一（one metric name）
- "five-run medians"（6.1、tab:eval-cxl-service caption）vs "five-seed medians"（6.2 resident CXL 段）。统一为一个词（建议 five-run medians，seed 只在说明配对方式时出现）。
- "query slots"（setup、6.4）vs "active queries"（K，6.3/6.5）：建立一次映射（2 slots/worker → 2T active queries），之后统一用 K 表述并发。
- supplementary 中 "Demand denotes Optimized Demand" —— 主文从未出现 Optimized Demand；删别名或统一为 Demand。

### C3. 版本语言
- setup 中 "the original comparison with Demand" 暗示代码/实验历史。按 skill 去掉版本语言，直接描述该实验跑的配置。supplementary 的 "Original closed-loop comparison" 一节标题同理（见 S 节计划）。

### C4. 数字映射歧义
- 6.3 第三段末 "Post-commit fetching delivers 7.9% higher throughput and 16.4% lower P99 across all five seeds" 未说明对比对象（读起来像 vs Early，与第一段 9.4%/17.3% 冲突；实际应为 vs Per-candidate reranking）。编辑时显式写出对象。
- 检查全文 "16–31%"、"17–58%" 这类区间句的主语/对象是否显式。

### C5. 数据罗列段审计
- 6.2 "Memory-semantic backend" 段：从 2.02×/0.46×/0.26× 一路堆到 P99.9/unfinished requests，是典型 data listing。改为按 claim 分层：(a) vs PipeANN 在该后端上互有胜负（保留不利数字，plain）；(b) vs Demand 的收益 + tail 代价（unfinished 8 条要挂到 claim 上，不能 orphan）。
- 6.2 "Host state" 段：2.04 GB 分解是 orphan numbers，需要一个 claim 领起（host-resident metadata 有界且随数据集成比例）。

### C6. 章节引言段（§6 开头）
- 现状：四问对应五个 subsection（6.1 setup 不算，合理），但每句塞了机制细节（"batching, placement, and coalescing"）。
- 两个备选：a) 保留 statement 式但瘦身；b) 改为 BOSS/AnyBlox 式 question lead（每 subsection 一问，无数字，变换开头词）。待 owner 选。

### C7. 主文/附录分工
- supplementary 依赖"Section numbers refer to the main paper"约定（VLDB 附录规则上不合规，但本仓库将其定位为 supplementary 而非 appendix）。**先确认 venue 要求**：若必须自包含，需按 skill 附录规则重写（默认值段、自包含定义、去 main-paper 引用）；若作为独立 supplementary 提交则维持现状，只做术语和 claim 修缮。
- supplementary 第三节（Original closed-loop comparison）含多个历史口径数字（single-width frontier runs、process CPU），按"无版本语言"原则重组为按配置描述。

## 逐节计划

### 6.1 Experimental Setup
- 平台段拆成"路径①/路径②"两块，明确各实验归属（C1）。
- Metrics/protocol：统一 five-run medians；说明 seed=run 的关系或统一叫法；open-loop 定义（queueing 计入）保留。
- Baselines：Demand 在两条路径上的配置分别一句话说清（现状已分句，检查清晰度）；PipeANN "at comparable recall" 的口径（calibration 机制）确认与 6.2 描述一致。
- 检查 Table 4/5/6 caption 是否 lean（memory: lean captions）、无正文重复。

### 6.2 End-to-End Performance
- Closed-loop frontier 段：lead 改为 insight 式（当前是结果数字领起）；保留 6.77×/3.83×/5.70× 但按 claim 组织；calibration（0.004 margin、2000 queries）与 held-out recall 数字保留。
- Memory-semantic backend 段：按 C5 重排；unfinished-8-requests 挂 claim；与 supplementary Table tail 数字一致性核对（P99.9 126.9→225.8、205.0→272.4 已一致）。
- Resident CXL 段：一段太密（对标理由 + 3.28× + 4.15× + P99 + 前向引用），拆为"为何这样比 + 设置"与"结果"两层；3.28× 归属（cache expansion 的意义）需要 claim。
- Host state 段：C5。

### 6.3 Fetching Policies
- Fixed-resources 段：结构好，但段首结果与第三段末结果重叠（9.4%/17.3% vs 7.9%/16.4%）且对象歧义（C4）；整理为：段1 = vs Early（9.4%/17.3%），段3 末 = vs Per-candidate，显式写对象。
- Backend-read-counts 段、scoring-dispatch 段：机制归因写法保留，精简数字（50,000/50,000 可保留，它证明 claim）；检查 "17.9% fewer reads yet lower throughput" 的因果句清晰。
- Batch fetching 段：明确该实验的 backend 归属（C1 待确认）；承认混淆变量（copy workers 1 vs 16）的说法与 supplementary 口径一致。
- Placement / Coalescing 段：基本健康；确认 356.0/375.4 与 5.2% 自洽（已自洽：19.4/375.4≈5.2%）；Figure 10 caption 检查 lean。

### 6.4 Query Scheduling
- 结构 OK。第二段 CPU cost + unfinished-8 的表述：把 "should be read together with…" 元句改为直接 claim；unfinished-8 与 6.2 的 unfinished-8 是否同一现象、口径是否一致（都是 0.08%？）——待确认。
- Figure 8 caption 中 "Per-thread pipelines partitions…，and \sys{} shares the pool" 与正文重复，检查是否可瘦身。

### 6.5 Load and Cache Sensitivity
- 双 label（eval-load/eval-robustness）：grep 全文引用，若 eval-robustness 已无引用则删除。
- Offered load 段：4,000/11,000/4,250 与 "16–31%" 的映射检查；throughput 定义句（divide query count by …）保留但检查位置。
- Cache capacity 段：健康，微调。
- Response-time breakdown 段：机制归因好；句长与重复 claim（"showing that once…"与前句重复）精简。

### Supplementary
- 待 venue 确认后定方向（C7）。
- 若维持现状：统一 Demand 命名、去版本语言、检查各段 claim（第三节多为数据陈列，需补 claim）、caption lean。
- tail latency 表 caption "five cold closed-loop runs" 与主文协议一致性检查。

## 已确认的决定（2026-12-24）

1. §6 引言语式：**question lead**（BOSS/AnyBlox 式，每 subsection 一问，无数字，变开头词，前置 framing 句）。
2. five-run / five-seed：**同一协议，统一叫法**（默认统一为 five-run medians，paired per-seed 仅描述配对方式时使用）。
3. supplementary：**须重写为自包含附录**（无 main-paper 引用、开头默认值段、自包含定义、去重、term sweep）。

## 仍待确认（进入对应节时问）

1. ~~6.3/6.4 各实验的路径~~ **已确认（2026-12-24）：6.3 batch fetching / placement / coalescing、6.4 scheduling 全部跑在 FPGA-emulated CXL 后端**。即：Lexar 直连路径只有 6.2 closed-loop frontier 和 6.5 open-loop load study；其余全在 FPGA 后端。
2. 6.2 与 6.4 的 unfinished-8-requests 是否同一现象/同一口径？
3. "original comparison / original closed-loop" 按配置描述改写（去版本暗示）是否可行？
4. （6.2 时问）memory-semantic 后端上 vs PipeANN 的 recall 匹配机制是什么？setup 只说 "at comparable recall"。

## 引子 + 6.1 详细计划（2026-12-24 追加）

### 引子（eval.tex:7）——已完成 2026-12-24
- question lead 落地：framing 句 + Where/How much/Does/What 四问。
- **注意**：setup 实际拆成了三环境而非两路径——T2I-1M 三个实验（fixed-resource 4-policy、resident-CXL、response-time breakdown）原文写 "CXL-attached NUMA node"，与 FPGA 设备（/dev/vmem0, DRAM+NVMe interleave）不是同一路径，未并入 FPGA 归属；owner 需确认此归属无误。

### 6.1 Experimental Setup
- **Platform 段拆两路径**：path① FPGA-emulated device（Table 4）= 6.2 memory-semantic vs Demand、6.2 resident-CXL（T2I-1M）、6.3 全部、6.4、6.5 cache sweep 与 response-time breakdown；path② Lexar ARES direct I/O = 6.2 closed-loop frontier、6.5 open-loop。禁 blanket default，逐点名归属。
- **去版本语言**："the original comparison with Demand" → "the memory-semantic comparison with Demand"。
- **Metrics 段**：现句 "The original comparison uses each system's smallest tested search width L meeting the target" 是版本语言 + 与 6.2 的 calibration 协议（fastest setting clearing target by 0.004 on 2,000 queries）并存两套口径。主文只保留 calibration 协议；smallest-tested-width 协议随 "original comparison" 移入附录自包含重写。
- **指标清单补全**：metrics 句列出 mean latency、P99、P99.9（P99.9 目前在 6.2/附录首次出现无定义）；统一 five-run medians。
- **引入 K**：默认配置句中把 "2T active queries" 写成 "$K{=}2T$ active queries"，给 6.3 的 K=1/8 提供定义。
- **Table 4 加一行 Direct-I/O path**（one Lexar ARES 4 TB SSD），让两条路径在 setup 表内可见（provenance 进表格）。
- **LAION ground truth**："self-queries with shared recomputed ground truth" 从 6.2 移到 Datasets 段（协议事实归 setup）。
- **Table 6 前向引用**：path② 句引用 6.5 的 Table 6（equal memory limits）——保留引用但降低承载（句内给出 3–4.5 GiB 范围），或维持现状，编辑时定。
- **不改动**：Demand/PipeANN 两 baseline 定义基本健康；Table 5 datasets 表 lean 合格。

## 编辑循环（每节）

诊断表 → 与 owner 讨论 → 编辑 → propagate（grep 旧数字到 abstract/intro/conclusion/discussion/supplementary）→ 编译检查 → outsider pass。
