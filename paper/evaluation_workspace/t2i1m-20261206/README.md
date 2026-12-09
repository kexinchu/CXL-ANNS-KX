# T2I-1M 补充实验：数据、图与论文插入建议

整理日期：2026-12-06 UTC。对象是当前 `paper/main.tex` 引入的稿件，系统宏为 CommitANN，早期实验仍沿用 FlashANNS 路径名。本目录只新增整理材料，没有修改稿件正文或启动新实验。

**五组补充实验没有全部完成。** 已完成的是 CXL-ANNS 独立软件路径的 20 次机制计时，以及 Vamana/PQ、HNSW-PQ、原生 PipeANN 的 23 个离线质量校准点。2026-12-06 04:58:30 UTC 的 giga 检查未发现运行中的 `t2i1m-*` 服务；这是本轮补充实验的状态，不表示论文已有的三组 10M 主实验结果失效。

## 完成情况

| 计划项 | 已完成 | 尚缺什么 |
| --- | --- | --- |
| F1：固定资源、强异步对照 | Vamana/PQ 六点质量校准，选择 L=200；服务代码及原 48 项运行计划已准备 | 10K 最终测试质量、固定资源服务对照；48 项服务计划均未启动 |
| F2：主机 DRAM 与容量 | 1M 数据、真值与相关索引准备 | 共同 DRAM 预算下的服务能力和容量比较；1M 本身不能证明大规模优势 |
| F3：CXL-ANNS 与完整基线比较 | F3a 四配置 × 五次，共 20 次 CPU+CXL 软件机制计时；原生 PipeANN 六点校准，选择 L=400 | F3b 与 CommitANN 的完整服务对比；CXL-ANNS 端点加速器未复现 |
| F4：阶段、调度与开放负载 | 既有功能准备保留 | 新 1M 阶段测量、相同并发下的调度对照和开放负载结果 |
| F5：HNSW-PQ 可迁移性 | 十一点校准，六点达到质量门槛 | 正式服务参数选择、10K 最终测试质量及机制性能对照 |

未完成部分除了需要 node0 DRAM 窗口，还需要适配并验收固件管理的 CXL System RAM 拓扑和共享运行时页的放置、计费规则。现有 F1 检查要求 DAX，且会拒绝驻留 node1 的共享运行时文件页；曾在 DRAM 足够时仍被拒绝。不能把这些情况概括为“只差一点内存”。本次没有修改这些规则。

## 已整理的图和表

| 材料 | 文件 | 当前用途 |
| --- | --- | --- |
| CXL 软件机制对照：吞吐和 P99 的配对比值 | [PDF](figures/cxlanns-mechanisms.pdf) · [PNG](figures/cxlanns-mechanisms.png) · [SVG](figures/cxlanns-mechanisms.svg) | 可作为独立机制研究，说明真实 CXL 内存上这两个软件机制的有限收益 |
| Vamana/PQ 与 PipeANN 的召回率校准 | [PDF](figures/vamana-pipeann-calibration.pdf) · [PNG](figures/vamana-pipeann-calibration.png) · [SVG](figures/vamana-pipeann-calibration.svg) | 说明各自工作点的选择，不是系统性能对比 |
| HNSW-PQ 的质量网格 | [PDF](figures/hnswpq-calibration.pdf) · [PNG](figures/hnswpq-calibration.png) · [SVG](figures/hnswpq-calibration.svg) | 说明第二内核有质量可行配置，不是机制迁移结果 |
| CXL 四配置汇总 | [CSV](tables/cxlanns-summary.csv) | 绝对值中位数、配对比值中位数及百分比变化 |
| 质量工作点及证据状态 | [CSV](tables/quality-operating-points.csv) | 明确校准与最终测试的区别；空值表示尚无结果 |

[INSERTION_PLAN.md](INSERTION_PLAN.md) 给出当前论文章节、具体插入位置、论证任务和必须同步限定的描述。[CAPTIONS.md](CAPTIONS.md) 提供三张图的英文图注草案，尚未插入正文。

## 结果要点

| 软件配置 | QPS 中位数 | P99 中位数（ms） | 配对吞吐变化 | 配对 P99 变化 |
| --- | ---: | ---: | ---: | ---: |
| Base | 805.26 | 1.9674 | 基准 | 基准 |
| 8 MiB hop cache | 812.11 | 1.9517 | +0.22% | −1.08% |
| depth-1 adjacency prefetch | 840.75 | 1.9079 | +3.73% | −2.59% |
| 两者结合 | 839.95 | 1.9019 | +3.83% | −2.89% |

每个配置五次，来自同一完整 v2 批次；未混入 v1 的部分运行。比值在相同 seed 内计算，再取五个比值的中位数，不能用表中两组绝对值中位数相除来复算。每次使用相同索引和查询集合，是计时重复，不是五个独立数据集。图展示全部五个配对点与中位数，不添加置信区间。所有配置的测试 Recall@10 都为 0.95032。

这组结果使用 giga 上的真实 CXL System RAM：一条搜索线程、一个活动查询，CPU2，主机数组在 node0，向量及图边在 node1，并验证了对应页面放置。它是独立 CPU 软件实现，未覆盖端点 DSA、完整 CXL-ANNS、实体 CXL SSD 或多主机共享，也没有与 CommitANN 做端到端比较。逻辑访问计数不能改写为实测 CXL 链路流量。

Vamana/PQ 在六个测试 L 中按预定规则选择满足 Recall@10≥0.92 的最小值 L=200，校准召回率 0.95170；PipeANN 选择 L=400，召回率 0.94350。HNSW-PQ 的 11 点中有六点达到门槛，最小可行候选预算 r=400；尚未选择服务配置。三组都只有每配置一次固定 2K 查询校准，不是五次重复计时。校准耗时和准备阶段内存占用不作为性能或主机 DRAM 节省结果。

## 数据集和已知限制

数据是原 T2I-10M 的前 1,000,000 条向量，200 维 FP32、原始内积；未将其认定为另行核验的官方 1M 发布。真值对这个子集以 FP64 穷举重新计算。原始查询区间均为左闭右开：测试 `[0,10000)`、校准 `[10000,12000)`、预热 `[12000,14000)`、布局训练 `[14000,22000)`、布局验证 `[22000,24000)`。为计时生成的 seed 文件重新排列查询，其内部偏移不等于这里的原始查询编号。

原生 Vamana 图有 3/1,000,000 个入口不可达节点，已按用户确认的原则保留并披露，不通过修图改变实验身份。HNSW-PQ 的数值质量验证通过，但事后依赖核算发现四个遗漏文件，共 28,672 页字节；保守追记后仍低于原 2 GiB 限额。这不构成原实验完整、事前的资源准入证明，不能据此声称完成了严格资源预算实验。原始记录及补充限制均保留在 `source-notes/`。

## 来源与重绘

原始实验目录：`/root/chukexin/CXL-ANNS-KX/.worktrees/eval-t2i-20261204/experiments/t2i_1m_campaign`。`data/` 保留逐次计时及全部校准点；`provenance/source-files.json` 记录来源路径、文件大小与 SHA256。完整逐查询输出仍保留在原实验目录，本目录未重复复制全部原始输出。

`source-notes/` 是来源说明的原样快照，其内部相对链接仍按原实验目录解释。最终使用范围以本说明、原始接受记录及后续核算说明共同确定，不能只读取旧的 `accepted` 或 `complete` 字段。

在仓库根目录执行以下命令，只读入已归档的数据并重新生成图表，不连接实验主机、不运行 ANN：

```bash
OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 MKL_NUM_THREADS=1 \
  /usr/bin/python3 paper/evaluation_workspace/t2i1m-20261206/render.py
```

依赖为 Python 3 与 Matplotlib。脚本校验归档输入哈希、20 次计时的配对关系、五次统计和校准点数。生成的文件哈希及统计记录在 `provenance/render.json`。本次整理后的核验记录在 `provenance/verification.json`，包括当前稿件源文件未修改的检查；没有将新图编入 `main.pdf`，因此尚未验证它们在论文中的分页。
