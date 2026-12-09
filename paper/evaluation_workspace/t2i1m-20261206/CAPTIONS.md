# Figure caption drafts

These captions accompany the standalone figures. They have not been inserted into the manuscript. Here, T2I-1M denotes the first million vectors of the existing T2I-10M corpus, with exact ground truth recomputed for this subset. Setup text must state that scope explicitly.

## CXL-ANNS software mechanisms

**File:** `figures/cxlanns-mechanisms.pdf`  
**Suggested label:** `fig:cxlanns-software`

Throughput and P99 latency of an independent CPU implementation of CXL-ANNS software mechanisms on T2I-1M. Base disables both mechanisms; Cache adds an 8 MiB hop cache; Prefetch adds depth-1 adjacency prefetching; Both enables both. One search thread serves one active query, with vectors and graph edges in physical CXL System RAM. Each dot is a ratio to Base in the same paired repetition; bars show the median of five ratios. Each run measures 10,000 queries after 2,000 warmup queries. All configurations achieve Recall@10 = 0.95032. This study excludes endpoint acceleration and does not compare complete systems.

**Text beside the figure:** Define the independent software implementation once; retain the shared-host setting and specify its NSG index and L=200 in the setup. Do not describe these points as CommitANN speedups or apply the primary figures' confidence-interval convention. The two panels use ratios near one to show the small changes; the accompanying CSV retains absolute QPS and milliseconds.

## Vamana/PQ and native PipeANN calibration

**File:** `figures/vamana-pipeann-calibration.pdf`  
**Suggested label:** `fig:t2i1m-quality-calibration`

Recall@10 on the fixed 2,000-query calibration set for T2I-1M. Separate panels retain all six tested search settings for Vamana/PQ and native PipeANN. The dashed line marks the 0.92 quality target. Circled points are the smallest tested L values meeting that target: L=200 for Vamana/PQ and L=400 for PipeANN. Hollow points fall below the target. Equal L values do not imply equal search work across the two implementations. These measurements establish calibration settings; held-out test quality and service performance are not reported here.

**Text beside the figure:** State the native Vamana graph's three unreachable nodes and the separate index/search configurations in the setup. Each point is one calibration pass; connecting lines guide the eye and do not supply interpolated operating points. Do not substitute these 1M settings for the current manuscript's 10M settings.

## HNSW-PQ calibration grid

**File:** `figures/hnswpq-calibration.pdf`  
**Suggested label:** `fig:hnswpq-quality-calibration`

HNSW-PQ Recall@10 on the fixed 2,000-query calibration set for T2I-1M. Rows give the candidate budget r for full-precision reranking; columns give efSearch. Numbers show all 11 measured configurations. Green cells meet the 0.92 quality target, gray cells fall below it, and dashes denote untested settings. Six configurations meet the target. No serving configuration has been selected, and the grid does not measure the performance benefit of CommitANN's mechanisms.

**Text beside the figure:** Keep the post-run dependency-accounting qualification with the experimental records. These are numerical quality measurements, not evidence of a complete host-memory budget or full-service performance. Do not describe the example (r=400, efSearch=512) as the fastest or selected serving configuration.
