# CommitANN × W1 — Final Designer Deliverable (converged; reviewer verdict: W1 withdrawn contingent on execution)

**W1 (being defused):** "CXL 在整个系统中的必要性没有得到证明… What specific property of Flash-backed CXL memory enables CommitANN's design or performance advantage over conventional asynchronous SSD I/O?" — Critical. Attacker's evidence: all main operations run in Host DRAM or over batched reads; §5 fast path is batched ioctl, mmap only a fallback; plain NVMe + async I/O + software cache could do the same.

**Platform ground truth (binding for all wording):** FPGA-emulated Flash-backed CXL device (`/dev/vmem0`, CXL.mem transactions forwarded by the FPGA "mem2nvme" path) over two physical 1.92 TB NVMe SSDs; 4 GiB host-side page cache emulates the device DRAM cache; 28 GiB RAM region interleaved into the same address space (<0.8% of it, so >99% of vector pages are Flash-backed); two access surfaces exist today — batched-ioctl control surface (`VMEM_IOC_READ_BATCH`/`PREFETCH_BATCH` with admission permits, `hit[]` flags, `copy_to_user` into caller transfer buffers) and the memory-semantic surface (mapped region, page-fault-driven, currently the failure fallback). All wording says "FPGA path" / "emulated device" — never "software backend". Terminology: "node", never "vertex"; grayscale figures; lean captions; no fabricated numbers — unmeasured outcomes are marked hypothesis.

**Why W1 lands (compressed evidence audit):** No CommitANN mechanism requires CXL; the design operates on a page-requirement contract (required set $P_q$, bounded batches, readiness condition $P_q \subseteq \mathcal{R}_H$) implementable over block I/O. The measured substrate properties (miss 11.3–20.4× hit latency, $81.2\,\mu$s misses; saturation QD 974 measured by fio on the same drives) are media/FPGA-path properties. The eval's baselines (Demand, PipeANN) vary scheduling or algorithm, never the interface. Existing usable evidence: the variable-cost access property itself (mot-cliff; hit numbers measured through the fault surface), and the Resident CPU+CXL study (same runtime family serving vectors from a CXL-DRAM tier). Missing evidence at W1 time: any measurement where the interface or access surface is the variable.

---

## 1. Final chosen argument line + literal answer to W1

**Chosen line (anchor L3 + core L4 + consequence L5 + scoping L6; L1/L2/L7 disclaimed):**
Flash-backed CXL memory is *variable-cost memory*: on a native device of this class, loads resolve in device-managed cache or in Flash (measured 11.3–20.4× asymmetry) through a single address space with no block I/O interface — so the fetch policy can only be expressed through the access stream, and the runtime's leverage is knowing exactly which pages will be touched (candidate commitment) plus covering the finite wait with independent queries. CommitANN is the runtime organization for that contract. The organization is interface-independent by construction; the paper measures what the interface and each access surface cost, and demonstrates portability across interfaces. **No mechanism requires CXL and none exploits a device-side feature of the class — the paper states this rather than implying otherwise.**

**Literal one-paragraph answer to W1 (rebuttal-grade; N-2 fix applied):**

> **Re W1.** We accept the premise: none of CommitANN's mechanisms require CXL, and none exploits a device-side feature of the class — on our platform the device cache is a host-side page cache, and the runtime neither manages nor directs the interleaved RAM region (pages backed by it are served transparently). The design treats the device as a variable-cost page store, and the revision says so in §2.2 and §4.1 rather than leaving the inference to the reader. The defensible claim is narrower and now measured. (1) *The contribution is a scheduling contract:* candidate commitment fixes the required page set $P_q$ before full-precision scoring; the fetch organizer dedupes, orders, and coalesces it; reranking is admitted only when $P_q$ is resident. This contract is interface-independent — §4.1 states it is equally implementable over a block-I/O backend, and new §6.x substantiates that by measurement: the same runtime, above an unchanged page contract, runs over an io_uring backend (registered buffers, polled queues) on the same two NVMe SSDs with the same 4 GiB cache policy, reporting QPS, P99, CPU per query, and a per-page cost decomposition, with whichever interface wins stated plainly. (2) *All speedups are attributed to fetching and scheduling organization*, never to the interface; a claim-hygiene sweep enforces this in abstract, §1, §4, and §6. (3) *The class sentence is scoped to native devices*: a native Flash-backed CXL device exposes no block I/O interface, so its fetch policy can only be expressed through the access stream; our FPGA-emulated device additionally exposes a batched control surface (batched ioctl with admission permits), which the prototype uses because it makes device parallelism measurable and admission enforceable — and both surfaces are measured (E1: QPS, P99, CPU per query, µs per page, control-path vs fault-driven access over the same address space). (4) *The concurrency argument is scoped to what we measure:* the 0.98-vs-974 contrast in §3.3 is explicitly the demand-fetching policy's number; the committed path's effective queue depth is reported separately (E2, K=1/8/16), and §4.4's cross-query justification rests on the measured 4.1× concurrency gain together with E2's outcome, dropping any starvation framing the committed-path numbers do not support. On the literal question — what Flash-backed CXL buys over conventional async SSD I/O — the measured answer is: nothing in raw per-page access cost that the same media behind io_uring does not also provide, and we report that cost direction; what the device class provides is the substrate context — a memory-semantic capacity tier with device-managed caching, whose access cost depends on residency (11.3–20.4×, §3.1) — around which the runtime problem is organized. Native CXL.mem behavior remains unmeasured; this limit appears identically in §8 and the revision letter.

---

## 2. Claim positions

**We claim:**
- C1. A scheduling contract — commitment → $P_q$ → bounded batches → readiness ($P_q \subseteq \mathcal{R}_H$) → cross-query execution — as the contribution, with all relative speedups (1.83–2.45× Demand; 2.0× PipeANN on T2I) attributed to fetching/scheduling organization.
- C2. The Flash-backed-CXL device class (native form) presents variable-cost load/store access with no per-access control; this shapes the runtime problem (§2.2, §4.1), on the cited device designs (cxlssd, skybyte, fromblocktobyte, cmmh).
- C3. Measured interface/portability facts: E1 (two surfaces of the emulated device), E2 (committed-path device parallelism), E3 (block-I/O backend on identical media), each reported with pre-committed honesty clauses.
- C4. Tier-uniform operation: one address space spanning the RAM region and Flash stripes; the runtime family demonstrably serves vectors from a CXL-DRAM tier (supplementary Resident CPU+CXL study, T2I-1M).

**We explicitly disclaim:**
- D1. That CXL lowers per-page access cost vs async NVMe on this platform (the emulated path adds a copy io_uring can avoid — direction to be measured by E3, then stated plainly).
- D2. That byte-addressability saves fetch bandwidth (the system fetches 4 KiB pages by design; Table 1's argument is policy granularity, interface-independent).
- D3. That device-managed caching is exclusive to the class (our own cache is host RAM; software replicates the function).
- D4. That any mechanism requires CXL or exploits device-side features (device cache, RAM region) for advantage.
- D5. Any native-CXL.latency performance claim (device emulated; §8 + letter carry this identically).

**We measure:** hit/miss asymmetry (exists); per-policy traffic (exists); single-query vs device parallelism under demand fetching (exists, re-attributed); access-surface A/B (E1); committed-path effective QD (E2); interface A/B on identical media (E3).

---

## 3. Full writing plan

| Tag | File / location | Current gist → revised gist (quotable) | Fixes |
|---|---|---|---|
| [must] W-1 | main.tex abstract | "Flash-backed CXL memory instead lets ANNS store full-precision vectors in Flash behind a memory interface…" → append scoped class sentence: "On a native Flash-backed CXL device, which exposes no block I/O interface, the fetch policy can only be expressed through the access pattern itself; our FPGA-emulated device additionally exposes a batched control surface, and both surfaces are evaluated." All speedups attributed to fetching/scheduling organization. Insert R-a/R-a′/R-b per outcome (W-14). | W1 core; Obj 1/3/6; N-1 |
| [must] W-2 | intro.tex ¶2 (existing systems) | Two-class list → add third axis: "Block systems program queue depth explicitly; CXL-DRAM systems assume uniform-cost memory; Flash-backed CXL memory is variable-cost memory with neither knob." Negative claim substantiated: "To our knowledge, no prior graph-ANNS runtime organizes fetching around a committed candidate set under variable-cost load/store access: address-stream prefetchers such as Leap and fault-driven far-memory runtimes infer or discover accesses under substrates that retain per-access control, whereas this contract fixes the access set from search state before any access occurs." | W1 framing; Obj 5 |
| [must] W-3 | intro.tex ¶4 (key observation/system) | Tie to contract, conditionally: "because a committed query's outstanding reads are bounded, independent queries must supply the concurrency" — no starvation claim beyond measurement (E2). | Obj 2; N-2 |
| [must] W-4 | background.tex §2.2 ¶2 | Extend existing honesty ("interface does not determine cost; residency does") with, scoped to native devices: "the runtime cannot set queue depth, attach priority, or direct device parallelism; outstanding misses are the only concurrency it generates," plus the non-exploitation sentence: "CommitANN exploits none of the class's device-side features and treats the device as a variable-cost page store; the class properties shape the problem, they are not a source of advantage." | Obj 4 |
| [must] W-5 | motivation.tex §3.3 + C3 box | "One query sustains 0.98 effective queue depth" → "the demand-fetching policy sustains 0.98…"; pair with E2's committed-path QD at K=1/8/16; C3 substrate phrasing conditional per E2 decision rule (below). | Obj 2 |
| [must] W-6 | design.tex §4.1 Overview | New "Interface contract" paragraph: "The runtime interacts with the device through page identifiers, bounded batch requests, and a readiness condition (Eq. 1). This contract is equally implementable over a block-I/O backend (§6.x), so the fetching and scheduling organization does not depend on CXL." + non-exploitation sentence + RAM-region wording ("neither manages nor directs… served transparently"). | W1 core; Obj 4 |
| [must] W-7 | impl.tex "Device access path" | Own the dual-surface story: "The emulated device exposes two surfaces over the same address space: a batched control surface (VMEM_IOC_READ_BATCH with admission permits), which makes device parallelism measurable and admission enforceable, and the memory-semantic surface (the mapped region), whose page faults fetch exactly the pages the access stream touches — the surface a native CXL.mem device presents. We evaluate both surfaces (§6.x)." No claim that ioctl is faster. | Obj 3; CA4 |
| [must] W-8 | eval.tex — new subsection "Interface and Access-Surface Cost" | E1 table (columns: QPS, P99, CPU s/query, µs/page — per surface; T2I-10M primary, LAION-10M secondary), E3 table (with cost decomposition: copies, syscalls, DMA), E2 sentence; hypothesis-marked until run. | Obj 1/7 |
| [should] W-9 | related.tex far-memory ¶ | Add: "CommitANN is the runtime layer for devices that present Flash as memory; it does not compete with the device designs it builds on," contrasting with fault/hotness inference. | positioning |
| [must] W-10 | discussion.tex ¶1 | "Both access surfaces are measured on the emulated device; native Flash-backed CXL.mem devices, direct CXL-DRAM reranking, and larger-scale indexes remain future work" — identical wording to W-12. | Obj 6 |
| [must] W-11 | claim-hygiene sweep (all sections) | No sentence with the interface as subject of a performance verb; speedups attributed to mechanisms; "FPGA path" wording everywhere; grep-driven pass over abstract/intro/design/eval. | W1 hygiene |
| [must] W-12 | osdi27 cover letter, items 4 and 6 | Extend with E1/E2/E3 and the same scoping sentences as W-10; resolving sentences mirrored. | Obj 6 |
| [must] W-13 | appendix.tex | Delete duplicated fig:eval-robustness block (main text carries it) and the author-facing Fill-in Checklist before submission. | space; Obj 7 |
| [must, conditional] W-14 | abstract/§1 | Insert exactly one of R-a / R-a′ / R-b once its trigger fires; never an untriggered template. | Obj 6; N-1 |
| [should] W-15 | appendix.tex line 2 vs main.tex line 2 | Reconcile "11-page limit" vs "12 body pages" comments. | Obj 7 |

**Resolving-sentence templates (never submitted with unfilled slots):**
- **R-a (E3: NVMe arm wins or matches):** "A block-I/O backend on the same media sustains [comparable throughput / +X% throughput] at [higher/lower] per-page interface cost, so all reported speedups stem from fetching and scheduling organization rather than from the access interface."
- **R-a′ (E3: emulated Flash-CXL arm wins on identical media):** "On identical media, the emulated Flash-CXL path sustains [X% higher] throughput at [lower/higher] per-page CPU cost (Table Z); we attribute this to [named measured components of the emulated path — e.g., batch-submission amortization, hit-path structure], not to a property of native CXL.mem, which remains unmeasured." Forbidden form: any sentence reading as "CXL is faster than NVMe."
- **R-b (E1: mmap arm far slower, outside overlapping 95% CIs):** "Headline configurations use the emulated device's batched control surface; memory-surface access is characterized separately (Table Y)." Scope statement becomes "devices exposing both a memory-semantic and a control surface (e.g., skybyte, fromblocktobyte)"; the memory-surface claim is bounded by the E1 table plus the mot-cliff hit microbenchmarks.

---

## 4. Experiment table

| Tag | Name | Setup | Metrics | Output | Supports | Feasibility / pre-registered rules |
|---|---|---|---|---|---|---|
| [must] E1 | Access-surface A/B | T2I-10M primary + LAION-10M secondary; T=8, L=primary; same cache/buffers/address space; arm A = batched-ioctl control surface, arm B = mmap fault-driven surface (both implemented today) | QPS, P99, CPU s/query, µs/page (kernel time) per surface; hit-only microbench extends mot-cliff (whose hit numbers already came through the fault surface) | One table in §6.x | CA2/CA4; dual-surface claims; R-b trigger | High — no new hardware work. Honest clause: if B is far slower, R-b fires and headline numbers are scoped to the control surface. |
| [must] E2 | Committed-path device parallelism | Reuse mot-c3 instrumentation; T2I-10M; K=1, K=8, K=16 | effective QD, outstanding-read distribution | Extends fig:mot-c3 (or one sentence + numbers in §6.x) | W-3/W-5; C3 framing | High — counters exist. **Decision rule:** if committed-path K=1 effective QD ≥ 10× the demand-fetching 0.98, drop the parallelism-starvation framing; defend C3 as policy-level (post-commitment concentrates reads into one wait window), consistent with the measured 4.1× concurrency gain. |
| [must] E3 | Interface A/B: CommitANN over io_uring/NVMe | io_uring backend (registered buffers, polled queues) implementing the same page contract; same two SSDs, same 4 GiB cache policy, identical scheduling above the contract; primary point T2I-10M at L=400; recall validated identical (same search decisions) | QPS, P99, CPU s/query; decomposition: copies, syscalls, DMA | One table in §6.x (sweep overflow to appendix) | CA1; makes W-6 portability measured; R-a/R-a′ trigger | Medium — new backend module + recall-identical validation. **Pre-registered:** whichever arm wins is reported in §6.x and the matching abstract sentence (R-a or R-a′) is inserted; no outcome-based removal; if the schedule forces a choice, E3 runs before any CXL-scoped claim ships. |

---

## 5. Space budget

Content exceeds the 12-page OSDI body limit; the 17pp-vs-12pp decision remains pending. Funding for the [must] items: W-1/2/3/4/5/6/7/11 are sentence-level (≈0.1–0.15 pp net after deleting compensating hedge text); W-8 (E1+E2 compact table + paragraph, E3 table) ≈ 0.35 pp — E3's sweep, if run, overflows to the appendix with a one-line pointer; W-13 reclaims ≈0.3 pp of pressure (appendix duplicate + checklist); W-15 is zero-cost. If the 12pp decision lands tight, the cut order is: W-9 first (related-work clause), then E3's secondary datasets, then E1's LAION arm — E3's primary point and E1's primary dataset are non-negotiable, since the withdrawn W1 is contingent on them.

---

## 6. Residual risks; conceded vs defended

**Conceded (in writing, §2.2/§4.1/§5/§8/letter):** no mechanism requires CXL; no device-side feature exploited; interface performance not claimed; 0.98 is the demand-fetching policy's number; native CXL.mem unmeasured; headline numbers may come from the control surface (R-b branch).

**Defended:** the contribution stands as a measured scheduling contract for variable-cost memory; the device class defines the problem (C2) and the title's "over Flash-backed CXL Memory" is an accurate substrate statement ("over", never "because of"); tier-uniform operation (C4) is demonstrated.

**Residual risks:**
1. **Decorative-framing risk** — a different reviewer may still call CXL a label. Mitigation: the scope statement converts this from a contradiction into a stated limitation; residual scoring risk accepted.
2. **E3 engineering risk** — new backend module + recall-identical validation; if it slips, the fallback is W-6's contract wording marked "designed for, not yet measured," which is materially weaker — do not ship CXL-scoped claims in that state; W1's withdrawal is contingent on E1/E2/E3 landing.
3. **E1/E2 outcome risk** — both branches have pre-registered text (R-b, decision rule); no improvisation at camera-ready.
4. **Consistency risk** — paper, cover letter, and Limitations must carry identical scoping (W-10/W-12); check before submission.
5. **Permanence** — native-device behavior stays unmeasured regardless of outcomes; the concession text is permanent, not a temporary hedge.
