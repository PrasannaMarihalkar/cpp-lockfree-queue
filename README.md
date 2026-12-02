# cpp-lockfree-queue

A header-only, single-producer single-consumer (SPSC) wait-free/lock-free ring buffer in C++17, benchmarked against a `std::mutex`-protected `std::queue`.

> **Concurrency Scope:** This data structure is strictly **Single-Producer, Single-Consumer (SPSC)**. Exactly one thread may call `try_push` and one thread may call `try_pop`.

## Repository Layout

```text
include/spsc_queue.hpp     Header-only SPSC ring buffer
include/mutex_queue.hpp    Baseline std::queue + std::mutex wrapper
benchmarks/benchmark.cpp   Throughput + ping-pong round-trip latency harness
tests/tests.cpp            Unit tests, destructor drain check, and 10M-item stress test
benchmark_output.txt       Raw output from the Linux WSL2 benchmark run below
CMakeLists.txt             CMake build configuration
```

Zero external dependencies — C++17 standard library only.

## Build & Run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/tests
./build/benchmark
```

For reproducible latency measurements on Linux, pin each thread to a separate physical core:

```bash
taskset -c 2,4 ./build/benchmark
```

## Test Results

Verified in WSL2 Ubuntu (`g++ -std=c++17`, Release `-O3 -DNDEBUG`, AddressSanitizer + UndefinedBehaviorSanitizer, and ThreadSanitizer):

```text
[PASS] test_basic_fifo
[PASS] test_full_empty_boundaries
[PASS] test_concurrent_stress (10000000 items, in-order, none lost/duplicated)
[PASS] test_move_only_type
[PASS] test_destructor_drains_non_default_items

All tests passed.
```

## Benchmark Results

Measured in WSL2 Ubuntu (`g++ -std=c++17 -O3 -DNDEBUG`, unpinned):

```text
=== Throughput benchmark (20000000 items, 65536 capacity) ===
[lock-free SPSC    ] throughput:    375905481 items/sec  (0.053 sec for 20000000 items)
[mutex queue       ] throughput:      7841078 items/sec  (2.551 sec for 20000000 items)

[SPSC ping-pong latency, round-trip, 200000 iters]
  min:       247 ns
  mean:      386 ns
  median:    325 ns
  p99:       425 ns
  p99.9:    5819 ns
  max:    1712926 ns

[Mutex ping-pong latency, round-trip, 200000 iters]
  min:       412 ns
  mean:     1812 ns
  median:   1521 ns
  p99:      8153 ns
  p99.9:   55282 ns
  max:    1222383 ns
```

Full raw output: [`benchmark_output.txt`](./benchmark_output.txt).

### Summary

| Metric | Lock-free SPSC | Mutex queue | Speedup |
| :--- | :--- | :--- | :--- |
| Throughput | 375.9M items/sec | 7.8M items/sec | ~48x |
| Median round-trip latency | 325 ns | 1,521 ns | ~4.7x |
| p99 round-trip latency | 425 ns | 8,153 ns | ~19.2x |
| p99.9 round-trip latency | 5,819 ns | 55,282 ns | ~9.5x |

*(Note: Unpinned WSL2 runs include occasional OS scheduler preemptions in `max` and `p99.9`; pin threads to isolated cores on bare-metal Linux for hardware-floor tail measurements.)*

## Design Notes

- **No CAS / `compare_exchange`:** Under SPSC, `head_` is written exclusively by the producer and `tail_` exclusively by the consumer. Plain atomic loads/stores avoid read-modify-write CAS loops.
- **Cache-line isolation:** `head_`, `tail_`, `cached_tail_`, and `cached_head_` are aligned to 64-byte cache-line boundaries (`alignas(64)`) to prevent false sharing between producer and consumer cores.
- **Acquire/Release ordering:** Producer publishes slots with `memory_order_release` on `head_`; consumer synchronizes with `memory_order_acquire` on `head_` (and symmetrically for `tail_`), providing happens-before guarantees on ARM and x86 without `seq_cst` fences.
- **Cached shadow indices:** `cached_tail_` and `cached_head_` avoid cross-core atomic loads until the ring buffer appears full or empty.
- **Power-of-two capacity & one sentinel slot:** Capacity is enforced at compile time to be a power of two `>= 2` (usable capacity `Capacity - 1`), enabling bitmask wraparound (`& kMask`) and unambiguous empty (`head == tail`) vs. full (`next_head == tail`) checks.
- **Non-default-constructible & move-only types:** Storage uses raw `std::aligned_storage_t` with placement `new` on push and explicit `~T()` on pop and in `~SPSCQueue()`.
