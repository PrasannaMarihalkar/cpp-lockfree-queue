# Experimental Implementations

All files under `benchmarks/experiments/` are **research prototypes; not part of the supported production API**. They are excluded from CMake installation and disabled by default (`-DQUEUE_BUILD_EXPERIMENTS=OFF`).

## Prototypes
1. **`phase3::BatchedMutexRingQueue`** (`phase3_benchmark_support.hpp`) — Fixed-capacity mutex ring buffer with element-by-element modulo batch transfer (uses caller staging `std::vector<T>`).
2. **`phase4::DirectBatchMutexRingQueue`** (`direct_batch_mutex_queue.hpp`) — No-intermediate-staging-copy (**not zero-copy**) mutex ring using two-segment contiguous `std::copy_n` wraparound. MPMC-safe; `noexcept` omitted because `std::mutex::lock()` may throw `std::system_error`.
3. **`phase5::BatchedSPSCQueue`** (`batched_spsc_queue.hpp`) — Value-initialized `std::unique_ptr<T[]>` batched SPSC queue for trivially copyable types, publishing/reclaiming one batch per `memory_order_release` store.
4. **`phase5::MatchedLifetimeBatchedSPSCQueue`** (`batched_spsc_matched_queue.hpp`) — Matches `lfq::SPSCQueue`'s `std::allocator<T>` + `construct` + `std::launder` + `destroy` lifetime model so batching can be benchmarked fairly against production.

## Key Limitations
- `MutexRingQueue` uses `std::optional<T>` slots (`16 / 72 / 264 B` for `8 / 64 / 256 B` payloads), whereas raw-`T` experimental queues use `8 / 64 / 256 B`.
- Experimental benchmarks use Linux `pthread_setaffinity_np` when `--mode=per-thread` is selected (compile and run cleanly in `--mode=unrestricted` on non-Linux hosts).
- Hardware `perf` counters, bare-metal Linux, ARM64 hardware, and formal model checking (Relacy / CDSChecker) remain pending.
