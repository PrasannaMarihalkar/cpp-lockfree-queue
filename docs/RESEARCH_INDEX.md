# Research Index (Phases 2–5 Closure)

All runtime benchmark studies below were conducted in **WSL2 (Ubuntu 24.04.4 LTS, kernel `6.6.87.2-microsoft-standard-WSL2`, Microsoft Hypervisor)** on an Intel Core Ultra 5 125H host using **GCC 13.3.0 `-std=c++17 -O3 -DNDEBUG`**. Native bare-metal Linux timings, `perf` hardware counters, ARM64 execution, and formal model checking remain **PENDING / UNAVAILABLE**.

| Phase | Purpose | Source Code | Report & CSV | Verification Status | Key Limitations |
|---|---|---|---|---|---|
| **Phase 2** | Baseline `SPSCQueue` vs `MutexRingQueue` (unrestricted & `taskset -c 0,2`) | `benchmarks/benchmark.cpp` | [`phase2-20261220/REPORT.md`](../reports/performance/phase2-20261220/REPORT.md) (`PHASE2_AUDIT.md`, 24 rows) | Audited (PASS w/ qualifications) | WSL2 virtualized topology; `taskset` ≠ strict pinning; no `perf` |
| **Phase 3** | Payload sizes (8/64/256 B), `pthread_setaffinity_np`, staged batched mutex | `benchmarks/experiments/phase3_benchmark*` | [`phase3-20261220/REPORT.md`](../reports/performance/phase3-20261220/REPORT.md) (540 rows) | Audited (PASS w/ note) | Staging buffer copy; `B=16/64` latency had 3,125 samples |
| **Phase 4** | Direct two-segment batching vs staged batching | `benchmarks/experiments/direct_batch_mutex_queue.hpp`, `phase4_benchmark.cpp` | [`phase4-20261220/REPORT.md`](../reports/performance/phase4-20261220/REPORT.md) (450 rows) | Audited (Release + TSan clean) | Historical binary had `% bs` modulo in `direct_mutex` loop |
| **Phase 5** | Initial preconstructed `BatchedSPSCQueue` | `benchmarks/experiments/batched_spsc_queue.hpp`, `phase5_benchmark.cpp` | [`phase5-20261220/REPORT.md`](../reports/performance/phase5-20261220/REPORT.md) (**Superseded**, 450 rows) | Superseded (see warning banner) | Storage/input/modulo confounders; failed mutex locks uncounted |
| **Phase 5 Closure** | **Primary fair study**: `MatchedLifetimeBatchedSPSCQueue` + x86-64 disassembly | `benchmarks/experiments/batched_spsc_matched_queue.hpp`, `phase5_fair_benchmark.cpp`, `asm_probe.cpp` | [`phase5-closure-20261220/REPORT.md`](../reports/performance/phase5-closure-20261220/REPORT.md) (495 rows) | Audited (Release, ASan+UBSan, TSan `setarch -R`, x86-64 asm) | WSL2 only; `perf`, AArch64, and model checking pending |

Total raw-to-CSV verified rows: **1,959 / 1,959** (0 mismatches). Integrity digests: [`reports/performance/SHA256SUMS.txt`](../reports/performance/SHA256SUMS.txt).
