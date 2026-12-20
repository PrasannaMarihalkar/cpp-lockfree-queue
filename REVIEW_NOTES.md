# Review Notes

## Production Hardening History
- **PR #2 (`e909e39`, CI `50596357594`)**: Replaced raw `operator new[]` / aligned delete with `std::allocator<T>` + `max_size()` check + `std::launder`, added `try_emplace`, whole-cache-line `ProducerState`/`ConsumerState` separation, explicit basic exception guarantee docs, 15 unit/stress tests, bounded `MutexRingQueue` baseline, modernized CMake package export, and Linux/Windows CI matrix.
- **PR #3 (`bc5b12a`, CI `50598167931`)**: Moved `MutexRingQueue` slot storage to heap-allocated `std::unique_ptr<std::optional<T>[]>` (preventing >1 MiB stack usage at `Capacity = 65536`), enabled Windows/MSVC benchmark build and PowerShell smoke test.
- **Release preparation (`publication/portfolio-ready`)**: Synthesized four-reviewer audit (`docs/RELEASE_AUDIT.md`), added `QUEUE_BUILD_EXPERIMENTS` (default `OFF`), added `lfq::spsc_queue` ALIAS and `ARCH_INDEPENDENT` package version, added `MutexRingQueue` unit/concurrent tests, hardened `static_assert`s and `size_approx()` load order, enabled `UBSAN_OPTIONS=halt_on_error=1` in CI, fixed experimental benchmark bugs (`noexcept` on mutex lock, `std::addressof`, pin-error race, `% bs` wrap counter, CLI/CSV validation), redacted local paths/hostnames from research artifacts, and added complete engineering/research documentation.

## Deliberate Non-Goals
- No MPSC or MPMC variant was added to the production API.
- No formal verification claim is made.
- WSL2 benchmark numbers are explicitly labelled virtualized and not generalized to bare-metal or ARM64 hardware.

## Remaining External Validation
- Native bare-metal x86-64 Linux with `perf` hardware counters.
- ARM64 and macOS runtime validation.
- Formal model checking (Relacy / CDSChecker).
- Remote CI execution on `publication/portfolio-ready` once pushed.
