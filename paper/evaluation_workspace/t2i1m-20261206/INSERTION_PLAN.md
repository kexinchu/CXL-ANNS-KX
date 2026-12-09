# 新 1M 结果如何进入当前稿件

2026-12-06 UTC。以 `/root/chukexin/CXL-ANNS-KX/paper/main.tex` 当前实际引入的内容为准，系统名称为 CommitANN。以下是插入和修改建议，本轮未改正文。行号是本次整理时的定位，后续编辑应同时使用 LaTeX label 找到对应位置。

## 建议采用的证据层次

当前三组 10M 主实验继续承担端到端收益、取数机制、调度及负载行为的论证。新 1M 数据中，CXL-ANNS 独立软件路径有完成的性能对照，可以形成一个边界明确的机制研究；另外三组只有质量校准，先作为补充材料和后续性能实验的工作点依据。

**当前可考虑新增一张主文机制图，不宜把三张新图都放入主结果。** CXL 图回应的是“已有图缓存、邻接预取在真实 CXL 内存上的效果如何”，尚未回答“CommitANN 是否优于完整 CXL-ANNS”。如果正文篇幅或贡献集中度要求更高，这张图也应优先移入补充材料，不能为回应 reviewer 而夸大它的地位。

新增材料不支撑三项更强结论：减少了多少主机 DRAM、优于固定资源的强异步基线、CommitANN 的性能收益已迁移到 HNSW-PQ。它们分别需要 F2、F1、F5 的服务实验。

## 插入位置总表

| 新材料 | 当前稿件中的建议位置 | 为什么放在这里 | 现在可写到哪里 |
| --- | --- | --- | --- |
| CXL 四配置配对图 | 在 [eval.tex:265](/root/chukexin/CXL-ANNS-KX/paper/sections/eval.tex:265) 后新增独立 §6.6，建议标题 `Software Mechanisms on CXL Memory`，label `sec:eval-cxl-software` | 让端到端结果、内部机制消融、负载分析保持连续，再讨论另一平台上的相关机制；不混入当前 Fig.7 的三组 10M 曲线 | 真实 CXL 上、固定单查询条件下的软件收益与边界 |
| Vamana/PQ、PipeANN 校准图 | 当前先放独立补充材料；后续 1M 服务对比完成时，在 [§6.1 Metrics and protocol](/root/chukexin/CXL-ANNS-KX/paper/sections/eval.tex:64) 后用小表交代工作点，完整图留在补充材料 | 校准解释参数选择，不承担性能贡献；先说明方法，再读取对应性能曲线 | 两套独立索引各自满足校准质量门槛的最小测试 L |
| HNSW-PQ 质量网格 | 当前先放独立补充材料；未来第二内核服务对照完成后，放在专门的可迁移性小节，作为性能图之前的简短设置依据 | 有合格搜索结果是迁移验证的前提，不能代替机制收益 | 11 个测试配置中有六个质量可行点，尚无服务参数选择 |
| 数据划分、真值与平台信息 | [§6.1 Experimental Setup](/root/chukexin/CXL-ANNS-KX/paper/sections/eval.tex:15) 新增补充实验设置段；完整身份和哈希放实验材料 | 解释为何新结果不能直接与旧 10M/Xeon 主结果相除，也避免测试集参与调参 | 1M 子集、独立真值、2K 校准与 10K 测试分离、真实 CXL 的范围 |
| 校验、失败点与账目限制 | 本目录数据和说明文件；必要的科学边界写入对应设置与 [Limitations](/root/chukexin/CXL-ANNS-KX/paper/sections/discussion.tex:4) | 保持结果可追溯，又避免把构建日志和验证数量包装成研究贡献 | 未过召回门槛的点保留；图不可达节点和资源核算限制披露 |

当前 `main.tex` 没有引入 `sections/appendix.tex`。该文件仍是旧的补实验占位清单，因此上述“补充材料”指本目录可独立检查的材料，不能声称已经出现在当前论文 PDF，也不据此假设会议允许不计页数的附录。

## 1. CXL 软件机制图：一节只回答一个问题

文件：[cxlanns-mechanisms.pdf](figures/cxlanns-mechanisms.pdf)。建议 label：`fig:cxlanns-software`。

本节要回答：在向量和图边驻留真实 CXL 内存时，图缓存和邻接预取能给独立 CPU 搜索路径带来多少收益？这是一项相关机制的测量，不是 CommitANN 的设计消融。不能把 Base 标成论文原系统，也不能把 Both 标成包含端点加速器的完整 CXL-ANNS。

段落组织建议：

1. **问题与条件。** 先说明测量这两个已有机制的目的，再说明独立软件实现的范围。giga 使用 AMD Ryzen Threadripper 7960X；搜索固定在 CPU2，一条搜索线程、一个活动查询。主机数组在 node0，向量与图边在物理 CXL System RAM node1，并有页放置检查。新 NSG 使用 L=200、k=10；四配置为 Base、8 MiB hop cache、depth-1 adjacency prefetch、两者结合。每次 2K 预热、10K 测试，五个配对 seed。详细设置在 §6.1，此处只保留理解图所需条件。
2. **观察。** 先给总体趋势：预取产生小幅收益，单独缓存接近基准。配对吞吐变化分别为 +0.22%、+3.73%、+3.83%；配对 P99 变化分别为 −1.08%、−2.59%、−2.89%。正文保留“预取约 3.7%、结合约 3.8%”等少量关键数字，其他数值由图和表承担。所有测试 Recall@10=0.95032，逐查询结果及搜索工作量验证一致。
3. **有限解释。** 这支持该配置下软件机制有有限收益。没有流水线停顿、硬件事件或链路流量证据时，不将缓存收益小解释为工作集、带宽或预取污染已经得到证明。不声称统计显著、普遍无效或两种机制存在显著协同，也不据此否定原论文含加速器的完整系统。

图的两个面板分别展示 QPS 和 P99 的五个配对比值，横线是五个比值的中位数。先按 seed 除以对应 Base，再取中位数；绝对 QPS 中位数可作为量级说明，但不用于重算配对百分比。不把五次重复当五个独立数据集，也不沿用现有主图的 95% CI 描述。

选择 Evaluation 尾部而不是 Motivation，原因是这组实验并没有比较“遍历阶段的图信息预取”与“候选集确定后的向量页获取”。当前 [motivation.tex:35](/root/chukexin/CXL-ANNS-KX/paper/sections/motivation.tex:35) 关于多余向量读取的分析仍由原有证据支撑；这张图不能证明其中的因果解释。

## 2. Vamana/PQ 与 PipeANN：用来解释工作点

文件：[vamana-pipeann-calibration.pdf](figures/vamana-pipeann-calibration.pdf)。建议 label：`fig:t2i1m-quality-calibration`。

两个独立面板各保留 L=50、100、200、400、800、1600 的全部六点。水平线是预先固定的 Recall@10=0.92 门槛，圆圈是满足门槛的最小测试 L：Vamana/PQ 为 L=200、0.95170，原生 PipeANN 为 L=400、0.94350。每点是固定 2K 校准查询的一次质量运行，没有人为补出误差棒。

分开绘图是为了说明各自的参数选择，而非暗示相同 L 代表相同工作量、索引、I/O 或资源开销。L=200/400 只是这个 1M 子集和这两套索引的工作点，不能替换当前 [10M 开放负载设置表](/root/chukexin/CXL-ANNS-KX/paper/sections/eval.tex:210) 中的参数。

当前不把该图塞入 §6.2 的端到端前沿。只有完成独立 10K 测试质量和共同服务资源的验收后，才可把新 1M 结果作为一个单独的端到端研究。到那时，§6.1 用一张简表列参数、校准 recall、测试 recall 和对应协议，完整校准曲线保留在补充材料；不要把参数越小写成系统越快。

原生 Vamana 的 3 个入口不可达节点需要在索引设置中披露。原独立数值检查超时与后续仅验证的成功记录保留在实验材料，不必将恢复过程写成正文实验贡献。PipeANN 使用真实原生查询路径，其校准质量通过不代表已获得同资源的服务吞吐。

## 3. HNSW-PQ：目前是可行性准备

文件：[hnswpq-calibration.pdf](figures/hnswpq-calibration.pdf)。建议 label：`fig:hnswpq-quality-calibration`。

横轴为 efSearch，纵轴为精确重排的候选预算 r。图保留 11 个实测单元，包括五个未过门槛的点；`--` 表示未测试。绿色表示 Recall@10≥0.92，不表示对应服务配置已经选定或通过性能验收。

可写出的观察是：候选预算至少为 400 的已测试配置中出现质量可行点；例如 (r=400, efSearch=512) 达到 0.94295。不能把这个例子称为最佳配置，因为没有服务性能选择；也不抹平 efSearch 增大后微小的召回率下降。11 点均保留原始测量值。

正文的可迁移性小节需要回答的是：在第二个搜索内核中，把确定候选集后的页面获取、合并及调度机制接入后，是否仍有相应性能与开销变化？当前校准没有比较这些执行模式。因此先保存质量图，等待共同运行时下的机制对照和独立最终测试。仅增加一张 HNSW 质量图，会使正文多出一个尚未回答的研究问题。

后续使用时还需保留资源核算限制：原数值结果通过，但四个运行时依赖文件未进入原台账。追记后的预算估计低于限额，并不构成完整的原始准入证明。该图只展示质量，不能拿其准备阶段内存或 cgroup 限额证明主机 DRAM 节省。

## 必须同步修改的设置与边界

| 当前位置 | 建议调整 | 原因 |
| --- | --- | --- |
| [eval.tex:7](/root/chukexin/CXL-ANNS-KX/paper/sections/eval.tex:7) 的四个问题 | 若新增 §6.6，增加一个限定为软件机制的 CXL 研究问题，并同步问题数量 | 开头的问题清单要与实验实际回答的内容一致 |
| [eval.tex:19](/root/chukexin/CXL-ANNS-KX/paper/sections/eval.tex:19) 及平台表 | 将单平台描述限定为 primary experiments；另列 giga CPU、单线程、node0/node1 放置 | 不能让新 1M/CXL 结果继承 Xeon、八线程、软件后端等默认条件 |
| [eval.tex:40](/root/chukexin/CXL-ANNS-KX/paper/sections/eval.tex:40) 的数据说明 | 保留三个 10M 数据集，另列来自 T2I-10M 前 1M 的补充数据及独立真值、查询划分 | 新图不是第四个 10M 数据集，也不能证明超过内存规模的效果 |
| [eval.tex:59](/root/chukexin/CXL-ANNS-KX/paper/sections/eval.tex:59) 的 CXL-ANNS 说明 | 保留“未复现完整系统”，新增独立软件机制研究指向；内部材料名 `CXL-ANNS-IND-SW` 在图注或方法中定义一次 | “未复现完整系统”与“测量独立软件机制”可以同时成立，不能静默换成完整基线 |
| [eval.tex:62](/root/chukexin/CXL-ANNS-KX/paper/sections/eval.tex:62) 的资源默认值 | 限定适用的主实验；补充实验明确一个活动查询和软件缓存大小 | 相同线程数并不自动等于共同内存、并发或复制资源 |
| [eval.tex:65](/root/chukexin/CXL-ANNS-KX/paper/sections/eval.tex:65) 的五次与 CI | 区分主图的原协议、新 CXL 图的五个配对点及中位数、离线质量图的单次 2K 校准 | 避免给新图虚构五次校准或置信区间 |
| [impl.tex:8](/root/chukexin/CXL-ANNS-KX/paper/sections/impl.tex:8) 的所有实验使用软件后端 | 改成主原型及其评估使用该后端，补充基线的软件机制运行在真实 CXL System RAM | 新证据不代表 CommitANN 已在实体 CXL SSD 上运行 |
| [related.tex:9](/root/chukexin/CXL-ANNS-KX/paper/sections/related.tex:9) 的 CXL-ANNS | 保留机制分类，只用一句引用新增研究；不在 Related Work 堆性能数字 | 文献差异和性能证据各有归属 |
| [discussion.tex:5](/root/chukexin/CXL-ANNS-KX/paper/sections/discussion.tex:5) 的平台范围 | 区分三组 10M 主原型与额外 1M CPU+CXL 研究；保留实体 CXL SSD、端点加速器及多主机未测边界 | 局部真实 CXL 证据不能扩大成完整硬件系统证据 |

摘要、引言的贡献列表和结论目前不加入新百分比。CXL 软件机制的 3.8% 不是 CommitANN 的加速比；HNSW-PQ 有质量可行点也不是机制可迁移的结果。当前 [Host state](/root/chukexin/CXL-ANNS-KX/paper/sections/eval.tex:117) 的数组计数和软件 RAM 容量也不能用离线校准的内存上限替换成服务内存节省。

## 尚缺实验对应的正文位置与作用

| 尚缺实验 | 未来插入位置 | 要排除的解释或要补上的主张 |
| --- | --- | --- |
| F1：固定资源的强异步对照 | §6.3 Fetching Policies，紧接当前 [Batch fetching](/root/chukexin/CXL-ANNS-KX/paper/sections/eval.tex:140) | 当前 Serialized 为一个 copy worker，batched 为 16 个；需要在相同复制资源下分离已知候选批量获取与普通异步并发的收益 |
| F5：第二内核机制对照 | 独立可迁移性小节，设置引用 HNSW-PQ 质量表 | 质量达标后，还需验证相同机制是否跨搜索内核保留收益及其代价 |
| F2/F3b：共同预算和完整服务 | §6.2 之后增加资源预算研究；完整基线结果按独立数据规模组织 | 回应核心目标“把容量放到设备侧、减少主机 DRAM”，并建立有共同条件的性能比较；1M 验证后仍需规模证据 |
| F4：阶段、调度与负载 | §6.4 Query Scheduling 和 §6.5 Load and Cache Sensitivity | 解释吞吐收益来自什么、什么阶段在等待、过载与极端长尾的来源；新 CXL K1 的 P99 不能解释旧主实验的秒级尾部 |

后续执行顺序沿用已确认的顺序：资源/放置资格解决后，F1 → F5 → F2/F3b → F4。本文档只标记依赖和写作位置，不授权调整已冻结资源规则或启动这些未运行项。

## 接入正文时的修改顺序

1. 先更新 §6.1 的实验范围及协议，再接入新 CXL 软件机制小节与一张图。
2. 同步 Implementation、Related Work、Limitations 中的适用范围；保留主实验的结论边界和原数据。
3. 三组质量校准暂留本目录；未来服务结果完成后，把必要工作点压缩为设置表，再决定哪些曲线需要进正文。
4. 编译当前 `main.tex`，检查新图字号、交叉引用和分页，按正常模板衡量篇幅；核对图上每个数值能追溯到 CSV。届时再检查 diff。本轮只完成资料整理及位置分析，未进行这些正文修改。
