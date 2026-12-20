# Performance Research Artifacts

All historical experiment results (Phases 2 through 5 Closure) are preserved under dated subdirectories. **All runtime measurements in these directories were collected in WSL2 (Ubuntu 24.04.4 LTS, kernel `6.6.87.2-microsoft-standard-WSL2`, Microsoft Hypervisor) on an Intel Core Ultra 5 125H host — they are NOT native bare-metal Linux results.**

See [`docs/RESEARCH_INDEX.md`](../../docs/RESEARCH_INDEX.md) for the consolidated index and [`docs/RELEASE_AUDIT.md`](../../docs/RELEASE_AUDIT.md) for the independent four-reviewer audit qualifications.

## Directory Map

| Directory | Status | CSV Rows | Notes |
|---|---|---:|---|
| `phase2-20261220/` | Valid (see `PHASE2_AUDIT.md`) | 24 | Baseline `SPSCQueue` vs `MutexRingQueue` (unrestricted & `taskset -c 0,2`) |
| `phase3-20261220/` | Valid with audit note | 540 | Payload size (8/64/256 B) + `per-thread` pinning + staged batched mutex |
| `phase4-20261220/` | Valid with audit note | 450 | Direct vs staged batching (`% bs` confound noted in `RELEASE_AUDIT.md`) |
| `phase5-20261220/` | **Superseded** | 450 | Historical preconstructed `BatchedSPSCQueue`; see warning banner |
| `phase5-closure-20261220/` | **Primary fair study** | 495 | Matched-lifetime `MatchedLifetimeBatchedSPSCQueue` + x86-64 disassembly |

`SHA256SUMS.txt` records SHA-256 digests for all curated research files in this tree.
