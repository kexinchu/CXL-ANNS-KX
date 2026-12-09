# Evaluation-only 接入计划 v2

日期：2026-12-07。前置文档：`2026-12-07-main-text-integration-plan.md`（下称 v1）。本 v2 落实"只改 Evaluation"的范围约束：**只修改 `sections/eval.tex`、新增图表与 workspace 文件**；摘要、intro、impl、discussion、conclusion、related 全部不动。

## 0. 范围决定及其后果

| 决定 | 后果 |
|---|---|
| 摘要/intro/conclusion 不动 | headline 数字仍是主实验的 $1.83$--$2.45\times$ 与 $2.0\times$ PipeANN；新证据定位为 Evaluation 内的补充分析，不进贡献清单、不进摘要。v1 的 P-3（摘要降级）问题随之消失 |
| discussion 不动 | 已逐句核验 `discussion.tex:5` 的 "unevaluated" 列表在新证据下仍逐项为真（新实验是 CPU 经 NUMA 访问 CXL System RAM，不是 CXL 设备路径；CommitANN 依然未从 CXL 直接 rerank；1M 规模更小）。代价：discussion 对补充实验保持沉默，留待后续轮次 |
| `impl.tex:8` 现有句子 "The reported experiments use this software backend…" 在新实验进入后**变为假话** | 两个分支，见 D1 |

**待用户确认的分支（执行前必须回答）：**
- **D1（impl 一从句）**：推荐允许唯一一处非 eval 修改——"The reported experiments" → "The primary 10M experiments"。严格不动 impl 的替代方案：eval setup 用范围声明架住（见 1.1 变体 B），impl 的全称句保持误导性，不推荐。
- **D2（篇幅路线）**：见 §6 预算表。推荐：删减 (a)(c)(d)(e) + 尾表移 supplementary，实测后再决定是否追加全局裁剪轮。
- **D3（F1-C 配置事实）**：F1 的 C 是否开启 placement 与 coalescing？决定 C 的命名（见 §4）。

## 1. Setup 改造（`sec:eval-setup`）

**1.1 Platform 段（现第 19 行）**。现句 "The experiments use the single-host platform…" 改为：
- 变体 A（D1=改 impl）：`The primary experiments use the single-host platform in Table~\ref{tab:setup} and the software backend described in Section~\ref{sec:impl}.` 保留 vmem_sw 三句，其后新增两句结构句：`The supplementary comparisons in Sections~\ref{sec:eval-main}, \ref{sec:eval-ablate}, and \ref{sec:eval-load} use a second platform: a Threadripper host whose CXL-attached memory appears as NUMA node~1 System RAM, with ordinary NVMe SSDs as the Flash backing (Table~\ref{tab:setup}, supplementary group). These runs exercise the CPU software path over NVMe plus CXL memory; they do not use a physical CXL SSD, an FPGA data path, or endpoint DSA.`
- 变体 B（D1=不动 impl）：同上，但再加一句 `Section~\ref{sec:impl} describes the backend of the primary experiments.` 以在 eval 内部显式立范围。

**1.2 `tab:setup`（现第 21–37 行）**。追加 supplementary 分组（`\midrule` 分隔 + 组说明行 "Supplementary platform"），字段从正式 manifest 取，**不得复制旧平台的 CD8P 数量/容量**：Host（Threadripper 型号）、Host DRAM（node0）、CXL memory（node1 System RAM，容量）、Flash backing（普通 NVMe，容量）、Runtime（shared 128 MiB host page frames; total CXL budget 256 MiB / 1 GiB as noted）。

**1.3 Datasets 段与 `tab:eval-datasets`（39–56 行）**。正文限定 "Each dataset in Table…contains 10M vectors" → "Each primary dataset…"；新增表行 `T2I-1M (suppl.) & 200 & MIPS & $\approx 0.95$ (calibrated)`。正文补：前 1M 向量取自冻结的 T2I-10M，FP32、未归一化内积；真值针对该 1M 集合独立计算，不沿用 10M 真值；查询集为互不重叠的 2K 校准、2K 预热、10K 测试，ID 区间在 artifact；正式配置为校准后固定（Vamana/PQ，$L{=}200$；校准 Recall@10 $0.9517$，正式 Flash 运行 $0.9495$）。原生 Vamana 图有 3 个入口不可达节点，按原样保留并在此用一从句披露。

**1.4 Baselines 段（58–59 行）**。保留 Optimized Demand、PipeANN、"未复现完整 CXL-ANNS" 的事实；新增 `Resident CPU+CXL reference` 定义：全驻留 CXL 内存的完整搜索路径（NSG `cache` 配置，非 `base`、非早先 HNSW 软件实验；实测 Recall@10 $0.9503$）；明确它不是完整 CXL-ANNS、Cosmos 或 Clone，与 Flash 路径在搜索算法与线程分工上不同。

**1.5 Resource configurations 段（61–62 行）**。追加补充实验资源块：H$=2$\,GiB 共同主机内存上限；共同 CPU affinity 集（CPU 4--11）；Flash 路径 4 搜索 + 4 搬运线程，native 8 搜索线程（相同 CPU 集合 ≠ 相同线程分工）；F1 总 CXL 预算 256\,MiB（数据缓存 192\,MiB + 64\,MiB 运行时预留），共享页帧 128\,MiB，$K\in\{1,8\}$；F3b 固定 $K{=}8$，总 CXL 预算 256\,MiB 与 1\,GiB（表头必须写 "total CXL budget"，净容量台账进材料）；E 的 lookahead 按 $K$ 独立校准（$K{=}1$ 为 64，$K{=}8$ 为 4），不写成同一参数的并发扫描。

**1.6 Metrics 段（64–65 行）**。限定现有协议句适用于 primary；新增补充协议：seeds 42--46，五次独立运行，2K 预热后测 10K；同 seed 配置间共享查询顺序；吞吐用共同服务墙钟；P99 每次运行内计算后汇总。**统计规则**：绝对值报五次中位数；比较百分比为逐 seed 比值的中位数（paired），不得用表中两个中位数相除替代；正文每个比值首次出现处标注口径，表注明示配对统计与表中位数之比可以不同；新图叠加五次观测点（不用 95\% CI），min--max 只标为观测范围；阶段图用五次逐查询阶段均值的算术平均（保可加性），不相加 P99。**舍入政策**：QPS 取整；$\geq$10\,ms 取 1 位小数、$<$10\,ms 取 2 位；recall 4 位小数；倍数 2 位小数（$4.15\times$）；百分比 1 位小数（$9.5\%$、$17.3\%$）——与全文既有用法一致；全部从未舍入值计算后再舍入。

**1.7 I/O metrics 段（67–68 行）**。补一句：F1 读取次数为该后端记录的文件读取调用/查询，不与设备级 NVMe 命令数或 NAND 字节数互换。

## 2. 生成物

- `tools/plot_t2i1m_evidence.py`：只读冻结 CSV（来源见 v1 §2），输出两图一表；Makefile `figures` 目标追加，不动原有两个脚本。
- `figs/t2i1m-fixed-resource-fetching.pdf`（+PNG）、`figs/t2i1m-cxl-latency-stages.pdf`（+PNG）。
- `evaluation_workspace/t2i1m-20261207/`：CSV、来源、SHA-256、统计规则、validation；README 标注旧快照 `t2i1m-20261206/` 的时间范围，不覆盖。

## 3. `sec:eval-main` 插入（End-to-End）

**锚点**：第 115 行 PipeANN 第二段之后、第 117 行 `\paragraph{Host state.}` 之前。

`\paragraph{Comparison with resident CXL memory.}` + `tab:eval-cxl-service`（表随段浮动）：

- **表**（三行，数字按 §1.6 舍入执行时从 CSV 重算）：`\sys{} (256 MiB)` / `\sys{} (1 GiB)` / `Resident CPU+CXL, NSG/cache (1 GiB)`；列：Total CXL budget / QPS / P99 (ms) / Recall@10。表注：T2I-1M、H$=2$\,GiB、$K{=}8$、共同 CPU 集、线程分工、五次中位数、supplementary 平台；正文比值是逐 seed 配对中位数。
- **段 1（问题与位置）**：共同资源边界内（H、K、CPU 集），Flash 后备路径与全驻留 CXL 搜索的差距：resident 领先约 $4.15\times$（配对口径；**表注明示**表中两中位数相除为 $4.09$，两者口径不同）。两条完整软件路径，搜索算法、线程分工、recall（$0.9495$ vs $0.9503$）均列明；不得写成相同搜索工作量或单独接口的加速。
- **段 2（预算效应与剩余问题）**：256\,MiB→1\,GiB 配对吞吐 $\approx3.28\times$（表中位数之比 $3.27$，两口径一致）；resident 仍领先；剩余时间指向 `Response-time breakdown.`。落点=容量约束下的服务位置；不写 Flash 胜过 CXL DRAM、更省钱、已证明减少 Host DRAM。
- **Host state 段（117–118 行）保留**，句末加一从句：2.04\,GB 为数组 payload，与补充实验的 H 上限是不同量；H 不是实测最小主机 DRAM。

## 4. `sec:eval-ablate` 插入（Fetching Policies）

**锚点**：第 121 行 `\label{sec:eval-ablate}` 之后、第 123 行 `fig:eval-ablate` 浮动体之前（文字顺序；浮动位置由 LaTeX 处理）。

- **新图 `fig:eval-fetch-fixed`**：单栏双面板，横轴 $K{=}1$、$K{=}8$，每策略一柱；左 QPS、右 P99 (ms)，线性坐标，不连点暗示趋势；柱=五次中位数+五次观测点叠加；灰度可辨；图例用策略全名（D/E/C/P 短标识只在材料）。图注：T2I-1M、相同 H/C/CPU/页帧预算、4+4 线程、相同搜索结果、五次重复、E 校准见 Setup。
- **策略命名（依赖 D3）**：D=`Demand fetching`；E=`Early fetching`（沿用正文既有措辞）；C=D3 确认含 placement/coalescing 时用旧阶梯名 `Post-commit batch`（与 10M 阶梯同配置才可用），否则用 `Post-commit fetching` 并在图注列出差异（无 placement、无 coalescing、共享页帧）；P=`Per-candidate reranking`。四策略在正文先用动作定义（v1 §5.1 表），P 不标 PipeANN。
- **正文四段**：
  1. 问题与控制（约 4 行）：是否仍优于强异步取数；共享搜索、结果、预算；先定义 $K$。
  2. $K{=}8$（约 6 行）：C 对 E 配对 $+9.5\%$ QPS、$-17.3\%$ P99；对 P 同向改善（数值由图承担）；结论限于该并发/预算/运行时，不归因 Continuous Batching 单组件。
  3. $K{=}1$ 与取舍（约 6 行）：C 对 E $-3.1\%$ QPS、P99 无一致改善；$K{=}8$ 时 C 对 D 吞吐更高但 P99 更高，保留取舍。
  4. 读取量（3--4 行）：$K{=}1$ 时 C 比 E 少 $17.9\%$ 读取仍更慢；$K{=}8$ 两者读取差 $<0.05\%$，$9.5\%$ 收益不能归因少读 I/O；执行组织有作用，不写锁竞争/带宽等待等具体原因。
- **旧内容（§5.3）**：`Batch fetching.` 段（140--141 行）压缩为约 5 行：该实验同时改变提交策略与 copy 并行度，三数据集体现联合效果，不能隔离固定资源下的提交时机；数值细节由图承担。`fig:eval-ablate`、coalescing 置信区间句、`fig:eval-physical`、Placement、Coalescing 段全部保留。`Query Scheduling` 开头（193 行）加半句过渡：固定资源策略对照与共享调度是不同层次的对照。

## 5. `sec:eval-load` 插入（Load and Cache Sensitivity）

**锚点**：第 277 行 `Cache capacity.` 段之后（小节末尾）。

- 旧段改名：`Cache capacity.` → `Software-cache capacity.`（276 行）。
- 新段 `\paragraph{Response-time breakdown.}` + `fig:eval-cxl-stages`：单面板两根堆叠柱（Flash C256 / Flash C1 GiB），纵轴平均响应时间 ms。七记录区间合成四阶段，图例名对齐 design 词汇：`Queuing before search`（0.05 / 1.35 ms）、`Traversal and preparation`（2.64 / 2.80）、`Commitment to page readiness`（23.28 / 1.70）、`Readiness to response`（0.59 / 2.13）；总量 26.6 / 8.0 ms（五次均值之算术平均，未舍入值加总后舍入）。禁用名："SSD latency"、纯计算开销。只画两条 Flash 柱；native 阶段定义不同不入图；CPU 时间不与墙钟相加。
- **正文四步**（约 12 行）：问题与控制（同 H、K、CPU、线程分工下增 CXL 预算）→ 主要变化（后端命中率 $13.3\%\to98.7\%$；commitment-to-ready $23.3\to1.7$\,ms）→ 剩余时间（搜索前等待与就绪后段仍在；不能把与 native 的差距拆成部件因果）→ 服务 QPS/P99 回指 §3 表，不复制吞吐图。完整七阶段与 worker CPU 诊断留材料。

## 6. 篇幅预算（D2）

按 54 行/栏估算：

| 动作 | 量（栏） |
|---|---:|
| Setup 新增（1.1–1.7） | +0.48 |
| §3 表+两段+Host state 从句 | +0.52 |
| §4 图+四段−旧段压缩 | +0.55 |
| §5 图+一段 | +0.52 |
| **净增** | **≈ +2.07 栏 ≈ +1.0 页** |
| 对冲 (a) Batch fetching 压缩 | −0.15 |
| 对冲 (b) Offered load 协议句去重（219–220 行） | −0.07 |
| 对冲 (c) `Latency beyond P99.` 段+`tab:eval-tail` 移 supplementary，正文留 2 行指向句 | −0.44 |
| 对冲 (d) Shared scheduling 段收紧 2 行 | −0.04 |
| 对冲 (e) Placement/Coalescing 段收紧 4 行 | −0.07 |
| **合计** | **≈ +1.3 栏 ≈ +0.65 页 → 正文 ~12.6 页** |

结论：eval-only 内的诚实删减**不足以**回到 12.0 页。三选一：(i) 追加把某个旧浮动体移 supplementary（候选：`tab:eval-tail` 之外再无好的候选；`fig:eval-batching` 是问题三的证据，不可移）；(ii) 接受本轮 ~12.6 页，随后单独做一轮全局裁剪（届时必然触及 eval 之外的章节，届时再授权）；(iii) 缩小新增（合并两图为一个双栏 figure\* 或砍阶段图）——损失论证完整性，不推荐。**默认路线：执行全部对冲，构建实测，若超页则把差额报告给你，由你决定 (ii) 的时机。** 移 supplementary 的块在正文的指向句保持主张（"rare second-scale queries exist; per-query table in the supplementary material"），OSDI 允许单独 supplementary 文件且正文自含要求以主张+指针满足。

## 7. 不变的红线（沿用 v1 §10 验收）

新旧协议明确分开；正文每个新数字可溯源到冻结 CSV；配对百分比计算正确且标注口径；负面结果保留（K=1 劣势、C 对 D 的 P99 取舍、3 入口不可达节点、native C256 拒绝记录）；CPU+CXL 不冒充完整 CXL-ANNS；总预算不写成 DRAM 节省；阶段墙钟不写成硬件因果；不缩小字号/负间距凑版面；构建报告区分新引入问题与既有警告。

## 8. 执行顺序

1. 记录 eval.tex 基线 diff + 数据哈希；建 `t2i1m-20261207/` workspace。
2. 改 Setup（1.1–1.7，含舍入政策与口径标注）。
3. 写 `plot_t2i1m_evidence.py`，生成两图一表（灰度检查）。
4. 按 §3→§4→§5 顺序接入；每步完成后自问"比较什么、条件是什么、支持到哪里"。
5. 执行旧段压缩与对冲 (a)–(e)；`(c)` 移 supplementary。
6. 构建实测页数与浮动位置；报告实际页数与差额。
7. 交付：源码、PDF、两图一表、脚本、分节 diff、剩余证据缺口清单（F2 适配开销、DRAM 扫描实验、规模/F4/F5、接口归因——均为待验证，不在本轮）。

**待确认事实（阻塞项）**：D1、D2、D3；补充平台 manifest 字段（CPU 型号、NVMe 容量、node1 容量）；F3b 两档 arena 字节数的表注措辞确认。
