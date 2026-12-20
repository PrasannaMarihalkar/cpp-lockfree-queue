# C++17 Bounded SPSC Ring Buffer

[![CI](https://github.com/PrasannaMarihalkar/cpp-lockfree-queue/actions/workflows/ci.yml/badge.svg)](https://github.com/PrasannaMarihalkar/cpp-lockfree-queue/actions/workflows/ci.yml)

A header-only, bounded single-producer/single-consumer (SPSC) ring buffer implemented in C++17. The repository focuses on the details that make concurrent data structures difficult: publication and reclamation ordering, object lifetime in preallocated storage, cache-line separation, stress testing, and repeatable benchmarking.

> **Concurrency contract:** exactly one thread may call `try_emplace()` / `try_push()` and exactly one other thread may call `try_pop()`. This is not an MPSC or MPMC queue. Stop and join both threads before destroying the queue.

## Highlights

- Fixed physical capacity with one sentinel slot (`usable capacity = Capacity - 1`).
- Power-of-two capacity and mask-based index wraparound.
- One allocation during construction; no queue-owned allocation on push/pop.
- C++17 allocator-managed storage and explicit construction/destruction of live elements.
- Acquire/release synchronization for publishing elements and reclaiming slots.
- Producer-owned and consumer-owned state placed in separate aligned blocks.
- Cached remote indices to reduce cross-core atomic loads.
- Move-only and non-default-constructible element support.
- Unit/stress tests, ASan/UBSan and TSan configurations, and a bounded mutex-ring comparison.

## Repository layout

```text
include/spsc_queue.hpp       Header-only SPSC queue
include/mutex_queue.hpp      Bounded mutex-protected ring baseline
tests/tests.cpp              Correctness, lifetime, exception, and stress tests
benchmarks/benchmark.cpp     Throughput and round-trip latency benchmark
docs/MEMORY_MODEL.md         Concurrency contract and memory-order explanation
docs/BENCHMARKING.md         Benchmark methodology and interpretation
.github/workflows/ci.yml     GCC, Clang, MSVC, ASan/UBSan, and TSan CI
CMakeLists.txt               CMake build and sanitizer options
```

## Requirements

- A C++17-capable compiler and standard library. The local validation matrix is recorded in [`VALIDATION.md`](VALIDATION.md).
- CMake 3.16 or newer.
- Threads support.

No third-party libraries are required.

## Build and test

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Run the benchmark:

```bash
./build/queue_benchmark
./build/queue_benchmark --items 20000000 --runs 7
```

The default benchmark uses 5,000,000 items and 5 measured throughput repetitions, preceded by a discarded warm-up. Use a Release build for performance measurements.

## Sanitizers

AddressSanitizer + UndefinedBehaviorSanitizer:

```bash
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug \
  -DQUEUE_SANITIZER=address-undefined -DQUEUE_BUILD_BENCHMARKS=OFF
cmake --build build-asan --parallel
ctest --test-dir build-asan --output-on-failure
```

ThreadSanitizer (run separately from ASan):

```bash
cmake -S . -B build-tsan -DCMAKE_BUILD_TYPE=Debug \
  -DQUEUE_SANITIZER=thread -DQUEUE_BUILD_BENCHMARKS=OFF
cmake --build build-tsan --parallel
ctest --test-dir build-tsan --output-on-failure
```

Sanitizers are dynamic analysis tools, not proofs of correctness. In particular, a clean TSan run does not establish the absence of every possible concurrency bug.

## Minimal example

```cpp
#include <cstddef>
#include <iostream>
#include <thread>

#include "spsc_queue.hpp"

int main() {
    lfq::SPSCQueue<std::size_t, 1024> queue;

    std::thread producer([&] {
        for (std::size_t i = 0; i < 1000; ++i) {
            while (!queue.try_push(i)) {
                // Apply backpressure or choose an application-specific policy.
            }
        }
    });

    std::thread consumer([&] {
        std::size_t value = 0;
        std::size_t received = 0;
        while (received < 1000) {
            if (queue.try_pop(value)) {
                ++received;
            }
        }
    });

    producer.join();
    consumer.join();
}
```

The example joins both threads before `queue` is destroyed. Production systems should make their backpressure, shutdown, and error-propagation policies explicit rather than silently spinning forever.

## API and guarantees

| API | Behavior |
|---|---|
| `try_emplace(args...)` | Constructs at the write slot; returns `false` if full. A constructor exception is propagated without publishing the slot. |
| `try_push(value)` | Forwarding convenience wrapper around `try_emplace`. |
| `try_pop(out)` | Moves the front element into an existing output object; returns `false` if empty. |
| `capacity()` | Usable capacity (`Capacity - 1`). |
| `physical_capacity()` | Number of allocated slots (`Capacity`). |
| `size_approx()` | Concurrently sampled hint only; never use it to decide whether push/pop succeeds. |
| `is_lock_free()` | Reports whether both index atomics are lock-free on this platform. |

`try_pop()` provides only the basic exception guarantee for a throwing output assignment: the queue does not advance its read index or destroy the slot, but a throwing move assignment may have modified the stored value. For latency-sensitive use, prefer an element type with non-throwing move assignment.

The queue's bounded index algorithm does not contain an internal retry loop. The actual lock-free property of the atomic operations is implementation-dependent, and user-provided element operations are outside the queue's progress guarantee. See [the memory-model notes](docs/MEMORY_MODEL.md).

## Benchmark interpretation

The benchmark compares two bounded ring buffers with the same usable capacity and allocation model: the atomic SPSC queue and a mutex-protected ring. It verifies FIFO sequence values during the throughput run. Latency is a ping-pong round trip (producer -> responder -> producer), **not** one-way queue latency.

Benchmark numbers depend on CPU model, operating system, scheduler behavior, compiler, build flags, power management, and CPU affinity. Run several times on the target machine and preserve the full environment details. On Linux, optional CPU pinning can be applied externally, for example:

```bash
taskset -c 2,4 ./build/queue_benchmark --items 20000000 --runs 7
```

Choose two appropriate physical cores where possible; do not assume CPU IDs 2 and 4 are suitable on every machine. See [benchmark methodology](docs/BENCHMARKING.md).

See [`VALIDATION.md`](VALIDATION.md) for the verified CI matrix (Linux GCC/Clang Debug & Release, ASan+UBSan, TSan, and Windows/MSVC Release on merged PR #2 `e909e39`, CI run `50596357594`) and prior local container static-analysis notes. macOS, ARM64, and formal verification remain unverified.

## Scope and limitations

- Strictly SPSC; using multiple producers or multiple consumers violates the contract.
- Bounded; `try_push` reports full instead of allocating or blocking.
- `try_pop` requires an existing assignable output object.
- Destruction requires quiescence: no thread may be executing a queue operation.
- The 64-byte interference-size constant is a conservative tuning assumption, not a universal hardware guarantee.
- No fairness or scheduler-progress guarantee is made for application threads.

## License

MIT. See [LICENSE](LICENSE).
