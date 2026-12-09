# Implementation 修改与核对（2026-12-04）

按用户确认的顺序完成：核准完成语义与指标口径，重写 Implementation，同步 Design、算法 2、图 5 和实验设置，检查跨节术语，编译并查看 PDF。遵循 `personal-paper-writing`：解释工程选择如何兑现设计，使用常见系统术语，保留影响结论的条件。沿用当前稿件名称 CommitANN。

## 本轮交付与差异基准

- 正文：[Implementation](../sections/impl.tex)、[Design](../sections/design.tex)、[图 5 源文件](../sections/fig_design_cont.tex)、[实验设置](../sections/eval.tex)、[Limitations 中的术语同步](../sections/discussion.tex)。
- [编译后的 PDF](../main.pdf)、[本轮正文 diff](implementation-20261204.patch)、[机器可读的核对记录](implementation-20261204-validation.json)。
- diff 基于本轮开始时的工作区，**不是 Git HEAD**。未把此前的摘要、引言、背景、动机或实验结果修改混入本轮差异。
- 修改前源码和 PDF 快照：`/tmp/flashanns-implementation-20261204-3nkf10d4/before`。同目录保存构建日志、页面截图、源码证据及记录核对清单。

## Implementation 的组织

开头先说明 C++17 运行时的职责和软件后端范围，然后按四个读者问题展开：

| 内容 | 读者得到的答案 | 本轮处理 |
|---|---|---|
| Backend and data placement | 图、PQ、映射和全精度向量各在哪里，运行时如何找到向量？ | 交代主机元数据、映射的向量镜像、软件缓存及 NVMe/RAM 后端；硬件型号和容量集中到实验设置 |
| Page fetching | 页面请求如何变成实际读取？ | 区分每批新页面上限、复制任务粒度和合并跨度；补充目标页预触碰、批量读取接口及映射复制回退路径 |
| Worker state and completion | 谁持有状态，怎样知道数据可用，何时回收资源？ | 说明私有工作线程上下文、release/acquire 完成通知、拥有者安装和传输存储回收 |
| Configuration and instrumentation | 哪些行为来自主实验模式，各指标究竟统计什么？ | 指向集中设置，注明直接安装和缓存直接评分关闭，区分逻辑页面请求与块设备读取 |

删除对 PQ 查表、遍历、候选集合形成、合并阈值和调度顺序的重复介绍。相关设计仍保留在 Design；Implementation 增加的是具体执行路径和生命周期细节。TeXcount 从 277 增至 409；未用额外公式或新机制名称扩充贡献。

## 三项实质性校准

1. **提交额度以拥有者观察到复制完成为归还条件。** 上一轮“安装后退休才归还额度”的解释过强，需要更正。源码读取每页完成标志；安装不是归还额度的前置条件，也不是复制线程一完成就立即自行归还。搜索线程先处理安装，再检查额度，两次检查之间仍可能有复制完成。传输存储在页面安装完毕后回收，查询槽位则持续到查询结束。
2. **运行时页面计数不等于 SSD 读取量。** 页面可能来自软件缓存或 RAM 区域。论文使用的 backing-NVMe 读字节和完成读操作来自实验脚本采样的 OS 块设备计数，不是内部 `ssd_misses`，也不是 SSD 内部 NAND 流量或控制器命令统计。
3. **八个工作线程窗口不是全部缓冲区映射。** 表 2 补充初始化时的 128 MiB 缓冲区。保留传输缓冲区一项，并明确这些容量是映射规模，不能直接相加作为已测物理驻留内存或主机 DRAM 节省。

上述第 1 项同时更新 Design 4.4/4.5、算法 2 和图 5。图中 Q1 的复制完成后仍占用额度，是因为拥有者此时正在为 Q0 重排，尚未处理 Q1 的完成；它不是“必须安装才能释放”的例子。图 5 保持示意时间线和原有 TikZ 形式，仅调整标签、图注与标签间距。Limitations 中的 admission bound 同步为 admission budget，避免暗示严格原子上限。

## 证据与核对范围

代表性主实验记录：

`../.worktrees/eval-flashanns-10m/results/eval/flashanns/accepted/t2i10m/4ad7-c3ef/q2/t2i10m-q2-L400-r0-cold-flashanns-4ad7-c3ef/run.json`

该路径以论文目录为起点。记录中的运行时提交为 `e0fc076f7f03e7c1c1dec1bcd0a1332e88ff509e`，二进制 SHA-256 为 `4ad796de9cbdd89f03833c8b655bda9a33c15dcbe228d0dcd9e8ca9910fd221a`。源码按这个提交读取，没有用当前开发分支代替被记录的版本。

| 说明 | 对应证据 |
|---|---|
| 预触碰、32 页复制任务、批量读取与回退、release/acquire | `serving/hide_fill.hpp`、`serving/vmem_prefetch.hpp` |
| 复制完成决定额度，安装决定传输存储回收 | `hide_fill.hpp::token_pending/pump`、`cont_batch.hpp::should_release_qd`、`search_beam.cpp` 的 `steal_sched` 路径 |
| 主模式及初始窗口和工作线程窗口 | 运行参数、原始 stdout、`search_beam.cpp` 的初始化与 per-thread window 分支 |
| 逻辑计数与实际块设备统计分离 | `metrics.hpp`、`dram_window.hpp`、实验驱动 `run_one.py`、运行记录的 `device_before/device_after` |

只读复核该批次的 180 份 accepted 内部记录：三个数据集、六个 L、两个内部系统、五次重复。每份日志均有九次 128 MiB HOST DRAM 映射，运行时字段均为 `windows=8`；四项块设备指标均与记录中设备计数的前后差值一致。这是核对既有记录，没有重跑性能实验。

这些记录中有两个 Git 提交：120 份为 `e0fc076f`，60 份为 `be7524c2`；二进制哈希相同。核对所用七个运行时源码文件在两个提交间没有差异。本轮没有重新构建历史二进制，因此不声称完成了源码到二进制的可复现构建证明。

## 编译、版面和改动范围

- 使用现有 `make` / `latexmk` 构建，退出码 0。无 overfull box、未定义引用或重复标签；underfull 提示由 11 条变为 10 条。
- PDF 修改前后均为 **16 页**，Implementation 在第 **8 页**，正文到第 **13 页**，参考文献从第 **13 页**开始。按此前要求暂不压缩篇幅。
- 查看了第 6、7、8、9、12、13 页及图 5 放大图。算法没有越界，表格可读，图中文字与条形计数留有间距。图 5 普通标签最小约 6.69 pt，数学下标约 4.78 pt。
- 前五页逐页渲染与修改前一致。82 个受监控的正文、图源、数据及资产中，仅五个目标源码文件变化，其余 77 个保持原哈希。
- 本轮 patch 已通过反向 `git apply --check`，并检查目标源码的 diff 空白错误。旧 Design 核对说明另加更正提示，历史内容和旧 patch 保留。
- 未改运行时代码、实验数据或性能数值，未执行新实验，未提交或推送。

## 后续待验证项

以下继续作为条件性的证据缺口，不写成已有结果，也不自动启动实验：

- 如果要定量主张减少主机 DRAM，补完整物理内存分账及同质量、同内存预算比较；本轮补齐映射列表不能替代这些测量。
- 如果要把收益进一步归因于批量读取、预触碰或完成处理，需记录实际读取路径、回退频率，以及复制完成、安装、额度归还和精排开始的时间。当前源码支持行为描述，现有结果不单独证明这些工程细节的收益。
- 如果要主张物理 CXL 接口优势、多主机共享或副本节省，仍需对应路径与部署的证据。完整范围见[三个写作边界](writing-boundaries.md)。
