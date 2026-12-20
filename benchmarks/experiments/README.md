# Experimental Research Implementations

> **Research prototypes; not part of the supported production API.**
> These headers and benchmarks are **never installed** by `cmake --install` and are built only when configuring with `-DQUEUE_BUILD_EXPERIMENTS=ON`.

For the supported production library, use `include/spsc_queue.hpp` (`lfq::SPSCQueue`) and `include/mutex_queue.hpp` (`lfq::MutexRingQueue`).

## Contents

| Phase | Files | Purpose |
|---|---|---|
| Phase 3 (payloads & affinity) | `phase3_benchmark_support.hpp`, `phase3_benchmark.cpp` | Fixed-size payloads (8/64/256 B), staged `BatchedMutexRingQueue`, Linux `pthread_setaffinity_np` per-thread pinning |
| Phase 4 (direct batching) | `direct_batch_mutex_queue.hpp`, `test_direct_batch_queue.cpp`, `phase4_benchmark.cpp` | No-intermediate-staging-copy `DirectBatchMutexRingQueue` (two-segment `std::copy_n` wraparound; **not zero-copy**) |
| Phase 5 (batched SPSC) | `batched_spsc_queue.hpp`, `test_batched_spsc_queue.cpp`, `phase5_benchmark.cpp` | Experimental preconstructed-storage `BatchedSPSCQueue` (historical baseline; see Phase 5 closure for confounder analysis) |
| Phase 5 closure (fair matched-lifetime) | `batched_spsc_matched_queue.hpp`, `test_matched_batched_spsc.cpp`, `phase5_fair_benchmark.cpp`, `asm_probe.cpp` | `MatchedLifetimeBatchedSPSCQueue` matching `lfq::SPSCQueue`'s `std::allocator` + `construct` + `launder` + `destroy` lifetime; assembly probe |

## Building Experiments

```bash
cmake -S . -B build-experiments -DCMAKE_BUILD_TYPE=Release -DQUEUE_BUILD_EXPERIMENTS=ON
cmake --build build-experiments --parallel
ctest --test-dir build-experiments --output-on-failure
```

Only the three unit/stress tests (`test_direct_batch_queue`, `test_batched_spsc_queue`, `test_matched_batched_spsc`) are registered with CTest; benchmark binaries are never executed as part of ordinary CTest runs.

See [`docs/EXPERIMENTS.md`](../../docs/EXPERIMENTS.md) and [`docs/RESEARCH_INDEX.md`](../../docs/RESEARCH_INDEX.md) for methodology, results, and known caveats.
