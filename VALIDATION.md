# Validation record

Validation combines:
1. **GitHub Actions CI on merged `main` (`e909e39`, PR #2)** — run `50596357594` (`push` to `main`) — Linux GCC (Debug/Release), Linux Clang (Debug/Release), Linux ASan+UBSan, Linux TSan, and Windows/MSVC (Release).
2. **Prior local container validation (2026-12-20, before PR #2 review commits)** — included below for static-analysis context only; static analyzers were **not** re-run locally on `e909e39` or subsequent commits.

## Hosted CI results (merged PR #2, `e909e39`)

Run `50596357594`: https://github.com/PrasannaMarihalkar/cpp-lockfree-queue/actions/runs/50596357594

| Configuration | Result |
|---|---|
| Linux / GCC (Debug & Release, `-Wall -Wextra -Wpedantic -Werror`) | PASS |
| Linux / Clang (Debug & Release, `-Wall -Wextra -Wpedantic -Werror`) | PASS |
| Linux / AddressSanitizer + UndefinedBehaviorSanitizer | PASS |
| Linux / ThreadSanitizer | PASS |
| Linux / CMake package install (default & custom `CMAKE_INSTALL_INCLUDEDIR`) | PASS |
| Windows / MSVC (Release, `/W4 /permissive-`, tests) | PASS |

## Prior local container static analysis & environment

The following checks were run earlier in a Linux x86_64 container (kernel `6.18.64`, AMD EPYC 7763 64-Core Processor, 5 visible hardware threads, GCC 14.2.0, Clang 17.0.0, CMake 3.31.1, C++17) on the pre-PR snapshot and were **not** re-run locally on HEAD `6fb7e2e`:

| Check | Result (prior snapshot) |
|---|---|
| Clang Static Analyzer | PASS (no diagnostics on test translation unit) |
| GCC `-fanalyzer` | Emits an allocator-ownership leak warning at the helper return path; not suppressed. ASan/UBSan runtime checks, including leak detection, pass. |
| Throughput benchmark, item-sequence validation | PASS for both implementations |
| Round-trip latency token validation | PASS for both implementations |

## Test suite (15 test cases)

The test executable contains 15 test cases:

1. Basic FIFO behavior.
2. Full/empty boundaries and repeated wraparound.
3. Minimum physical capacity (one usable slot).
4. Concurrent 10-million-item ordered stress test.
5. Concurrent capacity-2 stress test.
6. Move-only and non-default-constructible element types.
7. Destruction of queued elements when the queue is destroyed while quiescent.
8. Throwing element construction does not publish a slot.
9. Throwing output assignment does not advance the consumer index.
10. Throwing move assignment after source mutation preserves the basic exception guarantee.
11. Randomized scheduling stress test (seeded `std::mt19937_64` yields).
12. Concurrent non-trivial object lifetime tracking (atomic `alive`, `constructed`, `destroyed`).
13. A full queue rejects an item without invoking its constructor.
14. Oversized allocation request is rejected before allocation.
15. Over-aligned element storage.

## Benchmark snapshot

`benchmark_output.txt` records an illustrative unpinned container run with GCC 14.2 Release, 5,000,000 items, and five measured throughput repetitions. It is **not** a reproducible target-machine performance claim. Container scheduling, available CPU quota, host load, and virtualization can materially change the result. Re-run on the target hardware before citing any performance number.

## Not verified

- macOS or ARM64 execution.
- Formal model checking or a proof of the C++ memory model implementation.
- Production behavior with arbitrary user-defined types or application shutdown policies.
- A benchmark on isolated physical cores.
