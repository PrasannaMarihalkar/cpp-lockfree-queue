# Validation record

Validation performed in the ChatGPT working container on 2026-12-20. This is local validation of the prepared tree; it is not a GitHub Actions run and does not establish correctness on every compiler or CPU.

## Environment

- OS/kernel: Linux x86_64, kernel `6.18.64`
- CPU model exposed by the host: AMD EPYC 7763 64-Core Processor
- Hardware threads visible to the container: 5
- GCC: 14.2.0
- Clang: 17.0.0
- CMake: 3.31.1
- Language mode: C++17

## Checks

| Configuration | Result |
|---|---|
| GCC 14.2 Release build, warnings as errors | PASS |
| Clang 17 Release build, warnings as errors | PASS |
| CTest functional suite | PASS |
| AddressSanitizer + UndefinedBehaviorSanitizer | PASS |
| ThreadSanitizer | PASS |
| Clang Static Analyzer | PASS (no diagnostics on test translation unit) |
| GCC `-fanalyzer` | Emits an allocator-ownership leak warning at the helper return path; not suppressed. ASan/UBSan runtime checks, including leak detection, pass. |
| Throughput benchmark, item-sequence validation | PASS for both implementations |
| Round-trip latency token validation | PASS for both implementations |

The test executable contains 12 test cases:

1. Basic FIFO behavior.
2. Full/empty boundaries and repeated wraparound.
3. Minimum physical capacity (one usable slot).
4. Concurrent 10-million-item ordered stress test.
5. Concurrent capacity-2 stress test.
6. Move-only and non-default-constructible element types.
7. Destruction of queued elements when the queue is destroyed while quiescent.
8. Throwing element construction does not publish a slot.
9. Throwing output assignment does not advance the consumer index.
10. A full queue rejects an item without invoking its constructor.
11. Oversized allocation request is rejected before allocation.
12. Over-aligned element storage.

## Benchmark snapshot

`benchmark_output.txt` records a local unpinned container run with GCC 14.2 Release, 5,000,000 items, and five measured throughput repetitions. It is included as a reproducibility example only. Container scheduling, available CPU quota, host load, and virtualization can materially change the result. Re-run on the target hardware before citing a performance number.

## Not verified here

- MSVC/Windows CI job execution.
- macOS or ARM64 execution.
- Formal model checking or a proof of the C++ memory model implementation.
- Production behavior with arbitrary user-defined types or application shutdown policies.
- A benchmark on isolated physical cores.
