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

## Remaining external validation

- Wait for the hosted Windows/MSVC CI job after the branch is pushed.
- Run on ARM64 and macOS if those platforms are part of the intended support matrix.
- Review the final Git diff before merging; this package has not been pushed to the remote repository.
