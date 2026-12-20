# Phase 4 Methodology

## Research Question
How much of the throughput/latency gap observed in Phase 3's `BatchedMutexRingQueue` was caused by **intermediate staging writes** and **element-by-element wraparound copying**, versus mutex lock acquisition and payload memory movement?

## Four Implementations Compared (same capacity: 65,536 physical / 65,535 usable)
1. `spsc` — unmodified `lfq::SPSCQueue<T, 65536>` (single-element acquire/release).
2. `mutex` — unmodified `lfq::MutexRingQueue<T, 65536>` (single-element mutex).
3. `staged_mutex` — Phase 3 `phase3::BatchedMutexRingQueue<T, 65536>` (per-batch `buf[i] = T(sent + i)` staging refill inside the timed loop + element-by-element modulo copy).
4. `direct_mutex` — Phase 4 `phase4::DirectBatchMutexRingQueue<T, 65536>` (pre-populated caller buffer, no per-batch refill loop inside the timed loop, two-segment contiguous `std::copy_n` wraparound). Cyclic sequence `(recvd + i) % B` is strictly verified by the consumer.

## Two Distinct Latency Categories (never conflated)
- **Category 1 — Batch service median (`batch_service_median_ns`)**: Uncontended single-threaded `try_push_batch` + `try_pop_batch` elapsed time (excludes lock contention and batch-formation wait).
- **Category 2 — Per-item residence latency (`item_residence_{median,p99,p999}_ns`)**: Concurrent enqueue-ready timestamp to dequeue timestamp across a preallocated `std::vector<steady_clock::time_point>` (warm-up first 10% excluded). Captures queue waiting + locking + copy + scheduling, **not** external arrival-rate batch formation.

## Note on Effective Payload Rate
`items/s × sizeof(T)` is an **effective payload transfer rate**, not measured DRAM bandwidth.

## Native Bare-Metal Linux Reproduction
```bash
g++ -std=c++17 -O3 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -pthread \
  -Iinclude -Ibenchmarks/experiments \
  benchmarks/experiments/phase4_benchmark.cpp \
  -o /tmp/cpp-lockfree-phase4-build/phase4_benchmark

bash scripts/run_phase4_benchmarks.sh --mode=per-thread \
  --producer-cpu=<P0> --consumer-cpu=<P1> \
  --items=20000000 --runs=7 --invocations=3 --latency-samples=100000
```
