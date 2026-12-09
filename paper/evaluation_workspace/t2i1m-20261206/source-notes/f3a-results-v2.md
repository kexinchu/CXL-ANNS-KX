# T2I-1M CXL-ANNS 软件路径：完整 v2 结果

2026-12-05 UTC。用户批准关闭 CentOS8.3 后，已通过正常客体关机释放 node0 DRAM。VMX 的 cleanShutdown/softPowerOff 均为 TRUE，PID9753 消失，vmrun 列表为空。运行前后 node0 空闲范围约3.01–3.09GiB。

v2 在该环境中独立完成四配置 × 五次重复20/20，全部通过逐查询邻居、距离调用数、跨配置工作量和物理 CXL 页面检查。每次10K测量查询、另外2K预热；所有 Recall@10=0.95032。未重做质量调参，使用已冻结 L200 合同。v1的10次部分结果和资源拒绝单独保留，没有混入v2的五次统计。

| 配置 | QPS中位数 | P99中位数(ms) | 相对base的配对QPS比值中位数 |
| --- | ---: | ---: | ---: |
| base | 805.26 | 1.967387 | 1.000000 |
| cache | 812.11 | 1.951693 | 1.002202 |
| prefetch | 840.75 | 1.907927 | 1.037267 |
| both | 839.95 | 1.901938 | 1.038270 |

比值先在相同seed内计算，再对五个比值取中位数；不是两组QPS中位数直接相除。这五次是同一数据集/索引/查询集的计时重复。缓存单独的配对收益约0.2%，预取约3.7%，结合约3.8%，支持有限的软件机制收益；不支持大幅加速、实体CXLSSD接口优势、端点DSA或多主机共享结论。此组没有与FlashANNS做端到端吞吐比较。

平台为共享主机，CPU2、单线程/K1，主机数组node0，向量/图边node1；node1已与物理CXL设备和地址窗口对应并逐页验证。数据是原T2I-10M前1M原始FP32向量的固定子集，200D原始内积；使用重新穷举生成的1M真值。

证据：`evidence/f3a-post-vm-v2/f3a-aggregate-v2/{runs.csv,summary.json}`，完整逐次输出在同级`f3a-timing-v2/`。另行核对260个复制输出文件的哈希并独立重算统计，见`copy-and-status-audit.json`。虚拟机关机证据在`evidence/vm9753-shutdown-v1/`。

后续顺序：F1 Vamana/PQ强异步对照；F5 HNSW-PQ迁移；F2/F3b固定资源和共享原生服务；F4阶段/调度/开放负载。这些组尚未完成，新1M索引、校准、服务入口及资源预算仍需依次验收。论文正文未改动。

配对结果图：[PDF](analysis/f3a-figure-v2/f3a-paired.pdf)、[PNG](analysis/f3a-figure-v2/f3a-paired.png)。图中展示全部五个配对比值及其中位数。逐点数值见同目录 `paired-points.csv`，来源与哈希见 `provenance.json`。
