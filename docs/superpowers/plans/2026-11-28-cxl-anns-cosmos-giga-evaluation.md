# 固定内存预算下的 ANNS 服务能力：CXL-ANNS / Cosmos 独立复现 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task when execution is authorized. Steps use checkbox (`- [ ]`) syntax for tracking. 当前只更新计划，不启动实现、实验或其他代理。

**Goal:** 在固定 host DRAM / CXL DRAM 预算下，比较达到相同 recall 和尾延迟目标的 ANNS 服务能力；独立复现 CXL-ANNS 与 Cosmos 的关键机制，以受控消融解释 FlashANNS 的收益及边界。

**Architecture:** P0 使用 giga 上的 CPU、真实 CXL 内存和普通 NVMe 文件路径；专用计算与多设备架构的独立事件模型推迟到 P1。系统比较保留各方法的原生搜索组织，机制比较固定搜索、PQ 和布局。

**Tech Stack:** C++17/Python、NUMA placement、显式内存 arena、异步文件 I/O、独立离散事件模型。可以使用可取得的公共搜索库；不依赖两篇论文作者的代码、RTL、模拟器补丁或 traces。

---

## 1. 已确认的范围与本次调整（v3：最小 P0）

用户已确认：**固定内存预算下的服务能力为主线，机制贡献作为因果证据；拿不到作者代码；压缩 P0，先不执行。** 本次只更新计划并只读检查本地源码，不登录 giga、不创建实现、不编译或运行实验。

P0 收敛为 **3 张图 + 1 张资源/覆盖表，最多 81 次正式运行**：

- T2I-10M 上五系统、两档内存、两档到达率、三次重复：60 次。
- 同一数据/紧预算下四个因果变体、一个共同负载、三次重复：12 次。
- YFCC-10M 上三个已有软件方案、一个预算/共同负载、三次重复：9 次。

旧版的 630 次正式矩阵废止。CXL 8 GiB 中间点、窗口扫描、baseline 各开关的整套性能消融、介质扫描和全部架构模型移出 P0。功能正确性、真实页放置、资源分账、strong-async 对照与负结果仍是必需项。

压缩不靠把正式实验改名为调参：另外明列最多 6 次短 smoke、36 次 recall 参数检查、45 次短负载探测；合计最多 **168 次数据驱动执行**，其中只有 81 次是正式 timing trials。tiny 单元测试、数据准备、索引构建另列成本，不隐含启动更多性能矩阵。

P0 仍是**独立软件实现**的比较。没有作者 artifact 不阻塞此路线；P0 完成不等于复现 DSA/GPC/rank-PU，也不能宣称击败完整 CXL-ANNS / Cosmos 架构。允许全内存基线胜出、推测取数更好或强异步解释全部收益。

ASPLOS #117 的 Comment @A1 质疑 CXL prior art、预取贡献和比较对象；Reviewer C 质疑跨介质/算法推广性。审稿原文：`/root/.codex/attachments/e49e8d30-f91a-4599-801c-ed36a173cf9e/Pasted text.txt`。Clone 本轮仅进相关工作讨论。

规范来源：[CXL-ANNS ATC 2023](https://www.usenix.org/system/files/atc23-jang.pdf)、[Cosmos 作者全文](https://arxiv.org/html/2505.16096v1)。论文机制、独立实现选择和未知参数分列，不把实现选择当作作者设计。

## 2. 主实验合同：资源、服务目标和数据

### 2.1 主指标

比较 `R_tested(H, C, tau)`：在给定 host 预算 H、CXL 预算 C 下，**正式测过且满足 recall / p99 / 完成率 / 排队条件的最高 offered QPS**。这是保守的观测容量，不插值声称连续空间中的绝对最大值。

本计划建议先固定 `recall@10 >= 0.92`、arrival-to-completion `p99 <= 50 ms`。50 ms 是预先声明的研究 SLO，不是已有线上需求或已验证的可达指标。P1 再检查 recall 0.90 / 0.95 与 SLO 20 / 100 ms；不能看到正式结果后改主门槛。

同一正式负载的三次重复全部满足以下条件才进入可服务区；展示三次观测值，不用 n=3 包装精确置信区间：

1. recall 达标；p99 从生成器的计划到达时间计到最终 top-10 返回，包含入口等待、admission、搜索、填充、评分和合并。
2. 无丢请求、覆盖队列或隐藏失败；停止发请求后全部完成。排空时间超过 `5 * tau` 则该负载标为过载，不把长尾丢出统计。
3. 检查后半段 outstanding 曲线，取该半段开头和末尾各 10% 时长作为两个窗口：末窗口平均值相对初窗口的增加不超过 `max(1, 后半段到达数的 1%)`；同时保存趋势和排空记录。此项只检查有限测量窗口，不能证明无限期队列稳定。
4. 无内存超额、错误页放置、swap、未披露文件缓存或后端 fallback。

最高测试点仍通过时给下界，最低点已失败时给上界或“未找到可服务点”。某方法存不下索引/向量则记录 `capacity_infeasible`，不能画成 0 QPS，也不能临时为全内存方法加 SSD 后端。

### 2.2 固定资源

| 项目 | P0 固定值 / 规则 |
|---|---|
| Host DRAM，H | 4 GiB；图、PQ、缓存、窗口、query scratch、线程栈和常驻运行时都计入 |
| CXL DRAM，C | P0 仅 4 / 16 GiB；表示应用总预算，不是整机安装容量；8 GiB 移至 P1 |
| CPU | 总计 8 个物理核，包括搜索、I/O helper、prefetch、提交与完成处理；不用 SMT 放大核数 |
| 在服查询 | 最多 16 个 admitted queries；排队仍计入端到端延迟，服务端队列内存计入 H |
| Host scoring window | 全服务合计 1 GiB，包含在 H；P0 不扫描窗口大小 |
| I/O queue depth | P0 共用上限 16；baseline 保留原生 I/O 语义；不额外扫 8 / 16 / 32 |
| 数值语义 | top-10；T2I 使用原生 FP32 与原始内积；各算法可有原生压缩导航结构，均计费；YFCC 展开格式的局限见下文 |
| Flash | 同一物理 NVMe，普通实验文件；各自布局可不同，但逻辑 corpus 相同、读统计可追溯 |

生成器固定在服务端 8 核之外，独立记录 CPU/内存与发包延误；计划到达时间不能被服务端速度重新定义。若生成器本身跟不上，trial 无效。服务端入口队列有显式内存上限，达到上限算负载失败，不能通过生成器暂停消除排队。

arena + NUMA 绑定用于实现 H/C 分账，页放置与峰值使用量用于验证；不能仅凭 RSS 总量或 cgroup 总限额证明每层预算。共享运行时、页表及无法精确归属的内核开销另列，结论限定为明确口径的应用内存预算，不宣称整机 TCO 相同。加载时也要有有界缓冲，不能先靠额外内存建出运行状态再假称可部署。

离线建索引不计入查询时延；另外报告构建峰值、最终索引大小、加载时间和预热成本。所有比较对象都有校准机会；不要求相同 L，而要求匹配 recall 与资源上限。

### 2.3 数据与调参

**主比较选 T2I-10M（200D，MIPS，原生 FP32）**：已有可复用的数据身份记录，避免用 dtype 膨胀制造“全内存装不下”。**YFCC-10M（192D，L2）只做 FlashANNS / 强异步 / PipeANN 的交叉检查**，不要求两个新 baseline 在 P0 再完成第二种 metric 的整套调优。

选择 T2I 是在结果前按数据身份和编码确定的，不按哪个数据更有利决定。代价是 CXL-ANNS 的 NSG 内积支持、Cosmos 的 MIPS 聚类/路由必须在 P0 验证，已计入第 3.4 节的工作量与风险。

本地只读检查确认 `prepare_yfcc.py` 会将 uint8 base 无损展开为 FP32。相同数值不意味着相同存储成本，因此 YFCC 交叉检查沿用已验证的执行格式、明确报告字节数，但**不据此声称原生 uint8 系统的最低容量**。若后续做 YFCC 的全内存容量比较，必须补原生无损编码的公平控制。

- 正式 query IDs 0–9999；calibration 10000–10999；warmup 11000–11999；各自核验 GT。文件不足时准备独立同分布查询池，不能把正式 10K 用于调参。
- 先在宽预算下冻结每个算法的图、布局与 recall 参数，再用于紧预算；缓存与执行策略不能改变候选/结果。内存不足只记 capacity_infeasible，不换较小 corpus。这样 P0 不对每个预算重跑 recall 网格。
- 六个搜索族：T2I 的 FlashANNS/强异步共享族、PipeANN、CXL-ANNS、Cosmos；YFCC 的 FlashANNS/强异步共享族、PipeANN。每族最多检查六个参数配置，全部先写入 manifest。候选范围：搜索 L=50/100/200/400/800/1600；Cosmos 的 probe=4/8/16/32/64，可与原生搜索参数组成最多六个明确配置；不做笛卡尔积。
- CXL-ANNS 的 graph-cache 按剩余 H 预算分配；prefetch 深度初值 2，若尝试 0/4 等替代，计入该搜索族的六个配置。baseline 调参受同样公开预算约束，不通过限制图缓存制造优势。
- Cosmos 初值为 256 clusters、seed 42、100K corpus 样本训练；这是独立实现配置，不是已知原文默认。必须验证 inner-product routing/终止与全局 top-k，不未经披露转成 normalized L2。
- 参数检查仅用 calibration queries；若六个配置都未达到 recall，记为该 baseline 尚未取得资格，停止其性能比较并列出差距，不把低 recall 当作慢/快系统加入主图。
- SIFT1M 不再是 P0 的独立数据准备依赖；tiny exact fixtures 与下面六个搜索族的 smoke 承担正确性入口。

## 3. 两个 baseline 必须独立实现的机制

### 3.1 CXL-ANNS

| 编号 | 必须保留的机制 | P0 可验证内容 | P1 模型承担的内容 |
|---|---|---|---|
| CA0 | NSG 候选更新、node selection、终止与 top-k | 主机参考执行；正确 ID/距离/结果；每轮候选与依赖 trace | Host/endpoint 的实际分工与计算时间 |
| CA1 | 从 entry 出发按 hop 排序的 graph cache | BFS/SSSP hop；按字节预算优先缓存近 hop 节点的邻接表；同 hop 以 ID 打破平局并注明独立选择 | 不同 cache 容量下减少的图访问及链路压力 |
| CA2 | 用当前/陈旧 candidate array 预测下一轮的 graph prefetch | **预取邻接信息**，深度初值 2；其他选择占用六配置预算，不另扫网格；记录 useful、unused、late 和污染 | 预取、选择与设备计算之间的真实排队 |
| CA3 | urgent selection 与可延迟的 insertion/sorting 细粒度调度 | 只做文献覆盖/缺失说明，不实现设备协同执行 | P1 才做功能依赖 reference、CPU/DSA 重叠和时序模型 |
| CA4 | 向量按维度分片、endpoint 局部距离和 partial aggregation | 只验证主机完整距离语义，不实现 endpoint 管线 | P1 才做分片/部分和 reference、多 endpoint 与 DSA 时序 |
| CA5 | Base / EPAx / Cache / CXLA 的渐进贡献 | 明确每个开关对应 CA0–CA4 的哪一部分 | 保留原文命名的覆盖说明；未知硬件参数区间化 |

P0 的 graph prefetch 首选对 CXL 邻接数据发出原生软件预取；若采用 helper 提前复制到 staging buffer，它是额外的软件适配，须计入 helper 核与 staging 容量并单列标签。graph cache 预算计入 H，未缓存邻接表的位置必须真实核验。

**不能把 FlashANNS 的 full-vector speculative prefetch 当作 CA2。** 两者的请求对象、时机和误取代价不同。P0 对 CA1/CA2 做功能检查并在主实验启用；四开关的性能消融 D1 推迟，不能为省实现而在主实验省掉 graph cache。

### 3.2 Cosmos

| 编号 | 必须保留的机制 | P0 可验证内容 | P1 模型承担的内容 |
|---|---|---|---|
| CO0 | clustered DiskANN，cluster probing，局部搜索和全局 top-k | 自己构建 cluster 与局部图；主机执行与全局合并；独立 query trace | 多设备并发搜索的资源竞争 |
| CO1 | 按邻近关系与剩余容量的 cluster placement | 按 cluster 大小降序；选择邻近冲突较少的可容纳设备，按剩余容量打破平局；与 RR 做功能检查 | 多设备链路/内存带宽下的完成时间及 placement 性能消融 |
| CO2 | GPC 的候选管理、cluster dispatch 和结果合并 | 保留功能职责和事件依赖，主机模拟逻辑分片 | GPC 的计算、排队、调度与设备间等待 |
| CO3 | rank-PU 距离计算；64B sub-vector 与 partial result | 只验证主机完整距离语义，不实现 rank-PU 管线 | P1 才做分块/部分和 reference、rank 并行与时序 |
| CO4 | Base / 无 PU / 无 placement / full | 只列覆盖与缺失；PU/GPC 组合不属于 P0 | 原文 rank-PU + GPC 的完整组合及其敏感性 |

P0 在一个物理 CXL 设备上创建四个逻辑 shard，只能测软件开销、负载分布与放置结果；总资源仍是 8 核和同一块 CXL。四个地址区间不能计作四个物理设备。原文 4 × 256 GB 的配置仅作为独立的文献参考 profile；缩到本计划容量后必须明确列出改动。

Cosmos 论文中的 CXL-ANNS 对照省略 graph caching，不能据此省略 CA1 或代表完整 CXL-ANNS。原文器件时序、GPC/PU 的缺失细节不从论文 speedup 反推拟合。

### 3.3 结果命名与可以得出的结论

| 名称 | 实现与证据 | 不包含的结论 |
|---|---|---|
| `CXL-ANNS-IND-SW` | CA0/CA1/CA2 在主机 + 真实 CXL 上执行；CA3/CA4 明列未实现 | 不是原作者实现，也没有测到 DSA 加速 |
| `Cosmos-IND-HOST` | CO0/CO1/CO2 的主机执行；四个逻辑 shard；CO3 明列未实现 | 没有物理多设备并行或 rank-PU 加速 |
| `CXL-ANNS-IND-MODEL` | CA0–CA5 的独立事件模型，参数来源与未知范围公开 | 不是原作者 gem5 或 FPGA 性能复现 |
| `Cosmos-IND-MODEL` | CO0–CO4 的独立事件模型，参数来源与未知范围公开 | 不是原作者 Ramulator 集成或实体 GPC/PU 测量 |
| `FlashANNS-SW` / `FlashANNS-MODEL` | 分别为共同文件后端的软件执行与独立架构模型 | 软件路径不等于实体 Flash-backed CXL 控制器 |

### 3.4 独立实现的工作量、依赖与风险

以下是**规划估算，不是已完成进度或交付保证**：一个熟悉 C++/ANNS 的研究者的净人日，假设能复用通用 NSG / 图索引 / 聚类组件；不假设能拿到论文作者代码。未安装或编译验证这些依赖。数据传输、10M 建索引、跑测等待、硬件排障另计。

| 工作包 | P0 必需产物与分解 | 估计净工作量 | 主要风险 / 验收边界 |
|---|---|---|---|
| 共同执行与证据框架 | direct-I/O 有界后端、H/C 页放置与分账、统一 open-loop wrapper、F0–F3、原始记录与图点映射 | **3–5 人日** | 不是改一个路径参数；不把 mmap/page cache 当作显式 CXL cache；F0 与 F2 可能实际上等价 |
| CXL-ANNS 独立软件版本 | NSG + MIPS/ID 对齐 2–3 日；hop cache / 邻接 prefetch / NUMA 1–2 日；服务接口、recall 和预算验证 1–2 日 | **4–7 人日，风险中高** | 当前已检查范围未找到可运行 NSG baseline；公共 NSG 若不支持所需内积，要补距离、建图、终止规则，不能改用 HNSW 后沿用名字 |
| Cosmos 独立主机版本 | clustered graph / routing 2–3 日；容量感知 placement / shard / merge 1–2 日；MIPS recall 校验 2–3 日；内存、trace 与服务集成 1–2 日 | **6–10 人日，风险高** | 论文不是完整软件规范；cluster 边界、probe 与局部图会影响 recall/工作量；CPU 调度代价不能代表 GPC/PU；这是最大实现风险 |

三项合计约 **13–22 人日**，不等于 13–22 个日历日，也不包含自动并行授权。公共 NSG 内核无法复用、MIPS 搜索资格不通过或共同后端不等价时，重新估计受影响工作包，不能为守工期降低 baseline 定义。

本次本地只读检查发现 `serving/cont_batch.hpp`、`serving/dram_window.hpp` 与 PipeANN 的图/聚类/距离组件，可作为复用候选，尚未证明能直接组成两个 baseline。冻结 worktree 中有 `experiments/eval/flashanns/`、`serving/open_loop.hpp` 和 YFCC 准备脚本，主 checkout 没有同名评测目录，迁移必须按具体源码/diff 选择，不能从错误根目录假定脚本可用。

共同框架还有两项明确工作：冻结版 `open_loop.hpp` 目前是等间隔到达，Poisson 序列需补；`search_beam.cpp` 的旧 CXL 验证分支把 `/dev/vmem*` 作为平台身份，不能靠关掉检查把 giga 的 CXL System RAM 混进去。新后端须有独立身份/页放置证明，保留原冻结实现。

P1 设备架构模型不计入以上估算：共同事件框架/校准约另加 3–5 人日，CXL-ANNS 约 5–10，Cosmos 约 8–15，且未知器件时序仍可能只支持条件性结论。FPGA/RTL 移植不在本计划范围。

风险处理顺序：先确认共同后端与 NSG/MIPS 路线，再投入 Cosmos。baseline 资格未通过时可以完成其他图的独立部分，但表中必须标 `implementation_unqualified`，P0 五系统主图仍未齐；不能用容量估计或 HNSW 补一个看似完成的性能行。

## 4. giga 的实测与模型边界

以下来自**此前只读核验**，本次更新计划未重新登录；启动执行时刷新可用状态、占用、页放置与身份。

| 已有条件 / 缺口 | 本计划如何使用 |
|---|---|
| Threadripper 7960X，24 核 / 48 线程 | 8 物理核服务预算，另行隔离生成器；记录其他服务干扰 |
| node 0 约 14.9 GiB usable；node 1 约 122 GiB usable | H 和 C 分开核算，不能把总 136 GiB 算作 host DRAM |
| Montage `0000:bf:00.0`，firmware-mapped CXL System RAM | 可做真实 load/store、访问延迟、带宽、placement 与软件策略测量 |
| decoder `0x480000000` 起、128 GiB；node 1 的 SRAT 与 64 个在线块此前均在此范围 | 可用来证明物理内存身份；仍要逐应用/arena 核验实际页落点 |
| `cxl list` / `daxctl list` 为空，sysfs 有 `mem0` | 不据此否认物理 CXL，也不改驱动或 decoder |
| 有 U250；没有两篇论文已部署的 DSA/GPC/PU 证据 | 不列入 P0，不启动 FPGA 移植；专用计算只能做模型分析 |
| 只有一个已核验的物理 CXL memory device | 多设备物理吞吐、rank-PU 和 near-memory compute 不属于实测范围 |
| 未发现 `/dev/vmem0`，未加载 `vmem` / `nvmex` | FlashANNS 需要共同软件文件后端；不得直接把历史结果或 `--image` 当成此处路径 |
| 系统盘约 97% 使用，约 140 GiB 剩余；有其他在线服务 | 按峰值磁盘预算逐数据集准备，至少保留 30 GiB；不停止现有服务或占用未挂载 NTFS 盘 |

### 4.1 P0 需要的新共同后端

P0 只实现 **普通 NVMe 文件 → 显式有界 CXL cache → host scoring window**；新增 local-cache / bypass 模式推迟到 P1 的 D3。graph/PQ 的位置和预算单独记录。使用对齐的 direct I/O 消除隐藏文件 page cache，所有 staging、extent 放大和复制开销均计费；短读/读取失败是显式失败，不能补零继续。

这个后端测的是软件实现的层次结构与运行时机制。普通文件 I/O + CXL cache 不能声称验证了实体 CXL-SSD 控制器、透明 miss 协议或零拷贝；没有证据时也不声称能达到硬件控制器的时延。

强异步对照必须有异步批量 I/O、多查询重叠、completion 驱动和有界 buffer，不能只用单线程 demand fetch 作为主要因果对照。PipeANN 保留其原生图/布局和 I/O 实现，但使用相同物理盘、数据、CPU/内存上限与校准机会。

### 4.2 FlashANNS 的最小 2 × 2 因果消融

| 名称 | 取数时机 | 跨查询调度 |
|---|---|---|
| F0 `AsyncCommit-ReadyFIFO` | commit 后按最终候选取数 | 通用 completion-driven ready FIFO，有批量 I/O 和并发 |
| F1 `Speculative-ReadyFIFO` | traversal 当前候选集触发 payload 推测取数；commit 后补齐缺页 | 与 F0 相同 |
| F2 `FlashANNS-SW` | 与 F0 相同的 commit 后取数 | 使用 coverage/window 状态决定发起和评分次序 |
| F3 `Speculative-Coverage` | 与 F1 相同 | 与 F2 相同 |

四者固定图、PQ、布局、候选/输出、线程数、admission 上限、I/O queue depth 和内存上限。F1/F3 不得访问最终候选 oracle，speculative outstanding 与普通 I/O 共享限额。F0 不能靠 batch barrier 或队头阻塞被人为削弱。

F0→F2 检验状态驱动调度是否超出通用异步；F1↔F0 和 F3↔F2 检验精准物化与推测提早的取舍；两组差值检验交互。若实现审计发现 F0 与 F2 本就等价，应报告等价并收缩创新主张，不制造一个较弱的对照。

## 5. 最小实验集、必做图与推迟项

### 5.1 P0：三张图与一张表

| 编号 / 必做输出 | 冻结配置 | 正式运行上界 | 必须支持的结论 |
|---|---|---|---|
| **M1 / 图 1：固定预算下的已验证服务能力** | T2I；5 系统；H=4 GiB，C={4,16} GiB；recall≥.92、p99≤50 ms；每配置两个到达率；各 3 次 | **5×2×2×3=60** | 紧/宽两种预算的可服务点和不满足 SLO 的点；容量不可行单列。两档预算用分组点/柱表示，不连成精细容量曲线 |
| **M2 / 图 2：机制的因果证据** | T2I；C=4、H=4 GiB；F0/F1/F2/F3；固定 1 GiB window、QD=16；同一负载；各 3 次 | **4×1×3=12** | 2×2 比较的 p99、物理读字节/query、物化等待；精准取数与调度是否各有贡献 |
| **M3 / 图 3：第二数据集的方向检查** | YFCC；FlashANNS/F0/PipeANN；H=4、C=4 GiB；一个共同负载；各 3 次 | **3×1×3=9** | L2 上是否也达到 recall/SLO、方向是否一致；不据一个负载点声称最大容量或完整 prior-art 泛化 |
| **表 1：资源、可行性与实现覆盖** | 每个系统的 H/C 峰值、索引/向量/window、CPU、dtype、原生/独立实现、缺失设备机制 | **复用同批记录，不新增 timing** | 基线没有被藏内存、降 recall、关闭关键机制；容量不足与实现未就绪是不同状态 |

五系统为 `FlashANNS-SW`、F0、PipeANN、`CXL-ANNS-IND-SW`、`Cosmos-IND-HOST`。两个独立 baseline 都是主机执行版本，图例必须保留后缀。

**正式运行最多 81 次，较旧版 630 次减少约 87%。** 无法装下的配置只记录容量和原因，不计时；不会为了凑齐五行更换 corpus。图 1 必须实际测到宽预算下可运行的 baseline，不能只靠“低预算装不下”声称优势。

图 1 的每个预算面板同时显示：最高已验证到达率、该点的三次 p99、较高负载是否未达 SLO。若高点也全通过，只给已验证下界；若两点都未通过，标“这两个负载无合格点”，不画零吞吐。不同方法允许不同到达率来估计各自能力，但不能把它们的 p99 当成相同负载下的横向结果。

图 2 与图 3 使用各自组内的共同到达序列/负载。固定 offered QPS 下，稳定完成的系统吞吐本来相同，因此这些图主要画 p99、等待和字节，不画虚假的 QPS speedup。图 2 的四者固定图/PQ/布局/候选/结果，保存一致性 hash。

P0 不依赖 M1 与 M2 的运行复用来凑 81；只有数据、参数、到达率、seed、计时与硬件配置全相同才能去重。所有指标尽量在同一 trial 采集，逐请求轻量计数常开；重型 profiling 不放进正式 timing。

### 5.2 校准、重复与总成本上限

| 准备项 | 上限 / 规模 | 是否计入正式图 |
|---|---|---|
| 六个搜索族 smoke | 6 次 × 100 queries；tiny fixtures 另做 | 否 |
| recall 参数检查 | 6 个搜索族 × 最多 6 配置 = **36 次**；每次固定 500 calibration queries，含粗略吞吐记录 | 否；选择轨迹保留 |
| open-loop 短探测 | M1 的 10 个配置 + M2 新增 F1/F3 两个 + M3 三个 = 15 组；每组最多 3 次，共 **45 次**；每次至少 500 calibration 请求且至少 10 秒 | 否；用于选负载，不能拿短窗口声称正式 p99 |
| 正式测量 | M1 60 + M2 12 + M3 9 = **81 次**；每次至少 10K 请求、至少 60 秒发请求 | 是 |

所以数据驱动执行上界为 **6+36+45+81=168 次**。不可行/未取得资格的组跳过相应探测。数据转移、GT 核验、建图和测试是额外工程成本；不将 81 次误写成整个项目只需 81 个操作。

六次 smoke 检查底层搜索族；各服务变体的端到端正确性还须结合 tiny conformance 与上述 15 组短探测核验。短探测同样保存结果、完成数、内存与错误记录，不能只有 QPS 输出后直接进入正式测量。

负载选择与冻结：

1. 每搜索族在宽预算用独立 calibration queries 选择达到 recall 的配置，固定到各预算和机制变体；没有合格配置就标记未取得资格，不进入性能榜。
2. 每个负载探测组先取该实现已有 calibration 吞吐的 50% 为起点，通过则下一点加到 1.5 倍，失败则减半；最多三点。这只是有限探测，不承诺找到精确饱和边界。
3. M1 的低点取最高 calibration 通过点，高点取其上方最近的失败点；没有上方失败点则取低点的 1.25 倍。若三个探测点都失败，正式两点为最低探测率及其一半，接受正式结果仍可能无合格点。两个点只需分别三次确认，不再增加共同低负载第三点。
4. M2/M3 的负载分别取各自组内 calibration 通过点最小值的 90%；同组所有变体用相同到达序列。某变体没有通过点时先标记未解决，不静默删除它或给它较低负载。
5. 正式 Poisson seeds 42/43/44，fresh process 三次；同一 offered rate 同一序列；不同 rate 维持 query ID 顺序一致。配置顺序随机化。P0 不自动补到五次或扩网格。
6. 三次 SLO 判定有冲突就标不稳定/未全通过；尾延迟受干扰则保留失败与原因，优先报告不确定性。只有出现具体未解决问题才提出定向补测，不扩成全矩阵。
7. 每 trial 至少 10K 请求且发请求至少 60 秒；循环固定 query 池时禁用结果级缓存，报告 unique queries、重复比例、首轮与后半段 cache hit/miss。后半段全热时明确标 warm working set，不能写成持续新查询的普遍容量。
8. 使用独立 warmup queries，预先冻结每组长度（不超过 10K），记录是否还在漂移；加载/预热时间另列。不在正式测量时并发 hash、建图、下载或模拟器，不全机 drop_caches。

正确性用例不能删成“能跑就算通过”；不过 cache/prefetch 和 placement 的正确性不要求各再跑四开关、多个 probe、五次 timing。tiny fixture + 同批 pilot 的计数/结果一致性足以作为 P0 的实现资格，性能贡献留给 P1。

### 5.3 推迟的实验与因此暂不声称的结论

| 项目 | 推迟到 | P0 保留什么 / 暂不声称什么 |
|---|---|---|
| CXL 8 GiB、中间预算点、host/window 扫描、QD/核数扫描 | P1，主图结论不清时定向补 | 只证明两个预算的取舍；不拟合容量阈值、拐点或最优窗口 |
| CXL-ANNS 四开关性能消融（原 M3，现 D1） | P1 | P0 实现并验证 hop cache + graph prefetch，主图启用；不分配每机制独立 speedup |
| Cosmos RR/adjacency × 多 probe 扫描（原 M4，现 D2） | P1 | P0 保留 placement 算法、容量/结果测试和实际负载计数；不声称物理四设备收益 |
| NVMe / CXL cache / local cache 三路径（原 M5，现 D3） | P1 | P0 只测既定软件层次结构；**不声称 CXL 独占优势或跨介质普适性** |
| 第二数据集上完整五系统、两个 baseline 的 L2 调优 | P1 | YFCC 只做三软件系统的方向检查；不声称完整 prior art 跨数据集胜出 |
| recall=.90/.95、SLO=20/100 ms | P1 | P0 结论限定 .92 / 50 ms，不在事后挑更有利主门槛 |
| DSA/GPC/rank-PU、多物理设备、完整架构模型及敏感性 | P1，独立工作包 | 不影响 P0 软件结果的成立；缺它们就不能声称已战胜原论文完整硬件架构 |
| LAION、第二种导航图、100M/1B、能耗/TCO | P2 | 不从 10M 或固定查询池外推；不通过压缩结果补不存在的规模证据 |

D1–D3 如启动，先选一个数据/一个预算回答明确问题，不恢复旧版全矩阵。架构模型保持 S1（统一资源比较）、S2（设备机制）、S3（参数敏感性）、S4（服务目标敏感性）的研究方向，但**旧版 48 配置矩阵不作为自动待跑队列**；通过第 6 节模型资格后再设计小矩阵。

如果审稿主张必须覆盖“专用架构 SoTA 胜出”或“CXL 特有收益”，对应模型/介质实验就升级为该主张的必要证据，不能同时推迟实验又保留这些结论。

## 6. 模型的最小结构与可验证边界

共同模型中，FlashANNS/强异步路径必须保留：图访问 → 距离/候选更新 → commit → page 去重 → Flash 读取 → cache/window 填充 → ready → score → merge 的依赖。CXL-ANNS/Cosmos 保留各自的图访问、设备计算、候选更新和聚合路径，不人为加入 Flash 或 reranking 阶段。各方法生成自己的地址与依赖 trace；调度器决定请求发起时刻，不能把原生运行的绝对时间戳直接当成另一个系统的执行时间。

分别建模 host 核、CXL link、endpoint 内存、DSA/GPC/PU、Flash 队列和窗口占用。跨 query 的 cache、inflight 去重和 backpressure 在模型内发生；静态孤立 query trace 不能直接相加成多租户吞吐。host→CXL 的实测延迟也不能直接替代 GPC→本地 DRAM 的内部访问延迟。

三层校验：

1. **功能一致性：** tiny exact top-k、候选依赖和 partial sum 正确；请求恰好完成一次、资源容量不超额、没有负时延或提前满足依赖。
2. **可实测路径校准：** 使用 giga 的 CPU、CXL 与文件 I/O 数据；留出至少三个负载点检验 QPS 和 mean latency，目标误差各 ≤15%。这个阈值是本计划的模型资格标准，未通过就保留为探索性模型。
3. **不可实测硬件参数：** 论文给出的值记录页码/表号；缺失值列出区间并做 S3。第 2 层通过不等于 DSA/GPC/PU 被硬件验证；tail 的可信度须单独检查，未知设备尾延迟需要显式情景分析。

不把模拟器 wall time 当作被模拟系统的时延；不通过调参逼近论文宣称的倍数。原论文引用数字只放参考表，不作为本次测量点或校准真值。

## 7. 怎样用最小证据回应审稿人

| 审稿问题 | P0 必做证据 | 明确保留的缺口 |
|---|---|---|
| 固定预算是否还可提供服务 | 图 1 + 表 1：两档预算、可服务率、p99、资源和容量不可行区 | 两点不代表完整内存曲线，不能只展示 prior art 装不下的一档 |
| 缺 CXL prior art / 比较是否公平 | 两个独立软件实现的机制覆盖表、同 recall/SLO/预算、宽预算实测 | DSA/GPC/PU 未实测，完整架构比较未完成 |
| “只是 prefetch / batching / PQ” | 图 2：强异步 + 2×2；图/PQ/布局/候选/结果固定 | 若 F0 与 F2 等价或效果无差别，必须缩小创新主张 |
| 只对一个 workload 有效 | 图 3：L2 的三软件方案方向检查，保留相反结果 | 不证明两个 prior art 的完整跨数据泛化，也不证明跨所有导航算法 |
| “CXL 是否必要 / 是否可跨介质” | P0 只给软件路径与真实 CXL 页身份 | D3 尚未做，不保留 CXL 独有收益或跨介质普适性主张 |

同批采集 commit-to-ready、coverage wait、slot backpressure、cache miss、有效 payload、prefetch useful/unused/late、物理读 requests/bytes、CPU core-seconds、shard load；共享读同时保存物理总量和 query 归因，不重复计流量。

`score_wait=0` 不等于整条 query 隐藏了 I/O；payload/page utilization 不等于 cache hit；block-device bytes 不等于 NAND 内部字节；模型指标带 `modeled_*`。

最小论文证据顺序：固定资源与服务目标 → 候选收敛/物化/窗口问题 → 实现与表 1 → 图 1 系统取舍 → 图 2 因果机制 → 图 3 方向检查 → 未完成的架构/介质证据。延迟差异作为背景，不能单独充当核心创新。

## 8. 后续执行产物与验收顺序

以下是未来执行阶段的文件职责，**本次不创建**。在隔离 checkout 中工作，其绝对路径写入运行收据；保留远端原目录及本地冻结 campaign，不修改它们的 systems/live-contract 文件。

| 相对隔离 checkout 的路径 | 职责 |
|---|---|
| `experiments/eval/cxl_prior_art/README.md` | 证据范围、运行入口、重放方法 |
| `experiments/eval/cxl_prior_art/specs/cxlanns.md` | CA0–CA5 的论文依据、独立选择、未知参数与验证映射 |
| `experiments/eval/cxl_prior_art/specs/cosmos.md` | CO0–CO4 的同类映射 |
| `experiments/eval/cxl_prior_art/baselines.json` | 原生库版本、patch、功能覆盖、构建/运行 argv |
| `experiments/eval/cxl_prior_art/datasets.json` | corpus/query/GT/metric/dtype/ID 与 hash |
| `experiments/eval/cxl_prior_art/profiles.json` | H/C/CPU/队列/窗口/SLO、原文与独立参数来源 |
| `experiments/eval/cxl_prior_art/matrix.json` | P0 的 M1–M3、81 次正式上限、准备上限、seed 和排除规则；P1 不默认展开 |
| `experiments/eval/cxl_prior_art/native/cxlanns_policy.cpp` | CA0–CA2 主机机制与统计 |
| `experiments/eval/cxl_prior_art/native/cosmos_host.cpp` | CO0–CO2 的主机执行与 placement |
| `experiments/eval/cxl_prior_art/native/file_backend.cpp` | bounded cache/window、direct I/O、完成/失败语义 |
| `experiments/eval/cxl_prior_art/model/events.py` | P1：事件依赖、资源与统一计时域 |
| `experiments/eval/cxl_prior_art/model/cxlanns.py` | P1：CA3–CA5 等独立架构模型 |
| `experiments/eval/cxl_prior_art/model/cosmos.py` | P1：GPC/PU 与物理多设备模型 |
| `experiments/eval/cxl_prior_art/model/flashanns.py` | P1：Flash、cache、窗口与调度依赖模型 |
| `experiments/eval/cxl_prior_art/tests/test_conformance.py` | 下面 G1 的语义和资源守恒用例 |
| `results/eval/cxl_prior_art/20261128-giga/` | 分 `preflight/raw/accepted/rejected/summary` 保存收据、全部结果与图点出处 |
| `docs/notes/2026-11-28-cxl-prior-art-evidence.md` | 审稿意见→claim→实验→图的映射及未完成项 |

复用冻结 worktree 的 FlashANNS freeze/run/validate/aggregate 收据格式，选择具体文件并记录 diff，不能假定主 checkout 有同名脚本；新增协议与 baseline 单独放置。当前没有实现 CLI，计划不编造已存在的可运行命令。

每个 run 必有 `implementation_origin`、`evidence_type`、`variant`、`coverage`、`unsupported_features`、`comparison_group_id`；证据类型只使用 `native_software_measured`、`workload_counted`、`architecture_simulated`。另含 source commit+diff、binary/config/data/query/trace hash、H/C 实际峰值、CPU、计时域、offered/completed、SLO 判断、pre/post snapshot 和失败原因。

### G0：冻结环境与输入

- [ ] 刷新 giga 的内存、页放置、CPU/设备身份、盘余量与其他作业；记录可供实验的资源，禁止静默使用别人正在占用的预算。
- [ ] 为两个 baseline 建立论文→机制→独立选择→测试的覆盖表；没有作者代码是已接受前提，不再阻塞于寻找作者 artifact。
- [ ] 固定隔离源码及已有 CPU+CXL 文件的 hash；建立上述数据分割和磁盘峰值预算。
- [ ] 重算 corpus/query/GT hash；独立精确 top-10 校验 100 个正式查询（含 0、4999、9999，其余 seed 20261128），校准和预热查询另验；保留 ties/metric 的处理规则。

### G1：功能与预算资格

- [ ] CA1 fixture：图 0→{1,2}、1→{3}、2→{3,4}；hop 为 [0,1,1,2,2]；等长记录容量 2 时缓存 ID 0/1。缓存满和同 hop tie 都有确定输出。
- [ ] CA2 fixture：prefetch 只使用当时可见候选；记录有用、无用、过晚三类请求；开关不改变搜索结果。不得读未来候选 trace 来做预测。
- [ ] 主机距离 fixture：q=[1,2]、v=[3,4] 的 L2 squared=8、inner product=11；MIPS 的候选排序/终止对照精确参考。CA4/CO3 的维度分片和 64B 管线 reference 推迟至 P1。
- [ ] CO1 fixture：三个设备，A 已在 0、B 已在 1，新 cluster 邻接 A/B，等可用容量时放到 2；容量不足必须拒绝，tie 按剩余容量和稳定 ID 处理并记录独立选择。
- [ ] CO0/CO2：RR 与 adjacency 保持 cluster/probe 不变时 top-k 相同；全 probe 的 tiny exact 模式等于 brute-force，不能要求一般 ANN 自动等于 exact。
- [ ] 后端：in-use window 不被回收；相同 page 共享读取、引用计数正确；短读/错误不返回伪结果；队列与内存满时有 backpressure，等待计时不消失。
- [ ] 六个搜索族各通过一次 100-query smoke；500-query 参数检查同时承担 pilot 的峰值/耗时采样，不另外扩一套 pilot 矩阵；验证 H/C 页放置和原始记录。

### G2：原生正式测量与因果证据

- [ ] 冻结 H/C、recall/SLO、每方法搜索参数、两档主负载与校准轨迹；只执行 M1/M2/M3，遵守 81 次正式和 168 次含准备的上限。
- [ ] 收集原始逐请求时间、结果、流量、CPU 和页放置；所有失败进入 rejected，不能挑方向排除。
- [ ] 聚合拒绝混合 metric、query manifest、native/model 或 comparison group；图点逐一映射到 raw run。
- [ ] 给出内存不可行区、最高通过点和 censoring；机制结论只覆盖通过同搜索/同结果验证的比较。

### G3：P1 的架构模型资格与论文边界（不属于最小 P0）

- [ ] 建立每算法自己的依赖 trace 和资源模型，通过功能守恒与可实测路径校准。
- [ ] 固定文献参数、未知区间和 held-out 负载；通过的模型进入 S1/S2，未通过的留为探索性证据。
- [ ] 完成 S3；仅在参数合理区间内结论稳健时做相应架构主张；有翻转则报告条件。
- [ ] 更新证据表与重投说明，保留负结果及无法完成的硬件验证，不以 deadline 降低证据标签。

## 9. 优先级、交付门槛与停止条件

P0 顺序：**G0 → 共同后端与核心三个软件方案 → CXL-ANNS 资格 → Cosmos 资格 → G1 全部通过 → M1/M2/M3 → G2**。准备上限与实施风险均在前文；baseline 未齐时可完成独立部分，但不能将不完整 P0 写成完成。P1 的 D1–D3 / G3 和 P2 不自动启动，也不自动启动子代理。

首个交付是三张图、一张资源/覆盖表和两个机制说明；完整架构模型为独立的后续交付。主要工期风险是两个 baseline 和共同后端的实现，而非 81 个 timing trials 本身。若无法在投稿前完成 baseline 资格或专用架构证据，应明确缺口并收缩主张/讨论投稿节奏，不能以 CPU 软件结果替代完整 SoTA 胜出证明。

先完成 pilot 才给 wall-clock 工期。OSDI 2027 的外部时间约束为 America/New_York：摘要 **2026-12-01 17:59 EST**，全文 **2026-12-08 17:59 EST**，见 [官方 CFP](https://www.usenix.org/conference/osdi27/call-for-papers)。这些日期不是对独立实现能在截稿前完成的承诺。

遇到数据/GT 不符、页放置错误、资源不足、其他作业干扰、必须改驱动/裸盘/分区，或需要改变已冻结实验对象时，暂停受影响链，给出证据、影响和选项；不自行变更平台或修订已接受数据。缺作者代码本身不再触发停止；缺某项机制的可验证定义则限制其相应 claim。

## 10. 已有身份记录（沿用此前核验，不代表本次刷新）

- 本地 `/root/chukexin/CXL-ANNS-KX` HEAD：`7a58541f0b8f161e2262d029c992139c86470750`；存在其他本地修改，本次只更新此计划。
- 冻结评测 `/root/chukexin/CXL-ANNS-KX/.worktrees/eval-flashanns-10m` HEAD：`10c9ab8105d10d340ecb35e917f3ddb70b95663e`；也有本地修改，运行身份须包含 diff。
- 远端 `/root/CXL-ANNS-KX` HEAD：`b690854649a1872f9cc991206ca9778ebc32fd63`；论文有修改；`experiments/cpu_cxl/`、`results/cpu_cxl/` 为未跟踪文件，不会自动随 worktree 迁移。
- 现有 CPU+CXL HNSW 是 placement 控制组，不是 CXL-ANNS/Cosmos。`bench.cpp` SHA256：`93f78ac31b3b08ef4ee0ebd9997a947786cc248682d492edd89c3cc6cce48cb0`；`verify_platform.py`：`91c61c0f17b2fc06eaa87863474ef7c324756dba5898a48ab6bf4ee577908094`；HNSW commit：`3f3429661187e4c24a490a0f148fc6bc89042b3d`。

可优先复用的远端数据目录：`/root/CXL-ANNS-KX/experiments/cpu_cxl/data/t2i10m/`。此前清单与本地冻结 manifest 一致，本次没有重新读取大文件计算 hash：

| 数据 | SHA256 |
|---|---|
| 10M × 200 FP32 base | `b4f3cbdff1dbba0971fb2e1af7bc2a377e9597cfa349c1a141b1066e10df84f6` |
| 10K query | `2a520db6f53400df11ccaa758893da6b22cabef9c17f27ac508ffc67d9160fa0` |
| top-10 GT | `a3c7b1963d7049c263def63264279c1dc01107de7f28484021fd32fbfa85279b` |

正确 corpus 是官方 base.1B 的前 10M 行。`rejected_t2i_subset.json` 保留另一个下载文件不匹配 GT 的记录；本地冻结 base hash 与正确前缀一致，不能据文件名推断本地已接受结果用了错误子集。

## 11. 本次文档自检

- [x] 主线已改为固定 H/C 预算下、匹配 recall 与 SLO 的服务能力。
- [x] 不依赖作者代码；两个 baseline 的 P0 工作量、风险、资格门槛与 P1 设备机制分别列明。
- [x] P0 收敛为三图一表、81 次正式运行；短 smoke/recall/负载探测分别设上限，含准备最多 168 次。
- [x] 强异步对照和固定 PQ/布局的 2×2 消融回应创新性质疑。
- [x] giga 的真实 CXL 软件测量、普通文件后端、专用硬件模型分开命名和出图。
- [x] 推迟实验同步缩小主张；保留负结果、模型不确定性、dtype 风险与硬件证据缺口。
- [x] 本次仅更新计划文档，未执行实现或实验。
