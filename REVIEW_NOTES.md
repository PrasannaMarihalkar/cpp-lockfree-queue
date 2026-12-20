# Review notes for the hardening revision

## Changes made

- Replaced direct `operator new[]` / aligned delete pairing with `std::allocator<T>` allocation and allocator-traits construction/destruction.
- Added an allocator maximum-size check before requesting storage.
- Separated all producer-owned and consumer-owned queue metadata into distinct aligned state blocks. The 64-byte interference size remains an explicit platform-tuning assumption.
- Kept the acquire/release pairs for both slot publication and slot reclamation, and documented each direction.
- Added `try_emplace()` and retained forwarding `try_push()`.
- Documented throwing-constructor and throwing-output-assignment behavior instead of implying a stronger exception guarantee than the API can provide.
- Added explicit requirements for non-throwing element destruction and quiescent queue destruction.
- Added a bounded mutex ring baseline so both benchmark implementations have matching physical/usable capacity and fixed storage behavior.
- Added sequence validation, start gates, warm-up, repeated throughput measurements, median/mean reporting, round-trip latency percentiles, and environment output.
- Added GCC/Clang/MSVC CI jobs, separate ASan+UBSan and TSan jobs, and Dependabot updates for GitHub Actions.
- Expanded tests to cover small-capacity wraparound, concurrent stress, move-only/non-default-constructible types, throwing construction/assignment, overflow rejection, full-queue behavior, and over-aligned types.

## Deliberate non-goals in this revision

- No MPSC or MPMC variant was added. Those have different algorithms and progress guarantees and should be designed and verified as separate data structures, not added by weakening the SPSC ownership contract.
- No claim of formal verification is made.
- Benchmark results are environment-specific and must be rerun on target hardware before being quoted as performance claims.

## Post-merge status and remaining external validation

- PR #2 was merged into `main` at `e909e39` (post-merge CI run `50596357594` passed across Linux GCC/Clang Debug & Release, ASan+UBSan, TSan, and Windows/MSVC Release).
- `MutexRingQueue` storage was moved from an embedded `std::optional<T> slots_[Capacity]` array to a heap-allocated `std::unique_ptr<std::optional<T>[]>` (single allocation at construction, zero per-operation allocation) to avoid large stack footprints when benchmarking large capacities on Windows.
- Windows/MSVC benchmark build and smoke test are now enabled in CI.
- Run on ARM64 and macOS if those platforms are part of the intended support matrix.
- Formal verification / model checking has not been performed.
