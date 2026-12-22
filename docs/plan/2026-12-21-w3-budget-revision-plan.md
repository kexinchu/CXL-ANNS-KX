# W3 固定资源/budget 修改 plan（v2，基于当前版本；含 CPU 新发现的落位）

日期：2026-12-22（v1：2026-12-21）。输入：GPT 旧 plan（/mnt/data/CommitANN-budget-plan.html）＋ 其复算包（CommitANN-fixed-budget-audit.zip，含 audit.py、五份 CSV、SHA256SUMS）＋ 当前版本（a50d844）。
Owner 指示（2026-12-21/22）：**不做重新测试、不复跑 audit**——数值一律从包内五份 CSV 逐格读取；**Demand 的 copy worker 按 16 表述**。
Standing 约束：只增加有助于审稿人理解的内容；不写防御句；名词一口径。

## 0. 事实底座（已从包内 closed.csv q2 行读出，其余数值落笔前逐格读取）

**新发现（q2 端到端，demand vs CommitANN，每完成查询的进程 CPU，含启动退出全窗口口径）**：

| 数据集 | Demand | CommitANN | 变化 |
|---|---|---|---|
| T2I-10M | 36.714 ms | 28.249 ms | **−22%** |
| YFCC-10M | 7.563 ms | 4.166 ms | **−45%** |
| LAION-10M | 40.094 ms | 40.025 ms | 持平 |

即在并发翻倍、吞吐 $1.83$--$2.45\times$ 的同时，每查询进程 CPU **不升反降/持平**——直接化解"收益来自烧更多 CPU"的质疑。
（对照：GPT 引的 +23.1%/+5.1%/+28.2% 是 **q3_t8 调度对比**（共享 vs 分线程、槽位相同）的数，属于 §6.4 的诚实义务，不是 §6.2 的。）

q2 尾部事实（closed.csv）：中位 P99 三套全降（46.52→35.24 / 10.45→8.35 / 49.27→34.04 ms）；P99.9 中位 T2I/LAION 升（126.89→225.75 / 205.01→272.40 ms）、YFCC 微升（15.60→18.46）；超半窗请求 demand 全为 0，CommitANN 在 T2I/LAION 每次运行恰 8 条（$0.08\%$）、YFCC 为 0。

**Owner 事实记录**：Demand 配置 copy worker = 16（owner 2026-12-21 口头确认；包内 closed.csv 的 `copy_workers_inferred=8` 是 GPT 从 W=1 参数做的推断，被 owner 陈述取代；logged_W=1 为日志参数原值）。因此摘要/引言/结论的让步句 "more active-query slots **and copy workers**" 必须删去 "and copy workers"。

## 1. W3 诉求还原

1. 头条对比不是同预算（槽位翻倍等完整配置差异）；
2. 调度收益小且多因素同改，CPU 代价未报；
3. 极端尾部被吞吐+P99 叙述掩盖；开环 "sustains…without saturating" 强于数据。

## 2. 落位原则：哪个事实住在哪个对比层

| 事实层级 | 事实 | 落位 | 理由 |
|---|---|---|---|
| q2 端到端层 | 配置标注（16 复制线程持平、槽位 8 vs 16、整表等齐 vs 两槽+共享池）；CPU 持平/下降；P99 全降 + P99.9 升 + 8 条长尾（仅两槽配置出现） | **§6.2 Demand 段**（eval.tex:100） | 审稿人在 $1.83$--$2.45\times$ 旁边就要问"代价是什么"；答案必须与声明同段，不应让读者跳节拼图 |
| q3_t8 调度层 | 每查询进程 CPU +23/+5/+28%（T2I/YFCC/LAION）；两调度**都**有恰 8 条长尾（T2I/LAION，20 次运行无一例外）；最慢 8 条占累计响应 44–46% | **§6.4 Shared scheduling 段后新段** | 这些是"共享池 vs 分线程"这一对照的代价与共有形态；放 §6.2 会混淆两个对比，且共有形态恰好说明共享池不是长尾成因 |
| 开环层 | offered 369.2/s → completed 368.9 QPS；P99 77.7 ms 但 P99.9 中位 ~1.24 s、单次最大中位 ~24.9 s；最轻载 P99 反升（~142 ms，排队主导） | **§6.5 Offered load 段首句改写**（eval.tex:223） | "sustains…without saturating" 的主语就是这里；与 caption "including those that overload a system" 对齐 |
| 跨层总结 | 长尾形态跨闭环/开环、跨调度存在；现有日志无槽号/等待原因，根因未定位；admission 上限只约束并发不保证 SLO | **discussion "Load and tail behavior" 段** | 限制段的证据化升级，不重复正文数字，只给范围与未定位声明 |

明确不落位的地方：摘要/引言不加 CPU 或尾部数字（让步句已够，no-foregrounded-weaknesses）；§6.1 setup 不放结果；resident-CXL 段不动。

## 3. 修改项

### W3-0（新）· 让步句连锁修正（3 处）
main.tex:30（摘要）、intro.tex:23（bullet 3）、conclusion.tex:4：`using more active-query slots and copy workers` → `using more active-query slots`（Demand copy worker = 16 持平后原句失真）。

### W3-1 · §6.2 Demand 段重写（eval.tex:100，含 CPU 新发现）
四句结构：
① 配置标注：两套配置复制线程预算相同（16）；Demand 每个搜索线程一个活跃槽、遍历后整表提交、等齐后评分；\sys{} 每线程两槽、共享复制池、一次评分；比值是完整配置之比。
② CPU 公平事实（新发现）：每完成查询的进程 CPU（全命令窗口口径，含启动退出）持平或下降：36.7→28.2 / 7.6→4.2 / 40.1→40.0 ms。
③ 分布诚实：中位 P99 三套全降（46.5→35.2 / 10.5→8.4 / 49.3→34.0 ms），P99.9 在 T2I/LAION 升（126.9→225.8 / 205.0→272.4 ms），两槽配置在 T2I/LAION 每次运行出现恰 8 条超半窗请求（$0.08\%$，P99.9 分辨率之下），YFCC 无此形态。
④ 保留现有 mean-latency 句（tracking the ratio of active queries to throughput）。
半句区分：§6.3 四策略研究的 Demand fetching 是逐候选同步推进（200 dispatch/query），与 10M Demand 非同一实现。

### W3-2 · §6.4 末尾新段（q3_t8 层）
① 每查询进程 CPU：T2I 22.7→28.0、YFCC 4.0→4.2、LAION 31.0→39.7 ms（全进程窗口口径，同 W3-1 口径限定词）；② 两调度每次运行均有恰 8 条超半窗请求（T2I/LAION），最慢 8 条占累计响应时长 44–46%——形态为两臂共有，非共享池引入；③ 点回主线：收益须与该代价一起读，机制层同预算对照见 §6.2 四策略研究。不带根因断言。

### W3-3 · §6.5 首句改写
"sustains the highest tested arrival rate … without saturating" → offered $369.2$/s（$1.25\lambda_0$）下 completed $368.9$\,QPS；中位 P99 77.7 ms 同时报 P99.9 与单次最大（数值落笔前从 open.csv t2i flashanns 行逐格读取）；最轻载 P99 反升（排队主导）。动词改 delivered/completes。保留 PipeANN 295.0 饱和的对比。

### W3-4 · discussion 尾部段证据化
长尾形态跨闭环/开环、两调度共有；现有日志无法定位根因；admission-limit 句保留。只给范围声明，不复述正文数字。

### W3-5（可选）· supplementary
slowest-8 名次表 / figure9-tail 图 + overlap-bounds 下界（共同未完成 ≥59–74% 窗口）；主文不展开。

## 4. 数据纪律（按 owner 指示调整）

- **不复跑 audit.py、不做新测试**。所有引用数值 = 包内五份 CSV（closed / open / open-screen / slowest-eight / overlap-bounds）的逐格读取，迷你批落笔前完成并在草稿中标注行来源；包 SHA256SUMS 随 evidence 归档。
- Owner 事实（Demand=16 copy worker）优先于包内推断列；已在 §0 记录取舍。
- G-C：改后重测页数（现 17 页；W3-0 删词 + W3-1~4 合计约 +14 行）。

## 5. 明确不做 / 门禁外

六组 10M 同预算协议、开环 SLO 前沿、进展检查（E6/E7 rebuttal 候选，论文不承诺）；主文新图表；摘要/引言新数字。

## 6. 自评

- **能化解**：同预算混淆（配置显式标注 + copy 线程持平）；"烧 CPU"（q2 每查询 CPU 持平/下降，且 §6.4 如实报调度层 +23/+5/+28%——同一口径两个方向都报，不对称报告的风险消除）；"sustains" 夸大（事实化 + 完整分布）；长尾"隐瞒"（三层各自报，且 §6.4 证明非共享池引入）。
- **残留**：审稿人仍可要求 10M 六组同预算实验本身——写作不可消除，rebuttal 以 1M 四策略 + 完整配置标注 + resident 参照承接。
- **一致性**：CPU 口径限定词（进程全窗口）在 §6.2 与 §6.4 用同一措辞；与 §6.2 四策略段的 runtime 计时段 scoring CPU（0.297/1.384 ms）明确不同口径，不混用数值。

## 7. 执行顺序

迷你批 1：W3-0 + W3-1 + W3-2 + W3-3 + W3-4 逐段 original/new（落笔前逐格读 CSV 取数）→ 确认 → 应用 + 重编译 + G-C → （可选）W3-5 → 提交两仓库。
