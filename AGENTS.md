# AGENTS.md — cpp-lockfree-queue

Guidance for AI coding agents working in this repository.

## Overview
- Header-only C++17 bounded Single-Producer Single-Consumer (SPSC) ring buffer (`lfq::SPSCQueue<T, Capacity>`).
- Companion bounded mutex-protected ring buffer (`lfq::MutexRingQueue<T, Capacity>`) for fair benchmark comparison.

## Directory Responsibilities
- `include/spsc_queue.hpp` — Core SPSC ring buffer implementation and API contract.
- `include/mutex_queue.hpp` — Bounded mutex-protected ring buffer baseline.
- `tests/tests.cpp` — Automated unit, lifetime, exception, and concurrent stress tests.
- `benchmarks/benchmark.cpp` — Throughput and round-trip latency benchmark suite.
- `docs/` — Memory model proof (`MEMORY_MODEL.md`) and benchmark methodology (`BENCHMARKING.md`).
- `.github/workflows/ci.yml` — Linux (GCC/Clang Debug/Release, ASan+UBSan, TSan) and Windows (MSVC) CI matrix.

## Build, Test, and Sanitizer Commands
```bash
# Release build and tests
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure

# ASan + UBSan (Linux / GCC or Clang)
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DQUEUE_SANITIZER=address-undefined -DQUEUE_BUILD_BENCHMARKS=OFF
cmake --build build-asan --parallel
ctest --test-dir build-asan --output-on-failure

# ThreadSanitizer (Linux / GCC or Clang)
cmake -S . -B build-tsan -DCMAKE_BUILD_TYPE=Debug -DQUEUE_SANITIZER=thread -DQUEUE_BUILD_BENCHMARKS=OFF
cmake --build build-tsan --parallel
ctest --test-dir build-tsan --output-on-failure

# Benchmarks
./build/queue_benchmark
```

## Concurrency Invariants (Do Not Violate)
1. **Strict SPSC contract**: Exactly one thread may call `try_emplace()`/`try_push()`, and at most one other thread may call `try_pop()`. Do not claim MPMC or MPSC safety.
2. **Acquire/release pairing**: Producer publishes `head` with `memory_order_release` after object construction; consumer loads `head` with `memory_order_acquire` before reading the slot. Consumer publishes `tail` with `memory_order_release` after slot destruction; producer loads `tail` with `memory_order_acquire` before reusing the slot.
3. **Object lifetime**: Use `std::allocator_traits` for construct/destroy and `std::launder` when accessing placement-newed slots.
4. **No weakening of tests or warnings**: Never suppress `-Wall -Wextra -Wpedantic -Werror` or `/W4 /permissive-`, and never replace acquire/release with relaxed solely for benchmark numbers.
5. **No fabricated results**: Report only measurements reproduced in the current environment or verified CI runs.
