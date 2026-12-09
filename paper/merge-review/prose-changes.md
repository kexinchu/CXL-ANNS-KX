# 正文逐项修改对照

以下对照以 OSDI 底稿为准。仅列出本轮新增编辑；从旧 paper 迁移到 OSDI 的完整文本变化见 `vs-paper.patch`。所有摘录均由实际文件 diff 生成。

## main.tex

压缩摘要的重复流程，定义缩写，明确软件后端、资源条件与工作负载边界。

### 片段 1

原文，行 21–25：

```latex
\begin{abstract}
We study graph ANNS with PQ-guided traversal and full-precision reranking. A compact index selects candidates before the runtime fetches their vectors. Large vector corpora need Flash capacity, but storage latency must stay off the reranking critical path. Existing systems either expose Flash as block I/O or keep the vector corpus in DRAM-class CXL memory. Flash-backed CXL memory fits neither model cleanly: it provides memory-semantic access to a bounded memory tier backed by Flash, so a page-cache miss requires an SSD read. Graph traversal identifies the final candidates only late: a demand fetch delays reranking, early prefetching is speculative, and one query exposes limited I/O after its candidates settle.

We present \sys{}, a graph-ANNS runtime with an explicit candidate commitment boundary between graph traversal and candidate-vector fetching. Host-side PQ-guided graph traversal freezes a bounded candidate set and maps it to required pages. A cached page is copied to a Host DRAM reranking buffer; a missing page is first fetched from Flash. The runtime fetches every required vector page into Host DRAM before reranking, which then reads exclusively from the reranking buffer. To retain I/O parallelism, \sys{} schedules committed fetch batches across independent queries. Page deduplication removes redundant work; co-use-aware placement and I/O coalescing shape dense requests. We evaluate \sys{} using a software memory-semantic backend over physical NVMe SSDs and a 4\,GiB host-memory page cache on three 10M-vector corpora. At matched recall, it delivers $1.83$--$2.45\times$ the throughput of Optimized Demand over this hierarchy. Against a same-machine PipeANN block-I/O path, the relative performance depends on workload and recall: \sys{} is faster on T2I and at the high-recall end of YFCC, while PipeANN is faster on LAION and at lower YFCC recall. These measurements do not establish the performance of a physical CXL.mem SSD.
\end{abstract}
```

新文，行 21–25：

```latex
\begin{abstract}
Graph-based approximate nearest neighbor search (ANNS) can use compact product-quantization (PQ) codes to select candidates before full-precision reranking. Existing systems schedule explicit block reads or rely on a DRAM-resident Compute Express Link (CXL) tier. Flash-backed CXL memory offers capacity through a memory-semantic address space, but a miss in its bounded DRAM cache still requires a storage read. Fetching vectors on demand delays reranking; fetching them before the candidate set is fixed may transfer unused data. Waiting for the final candidates identifies the required pages, but leaves one query with a finite batch of reads to overlap.

We present \sys{}, a graph-ANNS runtime that uses the fixed candidate set to coordinate page fetching and query execution. It deduplicates the required pages, reuses resident or in-flight data, and admits reranking only when every required page is present in a Host DRAM buffer. Independent queries supply work while a committed query waits; co-use-aware placement and dense request coalescing shape the remaining page requests. We evaluate \sys{} on three 10M-vector corpora using a software memory-semantic backend over physical NVMe SSDs. At matched recall and equal search-thread count, it delivers $1.83$--$2.45\times$ the throughput of Optimized Demand, using more active-query slots and copy workers. Against the block-I/O system PipeANN on the same host with separate storage, performance depends on workload and recall: \sys{} leads on T2I and high-recall YFCC, while PipeANN leads on LAION and lower-recall YFCC.
\end{abstract}
```

## sections/intro.tex

按场景、已有方法、取数时机、运行时衔接、证据组织前两页；贡献收敛为两项。

### 片段 1

原文，行 6–105：

```latex

We study graph-based approximate nearest neighbor search (ANNS) with
PQ-guided traversal and full-precision reranking. Traversal selects a bounded candidate set. Full-precision
reranking then reads each candidate vector, computes its exact inner product or
L2 distance, and returns the nearest results. Established systems expose these vectors according
to their cost. DiskANN and its descendants use explicit asynchronous block I/O
for SSD-resident vectors \cite{pq,diskann,freshdiskann,pipeann,spann}. CXL-ANNS
and Cosmos instead keep the corpus in CXL DRAM, where ordinary
\texttt{load}/\texttt{store} accesses have memory-class latency
\cite{cxlanns,cosmos,cxl31}. These systems expose storage reads explicitly or rely on a resident
DRAM-class tier; their miss paths differ.

CXL-ANNS already combines host caching, speculative graph prefetching, and
device-side distance computation; Cosmos and Clone further exploit computation
inside CXL memory devices~\cite{cxlanns,cosmos,clone}.
Our contribution is the scheduling boundary for Flash-backed vector reads:
after PQ traversal fixes the candidates, before exact reranking consumes them.

Flash-backed CXL memory breaks this correspondence. In the target hierarchy, the full
vector corpus resides on CXL SSD behind a bounded CXL-DRAM page cache; the graph,
PQ codes, query state, and reranking buffers remain in Host DRAM. A
CXL-DRAM page-cache miss triggers a CXL-SSD read that fills the cache with the
nonresident vector page. A vector
\texttt{load} is therefore no longer a reliable indication of its cost: the
same instruction may hit in CXL DRAM or require a CXL-SSD read
\cite{cxlssd,skybyte,fromblocktobyte,cmmh}.
\input{figs/fig_intro_position}

For a query $q$, PQ-guided graph traversal in \sys{} reads the graph and PQ codes
from Host DRAM and freezes the top-$L$ identifiers as the committed candidate
set $C_q$. The runtime maps $C_q$ to the required vector pages $P_q$. A page
already in CXL DRAM is copied into a Host DRAM reranking buffer; a missing page
is first fetched from CXL SSD and then copied into that buffer. This
post-commit candidate-vector fetching includes the cache lookup and copy into
the reranking buffer. Reranking starts only after all pages in $P_q$ reach that
buffer. Thus, CXL SSD provides corpus capacity, CXL DRAM captures page reuse,
and the Host DRAM reranking buffer provides a predictable input path.

This path creates a timing problem. Demand fetching is precise but late:
in our software backend a backing read takes about $81$--$83\,\mu$s,
versus $4$--$7\,\mu$s for a resident software-cache access. Fetching extra
graph neighborhoods can waste bandwidth before the final candidates are
known. A controlled LAION-10M page replay illustrates this cost: fetching
containing 16\,KiB regions instead of required 4\,KiB pages increases
backing-NVMe traffic by $4.36\times$ (Section~\ref{sec:mot-page}).
Post-commit fetching names the exact useful pages, but leaves one query
with only a finite fetch batch. Independent queries provide the overlap.

\sys{} treats the end of graph traversal as the \emph{candidate commitment
boundary}, separating
graph traversal, candidate commitment, candidate-vector fetching, and
reranking. The Wise Prefetcher deduplicates the required pages and coalesces
dense adjacent requests; an offline co-use layout improves their useful occupancy.
Continuous Batching recovers concurrency across independent queries, allowing
one query to traverse or rerank while another waits for its pages. Together,
these mechanisms complete CXL-SSD reads during candidate-vector fetching and let
reranking execute entirely from Host DRAM.

The three serving models place the scheduling boundary at different layers.
Block-SSD systems expose asynchronous reads directly. Full-corpus CXL-DRAM
systems serve ordinary loads from DRAM-class media. \sys{} passes $C_q$ from
the graph runtime to the residency and issue layers, which deduplicate and
coalesce physical requests and schedule independent queries. Its central
contribution is the contract joining application-level commitment, CXL-side
page fetching, and Host DRAM reranking (Figure~\ref{fig:intro-position}).
Graph traversal supplies $C_q$; candidate-vector fetching resolves $P_q$;
the scheduler admits reranking when the host buffer is ready.

We evaluate \sys{} using a software memory-semantic backend over 3.84\,TB
of physical NVMe storage, with a 4\,GiB host-memory page cache, on the T2I,
YFCC, and LAION 10M-vector corpora. This setup exercises the proposed
hierarchy's scheduling semantics; physical CXL.mem SSD performance remains
to be qualified. At matched recall and equal search-thread count,
throughput improves by $1.83$--$2.45\times$ over Optimized Demand on the same
hierarchy. On T2I, \sys{} provides $2.0\times$ the throughput of a
same-machine PipeANN path at comparable mean latency; the relative result is
workload-dependent across the three corpora. Separate ablations examine commitment, I/O coalescing, and cross-query
scheduling. We report software-cache sensitivity and backing-NVMe read
counters, and distinguish the readiness invariant from unmeasured total
host stalls.

This paper makes three contributions:
\begin{enumerate}
  \item \textbf{Identifying an ANNS fetch-scheduling problem.}
  Given the known storage-scale cost of a Flash miss, we show how late candidate
  discovery and finite per-query work constrain precision, timeliness, and
  concurrency. Demand access, traversal-time speculation, and a single
  committed query expose different parts of this tradeoff.

  \item \textbf{Candidate commitment.}
  \sys{} freezes $C_q$. It fetches the required pages into Host DRAM and
  schedules committed work across independent queries. This makes CXL-SSD
  reads an explicit stage between graph traversal and reranking.

  \item \textbf{A software implementation over physical Flash storage.}
  On three 10M-vector corpora, \sys{} improves matched-recall throughput over
  Optimized Demand by $1.83$--$2.45\times$ at equal search-thread count. We report
  cache sensitivity and backing-NVMe reads, along with a same-host,
  separate-storage comparison against PipeANN's explicit block-I/O path.
\end{enumerate}
```

新文，行 6–85：

```latex

Graph-based approximate nearest neighbor search (ANNS) can use compact
product-quantization (PQ) codes to select candidates before reranking them
with full-precision vectors~\cite{pq,diskann}. The graph and PQ metadata can
fit in Host DRAM even when the larger vector corpus requires another tier.
Our goal is to improve serving throughput at a given recall when those
vectors reside on Flash.

Existing systems organize this work around their storage interface.
SSD-resident ANNS uses asynchronous block reads, caching, and pipelining to
overlap search with I/O~\cite{diskann,freshdiskann,pipeann,spann}.
Compute Express Link (CXL) systems instead exploit a DRAM-class tier:
CXL-ANNS combines host caching, speculative graph prefetching, and
endpoint distance computation; Cosmos and Clone further exploit computation
inside CXL memory devices~\cite{cxlanns,cosmos,clone}.
These systems establish prefetching, data placement, and query concurrency
as useful techniques. The question here is how to coordinate them when
memory-semantic vector access can require a Flash read.

In the target Flash-backed CXL hierarchy, the full-precision corpus resides
behind a bounded CXL-DRAM page cache, while graph metadata, PQ codes, query
state, and reranking buffers remain in Host DRAM
\cite{cxlssd,skybyte,fromblocktobyte,cmmh}.
A cache hit supplies a vector page from DRAM; a miss first fetches it from
Flash. The address-space abstraction therefore leaves the runtime with a
data-readiness problem: when should it request vector pages, and when can
the computation consuming them run?
\input{figs/fig_intro_position}

The timing of these requests creates a tradeoff. Demand fetching knows which
page is needed, but a miss delays its consumer. Fetching before traversal
finishes provides lead time, but the final candidates are still unknown.
Extra coverage can consume substantial bandwidth: in a controlled LAION-10M
page replay, fetching containing 16\,KiB regions instead of required 4\,KiB
pages increases backing-NVMe traffic by $4.36\times$
(Section~\ref{sec:mot-page}). This replay measures the cost of additional
coverage at fixed useful work. Waiting for final candidates avoids guessing
that useful work, but leaves one query with only a finite fetch batch.

\sys{} uses the end of PQ-guided traversal as a \emph{candidate commitment
boundary}. At this point, the fixed candidates identify every vector page
that reranking will consume. The runtime passes this complete dependency
to the fetch and scheduling layers. Reranking becomes eligible only after
all required pages are present in its Host DRAM buffer, including pages
copied from the lower-tier cache. This contract connects the search
decision to request formation and execution readiness; the search algorithm
and its candidate set remain unchanged.

Two mechanisms implement this contract. The \emph{Wise Prefetcher}
deduplicates pages, reuses resident data and worker-local in-flight reads,
and coalesces dense adjacent requests. An offline co-use layout places
vectors consumed together on the same or nearby pages. \emph{Continuous
Batching} schedules committed fetch batches across independent queries,
so one query can navigate or rerank while another waits for its pages.
Unlike traversal-time speculative prefetching, request planning uses the
complete reranking dependency.

We evaluate \sys{} using a software memory-semantic backend over physical
NVMe SSDs and a 4\,GiB host-memory page cache on three 10M-vector corpora:
T2I, YFCC, and LAION. At matched recall and equal search-thread count,
\sys{} delivers $1.83$--$2.45\times$ the throughput of Optimized Demand on
the same hierarchy, using additional active-query slots and copy workers.
A same-host comparison with PipeANN on separate storage shows a
workload-dependent outcome: \sys{} leads on T2I and high-recall YFCC, while
PipeANN leads on LAION and lower-recall YFCC. Mechanism experiments,
backing-NVMe counters, and a separate open-loop load sweep characterize
the sources and limits of these gains.

This paper makes two contributions:
\begin{enumerate}
  \item \textbf{A runtime organized around committed vector dependencies.}
  \sys{} joins candidate selection, page-fetch planning, and host-buffer
  readiness, with the Wise Prefetcher and Continuous Batching providing
  request efficiency and concurrency across queries.

  \item \textbf{A software implementation and evaluation.}
  We measure end-to-end and mechanism performance, data movement,
  cache sensitivity, and service
  behavior under load, with explicit search-quality and resource conditions.
\end{enumerate}
```

## sections/background.tex

沿用引言已经定义的 PQ 缩写。

### 片段 1

原文，行 13–15：

```latex
the closest unread vertex, reads its neighbor list, estimates distances
with product-quantization (PQ) codes~\cite{pq}, and inserts promising
neighbors into the beam. Each expansion determines which vertices can be
```

新文，行 13–15：

```latex
the closest unread vertex, reads its neighbor list, estimates distances
with PQ codes~\cite{pq}, and inserts promising
neighbors into the beam. Each expansion determines which vertices can be
```

## sections/design.tex

在第一次使用前解释 H_q，并缩短机制标题；算法、公式和参数保持原义。

### 片段 1

原文，行 38–40：

```latex
query's worker, and
$\mathcal{R}_H$ those present in the Host DRAM reranking buffer. The prefetcher
forms $X_q$ from missing host pages not already covered by the worker's
```

新文，行 38–41：

```latex
query's worker, and
$\mathcal{R}_H$ those present in the Host DRAM reranking buffer. Let $H_q$
denote the required pages absent from that buffer. The prefetcher
forms $X_q$ from missing host pages not already covered by the worker's
```

### 片段 2

原文，行 72–74：

```latex

\subsection{Wise Prefetcher: From Committed Vectors to Flash Requests}
\label{sec:design-materialize}
```

新文，行 73–75：

```latex

\subsection{Wise Prefetcher}
\label{sec:design-materialize}
```

### 片段 3

原文，行 167–169：

```latex

\subsection{Continuous Batching: Recovering Service-Level Concurrency}
\label{sec:design-schedule}
```

新文，行 168–170：

```latex

\subsection{Continuous Batching}
\label{sec:design-schedule}
```

## sections/eval.tex

补入独立负载实验；统一线程和图例术语，避免把配置差异表述为单变量因果。

### 片段 1

原文，行 6–8：

```latex

We evaluate \sys{} by asking four questions:

```

新文，行 6–8：

```latex

We evaluate \sys{} by asking five questions:

```

### 片段 2

原文，行 10–14：

```latex
  \item[\textbf{Q1}] At matched recall, how do its end-to-end throughput and latency compare with Optimized Demand and PipeANN?
  \item[\textbf{Q2}] Which gains come from post-commit candidate-vector fetching and which come from Continuous Batching?
  \item[\textbf{Q3}] How do co-use placement and I/O coalescing alter backing-SSD I/O?
  \item[\textbf{Q4}] How does software page-cache capacity affect throughput and tail latency?
\end{enumerate}
```

新文，行 10–15：

```latex
  \item[\textbf{Q1}] At matched recall, how do its end-to-end throughput and latency compare with Optimized Demand and PipeANN?
  \item[\textbf{Q2}] How do fetching and scheduling policies affect performance under the tested resource configurations?
  \item[\textbf{Q3}] How do co-use placement and I/O coalescing alter backing-SSD I/O?
  \item[\textbf{Q4}] How does software page-cache capacity affect throughput and tail latency?
  \item[\textbf{Q5}] How does offered request load affect achieved throughput and end-to-end P99 latency?
\end{enumerate}
```

### 片段 3

原文，行 16–18：

```latex
We first establish the end-to-end result and isolate its main sources. We then
examine secondary I/O effects and cache-capacity sensitivity.

```

新文，行 17–19：

```latex
We first establish the end-to-end result and isolate its main sources. We then
examine I/O effects, cache-capacity sensitivity, and service behavior under load.

```

### 片段 4

原文，行 42–44：

```latex
    Index & Vamana, $R{=}32$; graph and PQ-64 codes in Host DRAM; full-precision reranking \\
    Protocol & Cold $L$ sweep; five runs per point; median with 95\% confidence interval \\
    Primary settings & Recall@10 $\geq 0.92$ for T2I; Recall@10 $\geq 0.90$ otherwise; $T{=}8$ unless noted \\
```

新文，行 43–45：

```latex
    Index & Vamana, $R{=}32$; graph and PQ-64 codes in Host DRAM; full-precision reranking \\
    Primary protocol & Cold $L$ sweep; five runs per point; median with 95\% confidence interval \\
    Primary settings & Recall@10 $\geq 0.92$ for T2I; Recall@10 $\geq 0.90$ otherwise; $T{=}8$ unless noted \\
```

### 片段 5

原文，行 123–125：

```latex
Their vertical separation compares runtime policies at fixed search quality
and worker count, including the extra query slots in \sys{}.
At the primary recall targets, \sys{} provides $1.83$--$2.45\times$ the throughput of Optimized Demand across the three datasets.
```

新文，行 124–126：

```latex
Their vertical separation compares runtime policies at fixed search quality
and search-thread count, including the extra query slots in \sys{}.
At the primary recall targets, \sys{} provides $1.83$--$2.45\times$ the throughput of Optimized Demand across the three datasets.
```

### 片段 6

原文，行 166–168：

```latex
    Serialized fetches missing pages individually; Post-commit batch submits
    the committed page set together; All three use the co-use layout; Wise Prefetcher enables coalescing.
    Serialized allocates one copy worker; the batched variants allocate 16.}
```

新文，行 167–170：

```latex
    Serialized fetches missing pages individually; Post-commit batch submits
    the committed page set together; Wise Prefetcher enables coalescing.
    All three use the co-use layout.
    Serialized allocates one copy worker; the batched variants allocate 16.}
```

### 片段 7

原文，行 209–211：

```latex
  \caption{Continuous Batching ablation over $T{=}1$--16 worker threads.
    Prefetcher Only has two query slots per search worker and partitions
    its copy workers among per-thread pipelines; \sys{} shares the copy
```

新文，行 211–213：

```latex
  \caption{Continuous Batching ablation over $T{=}1$--16 worker threads.
    Per-thread pipelines use two query slots per search worker and partition
    its copy workers among per-thread pipelines; \sys{} shares the copy
```

### 片段 8

原文，行 213–215：

```latex
    Both configurations use the same number of copy workers.}
  \Description{Throughput versus worker threads for Prefetcher Only and CommitANN on T2I, YFCC, and LAION.}
  \label{fig:eval-batching}
```

新文，行 215–217：

```latex
    Both configurations use the same number of copy workers.}
  \Description{Throughput versus worker threads for Per-thread pipelines and CommitANN on T2I, YFCC, and LAION.}
  \label{fig:eval-batching}
```

### 片段 9

原文，行 274–276：

```latex

\subsection{Cache Sensitivity and Instrumentation Scope}
\label{sec:eval-robustness}
```

新文，行 276–278：

```latex

\subsection{Software Cache Sensitivity}
\label{sec:eval-robustness}
```

### 片段 10

原文，行 294–294：

```latex
this experiment measures throughput and latency under changing cache capacity.
```

新文，行 296–339：

```latex
this experiment measures throughput and latency under changing cache capacity.

\subsection{Service Behavior under Offered Load}
\label{sec:eval-load}

We use a separate open-loop campaign to measure queueing under increasing
offered load. Each point uses eight search threads and five runs of 10,000
queries. The five offered rates are 0.25, 0.50, 0.75, 1.00, and 1.25 times
a fixed reference rate for each dataset: 295.34~QPS for T2I,
2933.21~QPS for YFCC, and 406.01~QPS for LAION. Each system receives the
same rates and query order within a dataset. T2I uses $L{=}400$ for the
internal systems and $L{=}2400$ for PipeANN; YFCC uses $L{=}50$ and LAION
uses $L{=}400$ for all systems. Their Recall@10 ranges are
0.9201--0.9293, 0.9066--0.9119, and 0.9131--0.9204, respectively.
The T2I internal executable differs from that in the primary sweep;
the campaigns are reported separately. Figure~\ref{fig:eval-load}
plots achieved throughput against P99 latency, including queueing, for
Per-thread pipelines, \sys{}, and PipeANN.

\begin{figure*}[t]
  \centering
  \includegraphics[width=\textwidth]{figs/load-tail-latency.pdf}
  \caption{Open-loop service curves at eight search threads. Markers follow
    increasing offered rates from 0.25 to 1.25 times each dataset's fixed
    reference rate. Every curve retains all five rates, including overload;
    points are five-run medians and error bars are 95\% confidence intervals.
    P99 includes queueing. This campaign is separate from the primary
    recall sweep in Figure~\ref{fig:eval-main}.}
  \Description{Achieved throughput and end-to-end P99 latency for
    Per-thread pipelines, PipeANN, and CommitANN on T2I, YFCC, and LAION.}
  \label{fig:eval-load}
\end{figure*}

On T2I, \sys{} sustains 368.9 of 369.2 offered QPS at the highest rate
with 77.7\,ms P99. PipeANN achieves 295.0~QPS with 6.75\,s P99 at that
rate. On YFCC and LAION, \sys{} achieves 2930.5 of 2933.2 and 395.5 of
406.0 offered QPS at the reference rates. At the highest rates, its
throughput reaches 3008.0 and 424.3~QPS while P99 rises to 593.2\,ms and
3.79\,s; PipeANN tracks the offered rates with 5.63 and 6.05\,ms P99.
At the reference rate, shared scheduling reduces P99 relative to
Per-thread pipelines on T2I and YFCC, but increases it on LAION.
These curves identify a workload-dependent throughput--latency tradeoff:
the readiness gate controls when reranking executes, while offered load
and available service capacity determine queueing.
```

## sections/discussion.tex

将已有负载边界与新增负载曲线关联。

### 片段 1

原文，行 20–21：

```latex
arbitrary arrival rates. The evaluated configuration uses $Q_{\max}=T$.

```

新文，行 20–23：

```latex
arbitrary arrival rates. The evaluated configuration uses $Q_{\max}=T$.
The open-loop curves in Section~\ref{sec:eval-load} show how throughput
saturates and queueing grows as offered load exceeds service capacity.

```

## sections/conclusion.tex

同步摘要中的资源条件，并涵盖负载实验。

### 片段 1

原文，行 6–14：

```latex
them into Host DRAM before reranking, and overlaps fetch batches across
independent queries. Placement and coalescing reduce physical I/O without
changing the search. In the software backend over physical NVMe SSDs,
across three 10M-vector corpora, matched-recall throughput
improves by $1.83$--$2.45\times$ over Optimized Demand. PipeANN remains faster
on parts of the YFCC and LAION frontiers. The contribution is the runtime
contract joining known vector-page dependencies, explicit Flash issue, and
reranking readiness; generic prefetching and query concurrency are established
techniques.
```

新文，行 6–15：

```latex
them into Host DRAM before reranking, and overlaps fetch batches across
independent queries. Placement and coalescing shape page requests without
changing the search. In the software backend over physical NVMe SSDs,
across three 10M-vector corpora, \sys{} delivers $1.83$--$2.45\times$ the
throughput of Optimized Demand at matched recall and equal search-thread
count, using more active-query slots and copy workers. PipeANN remains faster
on parts of the YFCC and LAION frontiers. The contribution is the runtime
contract joining known vector-page dependencies, explicit Flash issue, and
reranking readiness. Separate open-loop measurements characterize how the
throughput and tail-latency tradeoff changes with offered load.
```

## figs/fig_intro_position.tex

定义图中 D，增大辅助文字并缩短子图标题；保留 TikZ。

### 片段 1

原文，行 38–40：

```latex
      {\textbf{DiskANN}\\[-0.5pt]
       {\tiny Flash + block I/O}};

```

新文，行 38–40：

```latex
      {\textbf{DiskANN}\\[-0.5pt]
       {\scriptsize Flash + block I/O}};

```

### 片段 2

原文，行 42–47：

```latex
      {\textbf{\sys{}}\\[-0.5pt]
       {\tiny Flash + memory}};

    \node[idle] at (1.18,0.18)
      {\tiny unused};

```

新文，行 42–47：

```latex
      {\textbf{\sys{}}\\[-0.5pt]
       {\scriptsize Flash + memory}};

    \node[idle] at (1.18,0.18)
      {\scriptsize unused};

```

### 片段 3

原文，行 49–51：

```latex
      {\textbf{CXL-ANNS}\\[-0.5pt]
       {\tiny DRAM + memory}};

```

新文，行 49–51：

```latex
      {\textbf{CXL-ANNS}\\[-0.5pt]
       {\scriptsize DRAM + memory}};

```

### 片段 4

原文，行 83–85：

```latex
    \draw[<->, thick] (h) -- (w)
      node[midway, fill=white, inner sep=0.5pt, font=\tiny]
      {copy to host};
```

新文，行 83–85：

```latex
    \draw[<->, thick] (h) -- (w)
      node[midway, fill=white, inner sep=0.5pt, font=\scriptsize]
      {copy to host};
```

### 片段 5

原文，行 87–89：

```latex
    \draw[<-, thick, densely dashed] (w) -- (f)
      node[midway, fill=white, inner sep=0.5pt, font=\tiny]
      {fill};
```

新文，行 87–89：

```latex
    \draw[<-, thick, densely dashed] (w) -- (f)
      node[midway, fill=white, inner sep=0.5pt, font=\scriptsize]
      {fill};
```

### 片段 6

原文，行 93–95：

```latex
  \vspace{1pt}
  {\scriptsize\textbf{(b) \sys{} storage hierarchy}}
  \end{minipage}
```

新文，行 93–95：

```latex
  \vspace{1pt}
  {\scriptsize\textbf{(b) Target hierarchy}}
  \end{minipage}
```

### 片段 7

原文，行 98–100：

```latex
    \sys{} stores full-precision vectors on Flash and exposes memory-semantic
    access through a bounded CXL-DRAM page cache. Panel (b) shows the target hierarchy; required pages are copied to a Host
    DRAM reranking buffer before
```

新文，行 98–101：

```latex
    \sys{} stores full-precision vectors on Flash and exposes memory-semantic
    access through a bounded CXL-DRAM page cache; $D$ denotes the vector corpus.
    Panel (b) shows the target hierarchy; required pages are copied to a Host
    DRAM reranking buffer before
```

