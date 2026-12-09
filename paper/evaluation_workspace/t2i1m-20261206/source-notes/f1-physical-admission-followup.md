# F1 on giga: physical-admission follow-up

The current F1 plan has executed zero queries and claimed zero cases. Keep the
original95-file source freeze, target build/qualification,48-case plan and all
calibration evidence unchanged. This note records a newly observed prerequisite;
it does not authorize changing host memory, shared library pages or hardware.

## Observed state

At02:08:35UTC, node0 had3,605,303,296 bytes free, above the existing2.5GiB gate.
Thus the latest failure is not lack of free host DRAM. A read-only invocation of
the exact staged `common.live_resources(..., physical=True)` under strict
node0/CPU4--11 failed at `supervisor residency outside host node0`, before ANN
launch or case claim. Its retained NUMA maps contain9,940,992 bytes on node1 in
file-backed Python/library/locale mappings, including shared mappings also used
by other processes. No unnamed anonymous mapping is reported on node1 in that
snapshot. Mixed file/COW mappings need the existing per-page classification
before making a stronger statement about every page.

`/sys/bus/dax/devices` has no DAX devices. The current F1 resource helper also
requires a DAX system-RAM range, so that subsequent condition cannot pass on
this snapshot. The existing F3a physical proof instead joins firmware root
decoder0.0, targetUID4/host bridge, endpoint0000:bf:00.0/mem0 and all online
node1 blocks. That proof established physical CXL for the accepted F3a runs;
the absence of DAX does not invalidate those results or establish that node1
is ordinary DRAM.

Evidence: `evidence/f1-target-v2/physical-readiness-v1.json` and
`resource-before-serving-v2.json`. No F1 performance or held-out quality result
was obtained. Current protocol refusal must remain separate from quality,
algorithmic capacity and temporary host availability.

## Required decisions before a new qualified profile

The firmware topology proof can reuse the already checked native helper,
preserving all endpoint/capacity/block-containment checks. It needs independent
tests for both valid firmware mapping and wrong/ambiguous identities; simply
removing the DAX requirement is insufficient.

The runtime-page condition needs an explicit resource policy. Two concrete
approaches are possible:

- Keep every non-cache page on node0 using an isolated, owned interpreter/library
  runtime, rebind all executable/runtime identities, and qualify actual placement.
  Moving or evicting globally shared library pages is outside this task's authority.
- Permit only independently identified shared runtime file pages outside node0,
  keep anonymous/COW/application data strict, and charge those pages conservatively
  to all applicable resource bounds. The total CXL budget must include them. The
  current256MiB cache already fills the declared256MiB CXL payload limit, so this
  approach requires a new explicitly frozen cache/budget allocation, equally used
  by all compared modes, before any test access. It is not a blanket NUMA waiver.

Either approach needs a new source/profile/plan identity and generated plus
target qualification. Preserve the old unrun plan. Do not silently ignore these
pages, count them only in a convenient budget, or relabel the old plan as passed.
Meanwhile the separately bounded node1 offline quality experiments can proceed.
