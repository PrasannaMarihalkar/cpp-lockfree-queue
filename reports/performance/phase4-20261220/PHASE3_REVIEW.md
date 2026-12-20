# Phase 3 Forensic Review

- **Review date**: 2026-12-20
- **Reviewed directory**: `reports/performance/phase3-20261220/`
- **Reviewed sources**: `benchmarks/experiments/phase3_benchmark.cpp`, `benchmarks/experiments/phase3_benchmark_support.hpp`
- **Historical files modified**: **None**

## 1. Programmatic Verification of Phase 3 CSV

- Total rows verified: **540 / 540**
- Unverified or non-zero exit rows: **0**
- Recomputed `per-thread` (`producer=0, consumer=2`) statistics match `REPORT.md` verbatim:

| Payload (B) | SPSC Med (M/s) | SPSC Eff. Payload Rate* | Mutex Med (M/s) | Ratio (SPSC/Mutex) | Batched B=1 | Batched B=16 | Batched B=64 |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 8 | 532.48 | 4.26 GB/s | 7.48 | 71.22× | 7.22 | 67.41 | 114.46 |
| 64 | 49.82 | 3.19 GB/s | 7.37 | 6.76× | 3.93 | 14.55 | 26.57 |
| 256 | 19.93 | 5.10 GB/s | 5.40 | 3.69× | 5.01 | 9.13 | 8.21 |

*\*Effective payload rate = `items/s × sizeof(T)`. This is **not** measured DRAM bandwidth (cache residency, write-allocate traffic, and metadata accesses are not measured without `perf`).*

## 2. Confirmed Phase 3 `BatchedMutexRingQueue` Implementation Facts

1. **`std::vector<T>` allocation timing**: Allocated inside each worker thread **before** `start.store(true)` — so heap allocation does **not** occur inside the timed loop.
2. **Extra staging writes inside the timed loop**: On every batch, the producer writes `buf[i] = T(seq + i)` into `std::vector<T>` and then `try_push_batch(buf.data(), want)` copies `buf[i]` into `slots_[(head_ + i) & kMask]`. On the consumer side, `try_pop_batch` copies `slots_[idx]` into `buf[i]` and the consumer then reads `buf[i].sequence()`.
3. **Element-by-element wraparound**: Uses a per-element loop `slots_[(head_ + i) & kMask] = src[i]` rather than two contiguous `std::copy_n` segments.
4. **Lock acquisitions**: One `std::lock_guard<std::mutex>` per `try_push_batch` / `try_pop_batch` call. Partial batches are accepted and returned as the transferred element count.
5. **Latency scope**: `run_batched_latency` measures **full-batch-of-B ping-pong round-trip time**, not single-item residence latency or pure batch service time.
6. **Hypothesis for Phase 4**: Isolating the staging `std::vector<T>` copy and switching to two-segment contiguous `std::copy_n` transfer will test how much of the gap between `BatchedMutexRingQueue` and `MutexRingQueue`/`SPSCQueue` comes from intermediate staging vs. locking and payload transfer.
