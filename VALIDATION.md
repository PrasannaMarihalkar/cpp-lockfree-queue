# Validation Record

Last updated: 2026-12-20

## Verified Hosted CI on `main` (`bc5b12a`, PR #3 merged)

Run [`50598167931`](https://github.com/PrasannaMarihalkar/cpp-lockfree-queue/actions/runs/50598167931) — **7 / 7 jobs PASS**:

| Job | Result |
|---|---|
| Linux / GCC (Debug & Release, `-Wall -Wextra -Wpedantic -Werror`) | PASS |
| Linux / GCC Release — CMake package install (default & custom `CMAKE_INSTALL_INCLUDEDIR`) | PASS |
| Linux / GCC Release — `queue_benchmark` CLI bounds validation | PASS |
| Linux / Clang (Debug & Release, `-Wall -Wextra -Wpedantic -Werror`) | PASS |
| Linux / AddressSanitizer + UndefinedBehaviorSanitizer | PASS |
| Linux / ThreadSanitizer | PASS |
| Windows / MSVC (Release, `/W4 /permissive-`, tests + benchmark build & smoke test) | PASS |

*(Previous PR #2 merge `e909e39` passed CI run [`50596357594`](https://github.com/PrasannaMarihalkar/cpp-lockfree-queue/actions/runs/50596357594).)*

## Prior Local Container Static Analysis (Pre-PR #2 Snapshot)

Run earlier in an unpinned Linux x86_64 container (AMD EPYC 7763, 5 threads, GCC 14.2.0, Clang 17.0.0, CMake 3.31.1); **not** re-run locally on `bc5b12a`:
- Clang Static Analyzer: PASS (no diagnostics on test translation unit).
- GCC `-fanalyzer`: emitted an allocator-ownership leak warning at helper return path (not suppressed; runtime ASan/LSan checks pass).

## Production Test Suite (`tests/tests.cpp` — 16 test cases)

1. Basic FIFO behavior.
2. Full/empty boundaries and repeated wraparound.
3. Minimum physical capacity (`Capacity = 2`, one usable slot).
4. Concurrent 10-million-item ordered stress test.
5. Concurrent capacity-2 stress test.
6. Move-only and non-default-constructible element types.
7. Destruction of queued elements when destroyed while quiescent.
8. Throwing element construction does not publish a slot.
9. Throwing output assignment does not advance the consumer index.
10. Throwing move assignment after source mutation preserves basic guarantee.
11. Randomized scheduling stress test (seeded `std::mt19937_64` yields).
12. Concurrent non-trivial object lifetime tracking (atomic `alive`/`constructed`/`destroyed`).
13. Full queue rejects an item without invoking its constructor.
14. Oversized allocation request is rejected before allocation.
15. Over-aligned element storage (`alignas(128)`).
16. `MutexRingQueue` basics, wraparound, move-only, throwing ctor, destructor drain, and concurrent FIFO *(added in release preparation)*.

## Local Release-Prep Validation (WSL2 Ubuntu 24.04.4, GCC 13.3.0)

See `docs/RELEASE_AUDIT.md` and `reports/performance/README.md` for Phase 2–5 WSL2 results, ASan+UBSan, and TSan (`setarch x86_64 -R`; default-ASLR WSL2 kernel 6.6 exits `66` with `FATAL: ThreadSanitizer: unexpected memory mapping`). Note: `cmake`, `clang++`, and `perf` are not installed in the local WSL2 environment; CMake, Clang, and MSVC validation for the new release-prep commit runs on GitHub Actions CI after push.

## Not Verified

- Native bare-metal Linux benchmark timings and `perf` hardware counters.
- macOS or ARM64 execution / AArch64 assembly.
- Formal model checking (Relacy / CDSChecker) or mechanized memory-model proof.
- Production behavior with arbitrary user-defined types or isolated physical cores.
