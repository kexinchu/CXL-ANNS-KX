# FlashANNS：五组补充实验的详细设计

日期：2026-12-04 UTC。状态：**设计方案，尚未执行**。

本轮按照 `personal-paper-writing` 和 `systems-paper-evaluation`，只读核对当前稿件、冻结实验记录、giga 上的数据与复现收据，并制定实验协议。本轮没有启动性能测试、构建索引、修改运行时代码或论文正文。下文的线程数、预算、样本数及参数网格都是新实验的建议值，不是已有结果。

本文件沿用本轮讨论的五组编号：F1 强异步对照，F2 主机内存与规模，F3 CXL 差异，F4 阶段与长尾，F5 第二种搜索实现。它与 `evaluation-round2-20261204-experiments.md` 的 E1–E6 编号不同。此前 CXL/Cosmos P0 计划的运行上限和已接受批次不被本文件自动替换；本文件列出分阶段候选矩阵，不授权一次性运行全部组合。

## 1. 先固定要验证的论证

目标是：在保持检索质量、明确主机内存与 CPU 成本的条件下，将全精度向量放到后端，利用确定的候选集合组织取数，并让其他查询覆盖取数等待。

| 实验 | 必须回答的问题 | 回应的审稿关切 | 什么结果会收缩论文主张 |
|---|---|---|---|
| F1 | 已有良好异步执行时，确定候选后取数及 all-ready 精排还带来什么？ | 预取是否常见优化，基线是否太弱 | 强异步追平；提前取数或渐进精排更优 |
| F2 | 相同质量下，主机究竟省了哪些驻留状态？扩大语料后还能服务吗？ | 系统目标、公平资源、大规模 | 必需元数据/窗口占用过大，紧预算下失去性能 |
| F3 | 与 CXL 内存方案有何可测区别？与普通 NVMe 的差别来自哪里？ | CXL-ANNS/Cosmos 缺失，接口与机制混淆 | 只有软件策略收益，没有实体接口证据 |
| F4 | 等待转移到了哪里？同并发下调度是否有效，秒级长尾因何出现？ | 归因不足，服务性能与稳定性 | 仅增加槽位有收益；异常未定位或负载下退化 |
| F5 | 同样的执行原则能否用于另一个实际搜索内核？ | 只针对单一实现的特化 | 需要改搜索语义，或者收益仅在原内核成立 |

多台主机共享一个 CXL SSD 继续作为部署动机。以上五组都不证明多主机副本节省、隔离、公平性或共享吞吐。

## 2. 当前可用材料与运行前条件

### 2.1 giga 的只读核对结果

用户已确认 gaia 指 SSH 别名 `giga`。2026-12-04 检查到：

- 主机名 `threadripper`，48 个逻辑 CPU；node 0 约 14.9 GiB，node 1 约 122 GiB。现有复现将 node 1 用作 CXL System RAM。正式运行仍须核验 CPU 拓扑、CXL 地址范围及每个内存对象实际落点。
- 根盘剩余约 10 GiB，不能直接准备 LAION-10M/25M 的新增向量、索引和镜像。`/tmp`、`/dev/shm` 是内存文件系统，不能作为新增 Flash 容量或持久实验空间。
- swap 几乎已满，node 0 空闲很少；这些快照不能单独证明正在换页，也不能证明有可用实验窗口。正式计时前需检查目标进程换页、节点占用和其他任务干扰。
- 未执行清理、迁移、停服务、改变 NUMA/驱动配置。需先落实持久存储及可用实验窗口。

**已有 CXL-ANNS 独立复现：**

`giga:/root/cxlanns-native-20261128-v2/results/completion.json` 记录 12 次完成的正式运行，即四配置、三重复；另外的 100-query 诊断不计入这 12 次。配置是 base、8 MiB hop cache、depth-1 邻接预取、cache+prefetch。收据标记输出匹配固定 FAISS 参考，计时环境为 `shared_host_exploratory`。

该路径是 CPU + CXL 的独立软件机制复现。没有端点 DSA、跨端点维度分片或完整硬件调度。它可以复用作正确性与局部机制证据，不能直接标为完整 CXL-ANNS 的性能点。历史的 64 MiB host allowance 是分配估计，不是总驻留内存限制。

**发现的具体准备问题：**

`giga:/root/cxlanns-repro-20261128/commitann-t2i10m-streaming-v1/receipt.json` 标记 `success=false`、`performance_result=false`；图导出返回 2。`export-graph.log` 为 `CHECKED_GRAPH_ERROR Vamana graph is not fully reachable`。虽然 `graph.bin` 文件存在，也不能作为合格输入。须检查源图、导出语义与检查器，或核验并复用论文中已经接受的图；不跳过检查器，不把另一个 NSG 图直接替换成 Vamana。

### 2.2 数据集分工

| 数据集 | 数据与距离 | 测试用途 | 当前可用性 |
|---|---|---|---|
| SIFT1M | 1M × 128，FP32，平方 L2；10K queries，GT top-100 | F3 复现核验；F5 第二内核 | giga 已核对 base/query/GT 文件头和大小 |
| T2I-10M | 10M × 200，FP32，原始内积；100K public queries | 五组共同主数据；主目标 Recall@10 ≥ 0.92 | giga 已有 base、100K queries、公开 GT、10K 子集及 NSG 图 |
| YFCC-10M | 10M × 192，L2；源 uint8，当前执行为 FP32 | F1 跨距离/维度确认；目标 ≥ 0.90 | 有冻结记录；历史源路径当前本机不存在，需重新定位；100K queries 来自归档元数据 |
| LAION-10M | 10M × 512，FP32，原始内积 | F1 高维确认、F2、F4 长尾；目标 ≥ 0.90 | 有冻结记录；需重新定位实体文件；源 queries 约 50K 是按归档字节数推得，须读文件头确认 |
| LAION-25M | 25M × 512，FP32，原始内积 | F2 同一数据家族的规模扩展 | 归档指向 25M 源语料；新索引、GT、布局和运行空间尚未就绪 |

全精度向量 payload 的推导值：T2I-10M 约 7.45 GiB，LAION-10M 约 19.07 GiB，LAION-25M 约 47.68 GiB。它们不含图、PQ、padding、缓存、映射及临时构建文件。实际准备空间必须按文件格式及构建峰值单独估算，不能只预留 payload。

YFCC 的 uint8 源向量约 1.79 GiB，FP32 展开后约 7.15 GiB。容量主图优先使用原生 FP32 的 T2I/LAION；不能用四倍展开迫使原生 uint8 基线装不下，再据此宣称容量优势。

### 2.3 可以直接定位的 giga 输入

| 用途 | 路径 |
|---|---|
| SIFT base/query/GT | `/root/CXL-ANNS-KX/experiments/cpu_cxl/data/{base.fbin,query.fbin,gt.ibin}` |
| SIFT NSG | `/root/cxlanns-repro-20261128/sift1m-nsg-v1/data/{graph.cxns,index.faiss}` |
| T2I base/public queries/public GT | `/root/CXL-ANNS-KX/experiments/cpu_cxl/data/t2i10m/{base.fbin,query.public.100K.fbin,gt.public.bin}` |
| T2I 10K query/GT | 同目录 `{query.fbin,gt.ibin}`；已核对为 first-10K queries、top-10 GT |
| T2I NSG MIPS 图 | `/root/cxlanns-repro-20261128/t2i10m-nsg-v1/data/{graph.cxns,index.faiss}` |
| T2I NSG 已有正确性参考 | `/root/cxlanns-repro-20261128/t2i10m-nsg-reference-L400-q0-99-v1/data/`；仅 100 queries，不是完整 10K 性能验收 |
| native 复现源码/runner | `/root/cxlanns-native-20261128-v2/source/`；`build/native_runner` |

T2I 的公开 `gt.public.bin` 包含 IDs 和 distances，不能把整个文件当成只有 IDs 的 `ibin`。现有 `index.hnsw` 与 NSG 图属于不同算法，不能互换后继续使用 CXL-ANNS 名称。

## 3. 所有新实验共用的协议

### 3.1 查询集、训练集与真值

建议为新批次建立独立的 query manifest，以下 ID 均指源查询文件的零基 ID，范围包含两端：

| 集合 | T2I/YFCC/LAION 建议 ID | 数量 | 使用方式 |
|---|---|---:|---|
| 正式测试 | 0–9999 | 10,000 | 只用于冻结配置后的报告 |
| 参数选择 | 10000–11999 | 2,000 | recall、缓存/预取/执行参数选择 |
| 预热 | 12000–13999 | 2,000 | 建立独立的暖缓存状态，不计入测试 |
| 布局训练 | 14000–21999 | 8,000 | 只从这些查询的候选访问训练 co-use layout |
| 布局验证 | 22000–23999 | 2,000 | 比较布局参数，不使用正式测试查询 |

T2I 的 first-10K 已核对。YFCC/LAION 必须先还原旧 10K 子集的源 ID 与排列；若不等于上述集合，保留旧结果的身份，并给新协议独立批次，不能声称新旧测试集相同。检查所有集合的 ID 交集及重复向量；已发表 public test 不是秘密 holdout，应称本项目的固定评测集。

SIFT1M 只有 10K queries：新增实验使用 0–999 调参、1000–1999 预热、2000–9999 测试，共 8K 测试查询。F5 初轮使用 original-ID layout，不需要另外占用 SIFT 查询训练布局。历史 CXL-ANNS 的 10K 测试及 first-100 warmup 保留原口径用于复现审计，不能与新 8K 实验混合。

对每个规模和距离定义分别确认 exact top-10：

- T2I 保留原始内积，不能无说明地单位化成 cosine。L2 的平方变换不改变排序，但报告统一距离名称。
- 复用 GT 前检查 corpus hash、N、metric、query IDs 与 vector-ID map。候选重排之后先映射回原始向量 ID 再计算 recall。
- LAION-25M 必须重新计算 25M 全库的 exact GT；10M GT 不能复用。LAION 的额外调参查询也需要对应 GT；布局训练和预热本身不要求 GT。
- GT 计算使用分块穷举和全局 top-10 合并，避免隐含装载全部向量到主机；先对小子集双实现交叉校验。近似索引的输出不能充当 exact GT。保存生成命令、数值精度、ties 规则和哈希。
- PQ/codebook 使用独立的 corpus training sample，记录 seed 与 IDs；不以测试查询结果选择 codebook。缓存或预取调参不得窥视正式查询的最终候选。

### 3.2 质量对齐和运行顺序

- 所有正式点 top-10。T2I ≥ 0.92、YFCC/LAION ≥ 0.90，F5 SIFT 主目标 ≥ 0.95。这些是预先约定的研究工作点。
- 内部机制变体固定同一图、PQ、候选集和距离内核，要求逐查询 candidate/output identity 一致。不能靠减少精排候选加速。
- 不同搜索系统可以选择不同 L/efSearch/probe，按同一目标比较实际 recall。先在 calibration 集选择参数，再冻结测试；测试 recall 不足的点显示为未达标，不在测试集上重调后只保留成功结果。
- 内部 L 的起始网格沿用 50/100/200/400/800/1600，需要时预先扩到 2400/3200。旧 T2I/LAION L=400、YFCC L=50 只是校准起点，不保证新批次仍达标。
- 五次独立运行，运行块 seed 建议 42–46；各系统共享对应块的查询排列与到达序列，随机化系统顺序。固定 index 时，这五次是计时重复，不代表五种独立数据集或五次索引训练。
- 冷启动和预热后稳态分开。冷启动从空应用缓存开始，报告整个固定查询序列；稳态统一使用独立预热集合。重建缓存只作用于实验自己的状态，不全机 `drop_caches`。

### 3.3 新实验的资源基准

以下是建议的共同软件平台，**不是当前 FlashANNS 已具备的可直接运行配置**：普通 NVMe 文件 → 有界 CXL DRAM cache → host reranking buffers。需适配共同后端、验证页放置和内存核算后，才能用于固定预算实验。

| 项目 | 建议主值 | 控制方法 |
|---|---|---|
| 服务端 CPU | 8 个物理核，所有 helper 包括在内 | 核对 sibling；固定 affinity；记录 CPU 时间，不以线程数代替预算 |
| 内部 search/copy | 4 search + 4 copy | F1/F4 每个因果对照保持相同分配 |
| 活跃查询 | K=8；另测 K=1 边界 | K 是查询槽位，不是线程或 I/O 深度 |
| Fetch admission | Qmax=4 batches | 所有推测和正式读取共用预算；另记录在途 bytes/pages |
| 后端在途 I/O | 上限 16 个请求 | 与 Qmax 分别计数；不能把 batch 数当硬件队列深度 |
| Host DRAM H | 主点 8 GiB；F2 扫 4/8/12 GiB | 图、PQ、映射、窗口、队列、栈、运行时及可归属 cache 全计费 |
| Host 窗口 | 全服务 reranking buffers 合计 ≤1 GiB | 不允许额外初始副本逃逸预算；transfer buffers 另设 ≤256 MiB，仍计入 H |
| CXL DRAM C | 主点 4 GiB；F3 宽预算 16 GiB | C 是所有 CXL 驻留对象的合计上限，不是每个缓存各有 4/16 GiB |
| 后端 | 同一块 NVMe、普通测试文件 | 有界对齐 direct I/O；检查无隐藏 page-cache fallback；不覆盖裸设备 |

独立负载发生器使用服务预算之外的核，并单列它的资源；所有系统同样处理。完整系统比较允许 PipeANN 等在 8 核总额内调整自己的线程分工，但参数选择机会相同。机制比较则不改变分工。

H 与 C 是分别核验的应用内存预算：使用显式 arena、NUMA placement、`smaps`/NUMA 统计及 allocator 高水位交叉核对。共享文件/对象去重，不能把 RSS 与其中已包含的数组再次相加。无法准确归属的内核开销、页表等单列，不能据应用预算宣称整机 TCO 相同。

现有 `vmem_sw` 的 4 GiB 软件 cache 和 28 GiB 逻辑 RAM region 在主机上，必须计入本机实际驻留；不能改标签后从 H 扣除。CXL DRAM + NVMe 的软件组合也不等于实体 CXL SSD 控制器。若共同后端尚未通过资格检查，先做现有平台的内存清点和局部对照，不填入“同 H/C 预算”的主图。

加载也必须有界；离线建索引允许不同资源，但单独报告构建峰值、最终索引和加载开销。12 GiB 的 H 点须先确认 giga 能提供相应运行窗口，不能把共享机器无法分配预算误报为算法容量不足。

## 4. F1：强异步对照，区分取数与精排时机

**假设。** 先固定候选可能减少无效 payload 读取，但会失去与本查询遍历重叠的机会；all-ready 可能简化精排，却需要等待最后一页。实验必须允许两种取舍中的任一方获胜。

### 配置

在同一程序和同一调度器里实现以下四种模式。首轮使用 original-ID layout、单页请求、关闭 extent coalescing，避免请求合并与取数时机混在一起。缓存重用、去重、CPU 预算、候选、页粒度及调度保持一致。

| 模式 | 何时取 full-precision vectors | 何时精排 | 用途 |
|---|---|---|---|
| D：同步 demand | 精排访问缺页时 | 逐步遇到缺页 | 保留原有参照，不单独承担新颖性证明 |
| E：在线提前异步 | 遍历中的当前候选，commit 后补齐 | 最终所需页全部就绪 | 与 C 比较取数时机 |
| C：commit 后异步 | 候选固定后并发取数 | 全部所需页就绪 | 强异步基本对照 |
| P：渐进精排 | 与 C 同样在 commit 后取数 | 某向量的全部页可用即精排 | 与 C 比较 all-ready 的取舍 |

E 的初始预取宽度选 4/16/64 个当前最佳候选，在 calibration 集选定；最终候选未确定前不能读取最终集合。与 C 共用相同的队列、在途字节上限和缓存空间；允许重复发现去重，并记录候选被替换后的无效请求。不能用故意过大的 lookahead 制造弱对照。

C 与 P 使用相同的提交候选、fetch planner 和批次预算，不因精排过部分候选而删掉未处理候选。F1 的隔离版本保持页保留规则一致，避免 P 通过提前释放窗口额外改变缓存容量。P 要处理跨页向量、重复完成和 out-of-order completion，最终全部候选恰好精排一次。实际运行中的请求差异仍须记录，不能假定多查询交错下物理 I/O 序列完全一致。

### 数据、最小矩阵与指标

- T2I-10M：4 模式 × K={1,8} × 5 次 = **40 次正式运行**。K=1 仍使用同样的 CPU 上限和 copy pool，实际利用率另报。
- LAION-10M：同样 40 次，检验高维下传输/计算比例变化。
- YFCC-10M：只补 K=8 的四模式，20 次；不立即追加全 L × K × cache 扫描。
- 先完成 T2I，再根据资格检查决定何时进入其余数据集；不按结果是否有利选择是否报告。

每个点记录实际 recall、QPS、mean/P99，以及 F4 的事件；另记录 fetch 首次发起时间、commit 后关键等待、逻辑请求页、后端 read bytes/ops、额外读取页、copy/install/rerank CPU 时间。

推测命中分开定义：查询局部 useful 为“所取页面属于该查询最终 Pq”；未用于本查询但稍后被其他查询使用，另列跨查询 reuse，不能直接全部称为全局浪费。Coalescing 额外页与推测额外页分开。

**结果形态。** 两组配对图：E↔C 展示取数等待与流量的取舍；P↔C 展示精排启动与 CPU/尾延迟的取舍。给绝对值和逐重复配对比率。D→C 的总收益不能单独证明候选 commitment 新颖。

**判定。** E 更快且流量可接受时，收缩“等待 commit 更好”的适用条件。P 更快时，不能把 all-ready 写成普遍最优。如果普通 commit-async 已实现当前机制，则承认重合，转由 F4 检验是否仍有独立调度收益。

## 5. F2：主机 DRAM 预算和更大规模

**假设。** 将向量放到后端可以改变容量需求，但主机 graph/PQ/maps 仍随 N 增长；实际可用范围取决于这部分必需状态、窗口和缓存成本。

### 比较对象与预算

1. 完整 FlashANNS 软件配置，含已验证的请求组织与调度。
2. 强异步对照 G：同图/PQ/layout/planner、同缓存与资源，使用通用 completion-driven ready queue。不能人为加入 cohort barrier、队头阻塞或少给 copy workers。若代码审计确认 G 与完整配置等价，合并为一个点并如实报告。
3. PipeANN：保留其原生索引与 I/O 组织，在同一 corpus、同一物理 NVMe、同 H/C 上限及总 CPU 预算下独立达到 recall。只比较实际上使用的资源，不强制它消费 CXL cache。

固定 C=4 GiB，H={4,8,12} GiB。每档都报告实际 host 与 CXL 高水位、稳态占用、整个加载过程峰值、缓存大小及窗口占用。先做可行性检查，再计时。

### 数据与最小矩阵

| 阶段 | 数据 | H | 方法 | 正式运行上限 |
|---|---|---|---|---:|
| 主线建立 | T2I-10M | 4/8/12 GiB | FlashANNS、G、PipeANN | 45 |
| 更高维确认 | LAION-10M | 4/8/12 GiB | 同上 | 45 |
| 规模扩展 | LAION-25M | 8/12 GiB | 同上 | 30 |

每个合格配置五次。LAION-25M 的 H=4 GiB 先只检查可行性：沿用当前三类数组表示的 payload 推导约 5.10 GB，已经超过 4 GiB，不必为了制造失败再完整跑测。最终仍以实际表示和驻留核算为准。

在同一个 LAION 家族使用嵌套的 10M/25M base、相同测试 query IDs、分别生成的 GT，并记录两套索引构建参数。这个比较能支持 10M→25M 的扩展，不能外推到 billion scale。

### 输出与解释

- 内存构成图：graph、PQ、maps、rerank/transfer、cache、scratch/runtime；另列 CXL 驻留和磁盘占用。主机实际驻留而非数组 payload 才能支撑节省。
- H–QPS 与 H–P99 曲线，标每点实际 recall；未达 recall 的点不进入合格性能前沿。
- N–host-state 小图，说明随规模增长的是哪些必要结构；固定缓存不会令必要状态变为常数。
- “满足质量与研究延迟目标的最低已测试 H”需要同时满足 F4 的 open-loop 条件；单个闭环 QPS 点不能证明该服务能力。
- `capacity_infeasible`、资源窗口不可用、`recall_unmet`、`latency_unmet` 分开，不能都画成 0 QPS。

这组最关键的结论不是“有更大数据集”，而是“在明确的主机预算中，以什么性能代价保留了检索能力”。

## 6. F3：CXL-ANNS、Cosmos 与普通 NVMe 分层比较

必须把三类证据分开：真实 CXL 内存上的软件机制、完整架构模型、实体 CXL SSD 对照。它们可以共同解释区别，不能放在同一柱图中跨平台计算 speedup。

### F3a：先利用 giga 已有 CXL-ANNS 复现

**SIFT1M 核验。** 审计现有 12 次的输入/可执行文件 hash、逐查询输出、页放置和资源收据，先不重复运行。保留 R=32、L=150、k=10、单 search thread/单活跃查询及旧 10K 协议。历史结果属于共享主机探索数据；若需要可比较的新计时，再使用新的 8K split、四配置、五重复，共 20 次，并重新按校准集选择 L。

**T2I-10M 扩展。** 复用已有 NSG MIPS 图与 public query/GT。先从旧 100-query reference 扩展为完整测试输出与 recall 检查，再在 base/cache/prefetch/both 四配置下固定同一 L，五重复，共 20 次。按实际查询工作量计入完整 CPU 时间。此小矩阵仍为单查询软件机制对照，不能直接充当多查询服务曲线。

native runner 的距离实现覆盖 L2 与负内积，但这不代替 T2I 的完整资格检查。保持既有 NSG 算法，不用 HNSW 替代。其预取对象是遍历中的邻接数据，FlashANNS F1 预取的是全精度精排向量；分别记录 adjacency bytes 与 vector bytes，不把两者混成一个“prefetch hit rate”。

**论文图表。** 一张机制覆盖表及一张四配置配对结果图：recall、QPS、host/CXL footprint、逻辑缓存/预取统计。没有硬件链路计数器时不声称实测节省了多少 CXL link bytes。

### F3b：与容量主线对齐的完整软件比较

在共同软件框架和服务适配均合格后，使用 T2I-10M、H=4 GiB、C={4,16} GiB、相同质量与 8 核上限，比较 FlashANNS-SW、G、CXL-ANNS-IND-SW。最多 3×2×5=30 次闭环确认，随后仅把需要的合格点接入 F4 负载协议。C=4/16 GiB 分别覆盖紧预算与更充足的 CXL 容量，配置值在正式测试前冻结。

现有单查询 runner 需要有界、多查询服务适配。共享只读图/向量可以复用，独占 scratch 和缓存必须计费；不能把八个进程的八份向量副本当成不可避免的基线成本，也不能藏起实际副本。所有算法原生允许的摆放与编码都应有合理校准机会。

若全内存表示在给定 H/C 下装不下，报告容量不可行，并保留宽预算下的性能。不得偷偷加 SSD 后端后仍标成原 CXL-ANNS；若另研究混合版本，另起名称和结论。

Cosmos 需要独立核验 clustered search、placement、shard/merge、质量及资源账。目前没有在本轮核实到可直接进入同图的合格完整实现。若补主机实现，标 `Cosmos-IND-HOST`，通过资格检查后加入相同两档预算，另加最多 10 次闭环确认；不以 CPU 代跑就宣称复现了 GPC/rank-PU 的加速。

### F3c：接口优势与完整架构的条件实验

如果论文保留“实体 CXL SSD 接口优于普通 NVMe”这一结论，需要真正的 2×2 对照：

| | 强异步 G | 完整策略 |
|---|---|---|
| 普通 NVMe | NVMe-G | NVMe-F |
| 已资格验证的物理 CXL SSD | CXLSSD-G | CXLSSD-F |

主数据 T2I-10M，固定搜索、质量、H、CPU、缓存状态、查询并发与底层介质条件，五重复，20 次。计算同接口内的策略收益与同策略下的接口差异，并检查交互。若底层 NAND、控制器或设备数不能匹配，应报告为端到端硬件配置差异，不能归因于协议本身。

giga 的 CXL System RAM 不是物理 CXL SSD。普通 NVMe 文件加 CXL cache 可以验证分层软件方案，但不能填写上表第二行。没有实体路径时，此实验明确保留待验证，摘要和引言收缩接口优势措辞。

若补 CXL-ANNS/Cosmos 的完整架构模型，需要三者在同一已校准模拟框架、相同 corpus/metric/recall、统一链路和内存条件下比较。先审计已有 accepted run 的功能、配置、hash 与终态，再补缺项；不能只看旧 summary 或服务是否运行。输出单独模型图与参数敏感性，不与 native QPS 相除。本次不恢复任何旧 ARM/x86 campaign，也不把旧 accepted 数视作当前进度。

## 7. F4：阶段证据、同并发调度与长尾

### F4a：在 F1/F2 采集可解释的事件

所有时间使用同一 monotonic clock。每个 request 保存：计划到达、实际入队、admission、traversal start/end、commit、各批 fetch submit/complete、owner install、rerank start/end、response。同时记录 query ID、重复 epoch、worker、batch/page ID、候选/输出 hash。

全局采样 runnable queries、活跃槽位、fetch-batch 占用、copy worker 状态、在途 bytes、进程缺页/换页、块设备队列和 CPU 调度。详细 page-level 事件可抽样或只对异常窗口保留，但所有查询必须保留到达/完成与关键阶段时间。

先做 tracing on/off 扰动检查；建议预先把中位 QPS 变化 3% 或 P99 变化 5% 作为需要拆开性能/诊断批次的阈值。低于阈值也报告测得扰动，不称零开销。诊断计时不能悄悄替换主性能结果。

查询时间分解使用互斥状态：入口排队、遍历、等待准入、等待数据、等待 owner 安装/运行、精排、其他。渐进精排中 CPU 与 I/O 可重叠，必须用状态区间/关键路径而不是把每个 I/O duration 加起来。总 CPU time 与查询墙钟单独报告。

**输出。** 端到端延迟构成图；正常查询、最慢 1% 及超过 1 s 查询的阶段统计；固定规则选择的代表时间线，例如每个 run 的中位、P99 最近样本和最慢样本。不能只选最漂亮的一段，也不能用形状猜测锁竞争或设备原因。

### F4b：相同槽位下的调度

T2I-10M 主点 H=8/C=4 GiB，4 search+4 copy、K=8、Qmax=4、相同 planner/layout/cache：

1. static cohort=8，共享 copy pool；整组完成后补下一组。
2. dynamic K=8，共享 copy pool；一个查询完成即可补入。
3. dynamic K=8，每个 search worker 固定一个 copy worker，总 copy 仍为 4。
4. 通用 completion-driven G，使用相同数据就绪条件及资源；只比较代码审计确认存在的调度差别。

最多 4×5=20 次；第 2/4 项若语义和执行相同则合并，不制造差异。LAION 同矩阵作为后续确认。记录实际活跃槽位、空闲槽位、可运行查询、owner 延迟和 copy 利用率。静态 8 对动态 16 的旧差值不能用来证明解除 cohort barrier。

### F4c：开放到达和长尾稳定性

使用 T2I-10M 与 LAION-10M，各比较完整系统、G、PipeANN。主预算 H=8/C=4 GiB。正式到达时间预先生成，所有系统使用同一序列；保留现有等间隔发生器作为复现参照，新服务主实验建议 Poisson 到达，需先实现并验证，不能假称现有 runner 已支持。

- calibration 阶段，按研究目标 Recall 达标且 arrival-to-response P99 ≤50 ms，找 G 的最高通过的已测试到达率 λref。50 ms 是研究阈值，不是已有线上 SLO；额外展示 20/100 ms 敏感性，不事后改主门槛。
- 正式共同负载先取 0.5、0.9、1.1 × λref，冻结后所有系统共用。每点五次；两数据、三系统、三负载，最多 90 次。若 G 的最低校准率仍失败，继续降低校准率或报告未找到可用工作点，不从正式测试中选参。
- 每次至少 600 s，目标至少 100K completed requests；计划时按 offered rate 计算时长，上限先定 1800 s。达不到样本目标则如实报告 P99.9 的样本限制，不自动无限延长。长时间测试是独立预算，不能当作原 10K 测试的免费重算。
- 从固定测试 query pool 按每个 epoch 的固定 seed 重排后循环。100K requests 不等于 100K unique queries；重复访问下的稳态 cache 行为是该 workload 的一部分。
- 主延迟从计划到达时刻算到响应，包含入口和服务排队。另列服务时间与发生器迟到；生成器不得因服务慢而暂停计划时钟。
- 保存 offered/admitted/completed、超时、拒绝、排队高水位与 drain 时间；未完成请求保留为 censored/failed，不能从尾部统计里直接删掉。
- 默认停止发送后最多排空 60 s，仍有未完成请求则该点不能通过服务目标。对后半段 outstanding 预先设定有限窗口检查：末 10% 窗口的均值不高于首 10% 窗口均值加 K，且后半段线性趋势斜率不超过 offered rate 的 1%。同时公布原曲线；这些容忍值是本协议的检查规则，不能证明无限期队列稳定。

服务能力写成“同时通过 recall、P99、完成率、预算与排队检查的最高已测试 offered QPS”。建议各重复均通过才接受该点；最后一个测试点仍通过时只给下界。若要比较更高的服务能力，再预先增加 1.25/1.5/2×λref 等少量共同负载，不用插值假装测到了精确最大值。

**输出。** offered QPS–P99/P99.9 曲线、延迟 CCDF、超 1 s 的次数/总请求数、排队与并发时间线。原有 T2I/LAION 秒级极值保留为待解释观察；只有阶段事件定位后才能写具体原因。

## 8. F5：迁移到第二种实际搜索实现

**首选 HNSW-PQ 导航 + 外部全精度精排，使用 SIFT1M。** 它更换搜索内核，同时保留“导航结束后候选固定、精排需要外部 vectors”的适用条件。Faiss 提供 HNSW-PQ 与 base-search/refine 的结构，可据此实现适配，但它并不现成支持本文的有界后端、提前取数 hook 或调度。

原生 FP32 NSG 在遍历过程中就需要全精度向量，不能直接当作具有同样 commitment 边界的迁移实验。若为了迁移加了 PQ 并改变搜索，就须明确为一个新变体，不再冒充原始 CXL-ANNS。

### 初始配置

- SIFT1M：128D、L2，k=10；新增 8K 测试 split，Recall@10 ≥0.95。
- HNSW M=32，efConstruction=200；PQ32，即 32 个 8-bit subquantizers。PQ 训练用固定 seed 从 corpus 选择 100K vectors，保存 IDs；固定 construction 配置与最终 graph/codebook hash。
- 候选数 r={100,200,400}，efSearch={128,256,512}，只测 efSearch≥r 的组合；在 calibration 集选择达到 recall 的最低服务时间配置，然后固定。
- 全精度向量约 0.477 GiB，在普通 NVMe 文件中；CXL cache 上限 64 MiB，host reranking 窗口合计 64 MiB，transfer 上限 32 MiB，H=1 GiB。先检查实际 graph/PQ/scratch 是否容纳；不通过则报告并在正式测试前重定公共预算，不能隐藏超额。
- original-ID layout，不训练额外布局；host 只保留图、PQ 和有界工作状态。不能使用把全部 FP32 corpus 留在 host 的 `IndexRefineFlat`，然后宣称验证了外部容量。
- 仍使用 8 物理核总预算和 4+4 内部分工，K={1,8}；batch/I/O 限额与 F1 一致。

### 比较与输出

比较 F1 的 D/E/C/P 四模式，K={1,8}，五重复，共 40 次。E 需要在 HNSW 遍历中取得当前候选的在线 hook；只在最终结果返回后触发不算提前预取。实现必须保证 hook 不改变搜索结果。

记录 end-to-end traversal+fetch+rerank 时间、recall、候选 identity、流量和 CPU/内存。只回放候选 trace 能测试后端机制，不能替代本组完整搜索运行。

产出一张按搜索实现分组的相对收益图和一张适配/开销表。归一化只在各自相同索引和数据条件内进行，不拿 SIFT 的绝对 QPS 与 T2I QPS 相除。可同时把 F1 的 Vamana 结果作为另一分组，明确数据不同；若主张同数据的跨内核差异，则另建 SIFT Vamana 或在第二阶段用 YFCC，不能由跨数据归一化推出。

该结果最多支持“可用于另一种 PQ 导航后精排的实现”，不能写成适用于全部 ANN、任意 full-precision graph 或一般计算 workload。

## 9. 配套证据：布局、合并及成本

这部分不新增第六条主线，而是补足已有 design 中的支持机制。T2I 上用同一可执行文件比较 original/co-use layout × coalescing off/on，其他条件固定，五重复，最多 20 次。布局训练/验证使用第 3.1 节独立查询，正式测试不参与训练。若现有布局的训练 IDs 不能还原，就不能称为已排除测试重用。

报告逻辑页、实际 block read bytes/ops、cache reuse、QPS 与尾延迟，允许“读数减少而速度不变”。没有阶段证据时不强行归因为计算瓶颈。

分别记录 profile collection、layout construction、packing、map creation 的时间、峰值内存、临时/最终磁盘占用及部署加载时间。首次真实构建可给一次完整成本记录，不把单次成本画成五重复置信区间。placement 保持向量身份、图/PQ 及候选选择不变，分别校验 map 与完整性。

## 10. 原始数据、聚合和最终图表

### 10.1 每次运行的最小记录

```text
campaign/Fx/dataset/config/rep-N/
  run.json                 # 配置、版本、hash、证据类别、输入及终态
  queries.parquet          # 每个 request 的 IDs、事件、latency、recall/结果引用
  counters.json            # 逻辑页、块 I/O、CPU、内存与 cache 统计
  timeline.parquet         # 活跃槽位、队列、copy/owner 状态与系统采样
  stdout.log / stderr.log
  validation.json          # 候选/结果/placement/预算/生成器资格检查
```

`run.json` 至少包含：git revision+dirty diff hash、binary hash、编译参数、dataset/base/graph/PQ/layout/query/GT hashes、N/d/dtype/metric、原始 query IDs 与执行顺序、seed、L/efSearch/r、所有 feature flags、CPU affinity、K/Qmax/I/O depth、H/C 及实际 footprint、缓存初态、后端身份、设备路径、起止单调时间、到达/完成计数、return code、数据与模型证据类别。

建议将运行终态分成 `valid`、`capacity_infeasible`、`implementation_unqualified`、`resource_unavailable`、`invalid_interference`；质量/SLO/完成率作为独立字段，保留测量有效但性能不达标的负结果。

### 10.2 聚合规则

1. 先完成资格检查，再生成 `runs.csv`；失败或负结果仍留行，记录原因，不只导出成功项。
2. Recall@10 按原始向量 ID 计算；相同候选不等于结果正确，结果仍须核对距离/映射和 GT。
3. 闭环 QPS=完成查询数/全服务共同墙钟区间，不能平均各 worker 的 QPS。开放到达分别记录 offered、completed rate 与包含 drain 的总完成效率。
4. 每次独立计算 mean/P50/P95/P99/P99.9/max 和超 1 s 次数。正式图显示五次散点及中位数；置信区间以 run 为单位，并说明 n=5 的不确定性。不得把五次的所有 query 当作独立重复来制造窄 CI。
5. speedup 在同数据、同资源、同查询序列、同证据类别下逐重复配对，再聚合配对比率。无配对关系时明确标记；不能跨 native/gem5/不同设备批次相除。
6. I/O 分开列 logical requested pages、copy bytes、OS block bytes/ops、真实链路计数；只有最后一项才可称 link traffic，OS block bytes 不能称 NAND bytes。共享设备 counter 有干扰时该归因无效。
7. 长尾保留未完成/超时及样本数。重复查询流按 request/epoch 统计，同时保留 unique-query 数。长尾 CI 使用 run 或时间块，避免把强相关请求当 IID。
8. 图点反查表 `figure-points.csv` 列出每个点的 run IDs、过滤理由和计算版本；不得手填主图数字。

### 10.3 论文中的结果组织

| 顺序 | 图/表 | 读者应获得的结论 |
|---|---|---|
| 第一 | F2 内存构成 + H–performance + LAION 10M/25M | 容量目标是否成立，代价和边界在哪里 |
| 第二 | F1 E↔C、P↔C 的配对图 | 取数与精排时机各自改变了什么 |
| 第三 | F4 同槽位调度 + 阶段/长尾图 | 独立查询如何覆盖等待，代价是否转到排队/安装 |
| 第四 | F3 覆盖表、合格软件比较；模型/硬件分图 | 与最近工作的区别及证据层级 |
| 第五 | F5 第二内核 + 布局/实现成本 | 适用范围与实现成本，而非无条件普适性 |

执行顺序与论文讲述顺序不同：运行时先把 F1/F4 的控制和测量做对，文章中先回答 F2 的系统目标。

## 11. 分阶段执行建议

1. **数据与资格检查。** 审核 giga 已有 12 次；冻结 T2I/query/GT/graph 身份；处理失败图的来源问题；落实持久空间；验证共同后端、NUMA/预算、逐查询结果及事件扰动。此阶段先提供问题、证据、影响和修复选择，再做需要改变现有代码或硬件的操作。
2. **T2I 主线。** 优先 F1 的 40 次及 F4 同槽位对照，并同步采内存与阶段记录；F2 三档预算在预算资格通过后进行。若通用强异步已与完整方案等价，立即收缩比较，不继续堆近义消融。
3. **最近工作。** 复用 SIFT 证据并完成 T2I NSG 的资格与四配置对照；完整软件服务比较仅在适配/资源合格后启动。Cosmos 的缺项明确保留。
4. **边界确认。** 增加 LAION-10M、YFCC 检查和长时间开放负载，再做 LAION-25M；按新增容量估算持久磁盘/构建峰值，不挪用现有冻结结果空间。
5. **推广与成本。** 完成 HNSW-PQ 的实际适配及 F5，再补同版本 layout/coalescing 与离线成本。实体 CXL SSD、完整设备模型和多主机不隐含进入这批执行。

表内次数是每个子矩阵在所有配置都合格时的上限，未包含参数选择、smoke、GT/索引构建、trace 扰动检查。正式启动前另冻结这些准备任务的数量和资源；同一运行只有配置/输入/版本/初态完全相同时才可复用，不能把不同批次拼成五次重复。本轮不把所有上限求和后自动排队。

## 12. 参考与证据入口

- 当前稿件：`paper/sections/eval.tex`、`design.tex`、`impl.tex`、`discussion.tex`。
- 旧实验数据身份：`.worktrees/eval-flashanns-10m/experiments/eval/flashanns/{datasets,matrix}.json` 及 `results/eval/flashanns/manifests/`。
- 已有尾部与内存核算：`paper/evidence/primary-tail-*.csv`、`primary-tail-provenance.json`、`host-state-accounting.json`。
- CXL 独立复现本地入口：`/root/.codex/worktrees/cxl-anns-independent/CXL-ANNS-KX/experiments/cxlanns_independent/REPORT.md`。
- [CXL-ANNS 原论文入口](https://www.usenix.org/conference/atc23/presentation/jang)：CXL 内存池、邻接缓存/预取和硬件协作是不同机制层次。
- [Cosmos 作者全文](https://arxiv.org/html/2505.16096v1)：其完整内存及设备计算架构不能由主机代理的速度代表。
- [Faiss HNSW-PQ](https://faiss.ai/cpp_api/struct/structfaiss_1_1IndexHNSWPQ.html)、[Faiss IndexRefine](https://faiss.ai/cpp_api/struct/structfaiss_1_1IndexRefine.html)：支持 F5 的结构选择；实现时须核对固定版本 API，不能把当前文档签名直接套给历史 FAISS 1.7.2。
