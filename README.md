# C++17 Bounded SPSC Ring Buffer

[![CI](https://github.com/PrasannaMarihalkar/cpp-lockfree-queue/actions/workflows/ci.yml/badge.svg)](https://github.com/PrasannaMarihalkar/cpp-lockfree-queue/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

A header-only bounded SPSC ring buffer exploring concurrent publication, safe slot reclamation, allocator-managed object lifetime, and reproducible performance analysis.

> **Concurrency contract:** Exactly one thread may call `try_emplace()` / `try_push()` and exactly one other thread may call `try_pop()`. This is **not** an MPSC or MPMC queue. Stop and join both threads before destroying the queue.

## Why This Project Exists

Naive lock-free ring buffers often hide subtle defects: unaligned control fields causing false sharing, incorrect object lifetime in reused storage, missing `std::launder`, overclaimed `noexcept`/exception guarantees, or unfair benchmarks against allocating `std::queue` baselines. This repository treats a bounded SPSC ring (`lfq::SPSCQueue<T, Capacity>`) as a serious C++17 systems-engineering study—with strict ownership contracts, isolated tests, CI sanitizers across Linux and Windows, and audited performance experiments.

## Key Engineering Features

- **Power-of-two fixed storage** with one sentinel slot (`usable capacity = Capacity - 1`) and bitmask wraparound.
- **Zero hot-path allocation**: single `std::allocator<T>` allocation at construction (with `max_size()` overflow check).
- **C++17 object lifetime**: explicit `allocator_traits::construct`, `std::launder`, move-assign, and `allocator_traits::destroy` (supports move-only, non-default-constructible, and over-aligned types).
- **Acquire/release synchronization** for both slot publication (producer → consumer) and slot reclamation (consumer → producer), with relaxed self-index loads.
- **Cache-line separation** (`alignas(64)` whole-cache-line `ProducerState` / `ConsumerState`) and **cached remote indices** to cut cross-core atomic loads on the common path.
- **Bounded mutex-ring baseline** (`lfq::MutexRingQueue<T, Capacity>`) with matching usable capacity and fixed heap storage for fairer benchmarking.
- **Installable CMake package** exporting `lfq::spsc_queue` (tested for both default and custom `CMAKE_INSTALL_INCLUDEDIR`).

## Architecture & Data Flow

```mermaid
flowchart LR
    P["Producer Thread\n(owns head, cached_tail)"] -->|"1. construct T at head\n2. head.store(next, release)"| R["Ring Storage (Capacity = 2^k)\n1 sentinel slot | usable = 2^k - 1"]
    R -->|"3. head.load(acquire)\n4. move + destroy T at tail"| C["Consumer Thread\n(owns tail, cached_head)"]
    C -.->|"5. tail.store(next, release)\n(producer acquire-loads tail when full)"| P
```

## Memory Model, Object Lifetime & Exception Guarantees

- **Publication (producer → consumer):** `head_.store(next_head, memory_order_release)` follows element construction; the consumer's `head_.load(memory_order_acquire)` synchronizes with it so the live object happens-before consumer access.
- **Reclamation (consumer → producer):** `tail_.store(next_tail, memory_order_release)` follows move-assignment and `destroy()`; the producer's `tail_.load(memory_order_acquire)` ensures reuse happens-after destruction.
- **Exception guarantees:**
  - `try_emplace()` / `try_push()`: **strong guarantee** — a throwing constructor leaves indices unchanged and the slot unpublished.
  - `try_pop()`: **basic guarantee** — if output assignment throws, `tail` is not advanced and the slot stays constructed, but a throwing move assignment may have mutated the stored value.
  - `~SPSCQueue()`: requires `std::is_nothrow_destructible_v<T>` and **quiescence** (both threads joined).
- **Progress guarantee:** The index path contains no CAS or retry loops. Hardware lock-freedom of `std::atomic<std::size_t>` is platform-dependent — inspect `is_lock_free()` (which checks only the two index atomics, not user-provided `T` operations).

See [`docs/MEMORY_MODEL.md`](docs/MEMORY_MODEL.md) and [`docs/PROJECT_DEEP_DIVE.md`](docs/PROJECT_DEEP_DIVE.md).

## Quick Start

**Requirements:** C++17 compiler, CMake 3.16+, threads support. Zero third-party dependencies.

### Linux / macOS
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/queue_benchmark --items 5000000 --runs 5
```

### Windows (MSVC / PowerShell)
```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
.\build\Release\queue_benchmark.exe --items 5000000 --runs 5
```

### Install & Consume via CMake
```bash
cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/path/to/install
cmake --install build
```
```cmake
find_package(cpp_lockfree_queue REQUIRED)
target_link_libraries(my_app PRIVATE lfq::spsc_queue)
```

### Optional Experimental Research Targets
Experimental prototypes are **disabled by default** and never installed:
```bash
cmake -S . -B build-experiments -DCMAKE_BUILD_TYPE=Release -DQUEUE_BUILD_EXPERIMENTS=ON
cmake --build build-experiments --parallel
ctest --test-dir build-experiments --output-on-failure
```

## Minimal Example (Bounded Shutdown)

```cpp
#include <atomic>
#include <cstddef>
#include <thread>

#include "spsc_queue.hpp"

int main() {
    lfq::SPSCQueue<std::size_t, 1024> queue;
    std::atomic<bool> done{false};
    constexpr std::size_t kCount = 10000;

    std::thread producer([&] {
        for (std::size_t i = 0; i < kCount; ++i) {
            while (!queue.try_push(i)) {
                std::this_thread::yield();
            }
        }
        done.store(true, std::memory_order_release);
    });

    std::size_t received = 0;
    std::thread consumer([&] {
        std::size_t value = 0;
        while (true) {
            if (queue.try_pop(value)) {
                ++received;
            } else if (done.load(std::memory_order_acquire)) {
                break;
            } else {
                std::this_thread::yield();
            }
        }
    });

    producer.join();
    consumer.join();  // Quiescent before `queue` is destroyed.
    return (received == kCount) ? 0 : 1;
}
```

## Sanitizers

```bash
# AddressSanitizer + UndefinedBehaviorSanitizer (halt_on_error enabled in CMake)
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug \
  -DQUEUE_SANITIZER=address-undefined -DQUEUE_BUILD_BENCHMARKS=OFF
cmake --build build-asan --parallel
ctest --test-dir build-asan --output-on-failure

# ThreadSanitizer (run separately from ASan)
cmake -S . -B build-tsan -DCMAKE_BUILD_TYPE=Debug \
  -DQUEUE_SANITIZER=thread -DQUEUE_BUILD_BENCHMARKS=OFF
cmake --build build-tsan --parallel
ctest --test-dir build-tsan --output-on-failure
```

Sanitizers are dynamic checks, not formal proofs. On WSL2 kernel 6.6, GCC TSan may hit a high-entropy ASLR mapping error unless invoked with `setarch x86_64 -R` (documented in `VALIDATION.md`).

## Verified Research Findings (WSL2 — Not Bare-Metal)

> **Environment:** All numbers below are measured in **WSL2 (Ubuntu 24.04.4 LTS, kernel `6.6.87.2-microsoft-standard-WSL2`, Microsoft Hypervisor)** on an Intel Core Ultra 5 125H host, compiled with **GCC 13.3.0 `-std=c++17 -O3 -DNDEBUG`**. They are **not** native bare-metal Linux or ARM64 results.

### Phase 2 — Production `SPSCQueue` vs `MutexRingQueue` (`std::size_t`, 20M items × 7 runs × 3 invocations, usable cap `65,535`)
- **Throughput (mean of 3 invocation medians, sample SD `n-1`):**
  - Unrestricted: SPSC **536.40 M/s** (SD 82.68) vs Mutex **8.44 M/s** (SD 1.82) — **63.55×**
  - `taskset -c 0,2`: SPSC **540.57 M/s** (SD 39.44) vs Mutex **8.73 M/s** (SD 1.25) — **61.90×**
- **Round-trip latency (NOT one-way; 100k ping-pong iters, usable cap `1,023`):**
  - `taskset -c 0,2` median: SPSC **288–295 ns** vs Mutex **1,424–1,536 ns**; **p99.9**: SPSC **706–931 ns** vs Mutex **41,494–69,007 ns**.

### Phase 5 Closure — Fair Matched-Lifetime Batching (`per-thread` `pthread_setaffinity_np` CPUs `0,2`, 5M items × 5 runs × 3 invocations, usable cap `65,535`)

| Payload | `prod spsc` | `matched B=1` | `matched B=4` | `matched B=16` | `matched B=64` | `B=64 / B=1` | `rel/item` (B=64) |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 8 B | 438.13 M/s | 127.76 M/s | 260.93 M/s | 376.74 M/s | **483.93 M/s** | **3.79×** | `0.0337` |
| 64 B | 19.42 M/s | 15.79 M/s | 21.94 M/s | 29.41 M/s | **35.51 M/s** | **2.25×** | `0.0312` |
| 256 B | 15.08 M/s | 14.09 M/s | 17.27 M/s | 21.99 M/s | **22.22 M/s** | **1.58×** | `0.0313` |

![Fair matched-lifetime comparison (64 B)](reports/performance/phase5-closure-20261220/charts/fair_comparison_64b.svg)

Full audit qualifications (including mutex failed-lock undercounts, `% bs` fix, `std::vector<T> buf(1)` zero-fill regime, and x86-64 disassembly showing zero `mfence`/`lock` instructions) are in [`docs/RESEARCH_INDEX.md`](docs/RESEARCH_INDEX.md) and [`docs/RELEASE_AUDIT.md`](docs/RELEASE_AUDIT.md).

## Repository Layout

```text
include/
  spsc_queue.hpp          Production header-only SPSC ring buffer (lfq::SPSCQueue)
  mutex_queue.hpp         Bounded mutex-ring baseline (lfq::MutexRingQueue)
tests/
  tests.cpp               Unit, lifetime, exception, stress, and MutexRingQueue tests
benchmarks/
  benchmark.cpp           Production throughput & round-trip latency benchmark
  experiments/            Research prototypes (NOT production API; opt-in via CMake)
reports/performance/      Curated Phase 2-5 WSL2 data, charts, disassembly, SHA256SUMS
scripts/                  Reproducible benchmark runners (bash, Linux/WSL2)
cmake/                    CMake package config template
docs/                     Memory model, benchmarking, deep dive, audit, research index
.github/workflows/ci.yml  Linux (GCC/Clang, ASan+UBSan, TSan, Experiments) & Windows MSVC
```

## Limitations

- **Strictly SPSC**; multiple producers or consumers violate the contract (undefined behavior).
- **Bounded capacity**; returns `false` when full instead of allocating or blocking.
- **Quiescent destruction** required (no concurrent operations during `~SPSCQueue()`).
- **64-byte interference constant** is a conservative platform assumption, not universal hardware alignment (e.g., 128-byte lines on Apple Silicon/POWER).
- **Not verified:** native bare-metal Linux timing, `perf` hardware counters, ARM64 / macOS execution, and formal model checking (Relacy / CDSChecker).

## Contributing & License

See [`CONTRIBUTING.md`](CONTRIBUTING.md). Licensed under the **MIT License** ([`LICENSE`](LICENSE)).
