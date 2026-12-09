# HNSW-PQ 1M: dependency-accounting follow-up

The completed eleven-point calibration and its original receipts remain unchanged.
All candidate FP32 scores, ordered top10 results and recall values passed their
independent numerical checks. The actual run used a 2GiB cgroup limit with swap
disabled. Those observations remain usable as offline quality evidence.

During the subsequent PipeANN review, a similar dependency-inventory gap prompted
a separate, bounded, read-only audit of HNSW's exact target build-authentication
path. No ANN query was executed, no source was changed, and no existing experiment
was rerun. The old authentication still passed while the trace identified these
regular files outside the original inode-deduplicated runtime inventory:

| File | File bytes | Page bytes |
| --- | ---: | ---: |
| `/usr/include/tbb/tbb.h` | 641 | 4,096 |
| `/usr/lib/python3.14/__pycache__/sitecustomize.cpython-314.pyc` | 305 | 4,096 |
| `/usr/lib/python3/dist-packages/distutils-precedence.pth` | 151 | 4,096 |
| `/etc/ssl/openssl.cnf` | 12,509 | 16,384 |

The observed omissions total28,672 page bytes. Adding them conservatively to the
original2,135,258,210-byte phase estimate gives2,135,286,882 bytes, still below the
2,147,483,648-byte limit by12,196,766 bytes. This is a retrospective calculation
using current file identities. It is not an original pre-ANN admission record,
and it does not establish their exact identities during the completed run.

The probe traced current build authentication, including its compiler dependency
checks. It did not trace every path of the original calibration. Accordingly,
neither the original inventory's `complete` flag nor this addendum should be used
to claim exhaustive dependency coverage. Preserve the original acceptance as the
result of its frozen protocol, and state this later audit limitation alongside it.
The eleven numerical quality points are retained; they are not a full-service
resource or performance result.

Before reusing this helper as the admission authority for a new formal profile,
include interpreter startup files, existing bytecode, actual loader/configuration
reads and compiler header probes in its authenticated inventory and postchecks.
Qualify that new source identity separately. This task does not modify the
protected250-file HNSW source freeze or silently replace the completed run.

Evidence: `evidence/hnswpq-target-v1/dependency-audit-v1/` contains the exact
read-only probe, trace, target authentication receipt and `observed-omissions.json`.
The trace has1,126 successful absolute open paths, with no unmatched resumed
calls; special files/directories and the probe's own script are identified
separately. File identities and SHA256 values are retained in the omission report.
