# Phase 3 Methodology & Reproducible Execution Protocol

## 1. Environments & Separation Rule

- **WSL2 (this session)**: Ubuntu 24.04.4 LTS on Microsoft Hypervisor (`6.6.87.2-microsoft-standard-WSL2`, host Intel Core Ultra 5 125H). All results produced here are labelled **`environment=WSL2`**.
- **Native bare-metal Linux**: **Pending / not available** in this session. Never merge WSL2 and native Linux CSV rows into a single unexplained aggregate.

## 2. Three Distinct Execution Modes

1. **`unrestricted`**: OS scheduler places producer and consumer threads across permitted CPUs `0-17`.
2. **`taskset` (Phase 2 baseline)**: Process-level CPU-set constraint (`taskset -c 0,2`); threads may still migrate between the two CPUs.
3. **`per-thread` (Phase 3)**: Inside each worker thread, `pthread_setaffinity_np` pins producer to `--producer-cpu` and consumer to `--consumer-cpu`, then `pthread_getaffinity_np` verifies the effective mask equals that single requested CPU. Any failure aborts the run loudly with a non-zero exit code (no silent fallback).

## 3. Payload Types (`benchmarks/experiments/phase3_benchmark_support.hpp`)

- `Payload<8>`: 8 bytes (`std::uint64_t seq`), `static_assert(sizeof == 8)`.
- `Payload<64>`: 64 bytes (`seq` + zero-initialized 56-byte `std::array`), `static_assert(sizeof == 64)`.
- `Payload<256>`: 256 bytes (`seq` + zero-initialized 248-byte `std::array`), `static_assert(sizeof == 256)`.
- All three are `std::is_trivially_copyable_v`, nothrow default/copy/move constructible & assignable, zero dynamic allocations.

## 4. Queue Implementations Compared

| Label | Class | Storage | Lock Acquisitions / Item | Capacity (physical / usable) |
|---|---|---|---:|---|
| `spsc` | `lfq::SPSCQueue<T, N>` (unmodified) | `std::allocator<T>` single alloc | 0 (atomic acquire/release) | 65,536 / 65,535 (TP), 1,024 / 1,023 (RT) |
| `mutex` | `lfq::MutexRingQueue<T, N>` (unmodified) | `std::unique_ptr<std::optional<T>[]>` | 2 (1 push + 1 pop) | 65,536 / 65,535 (TP), 1,024 / 1,023 (RT) |
| `batched_mutex` | `phase3::BatchedMutexRingQueue<T, N>` (experimental) | `std::unique_ptr<T[]>` | Measured dynamically (`lock_acquisitions / items`) | 65,536 / 65,535 (TP), 1,024 / 1,023 (RT) |

> **Latency fairness note:** For `spsc` and `mutex`, RT latency measures a **single-element** ping-pong round trip. For `batched_mutex`, RT latency measures a **full-batch-of-B** ping-pong round trip (batch formation + transfer + echo). Neither is one-way queue latency.

## 5. Percentile & Statistical Conventions

- Latency uses `std::chrono::steady_clock`, sorted ascending, warm-up excluded, **nearest-rank** (`ceil(p * N) - 1`, no interpolation) — matching `benchmarks/benchmark.cpp`.
- Every individual throughput repetition is written to `summary.csv` (not just the invocation median).
- Sample standard deviation (`n - 1`) is used when summarizing variation across independent invocations.

## 6. Reproducing on Native Bare-Metal Linux

```bash
g++ -std=c++17 -O3 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -pthread \
  -Iinclude -Ibenchmarks/experiments \
  benchmarks/experiments/phase3_benchmark.cpp \
  -o /tmp/cpp-lockfree-phase3-build/phase3_benchmark

# Pick two verified physical P-cores on the same socket from lscpu -e
bash scripts/run_phase3_benchmarks.sh --mode=unrestricted --items=20000000 --runs=7 --invocations=3 --latency-iters=100000
bash scripts/run_phase3_benchmarks.sh --mode=per-thread --producer-cpu=<P0> --consumer-cpu=<P1> --items=20000000 --runs=7 --invocations=3 --latency-iters=100000
```
