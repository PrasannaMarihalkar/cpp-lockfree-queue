# Resume Project Entries (Verified Evidence Only)

*(Reviewer note: consider keeping this file local/private rather than on the public default branch if preferred for portfolio presentation.)*

## Version A — Software Development Engineer (SDE)
**Bounded SPSC Ring Buffer** | *C++17, Atomics, CMake, GitHub Actions*
- Implemented a header-only C++17 bounded single-producer/single-consumer (SPSC) ring buffer using acquire/release atomics, power-of-two masking, and `std::allocator`-managed object lifetime (`construct`, `std::launder`, `destroy`).
- Added 16 unit, lifetime, exception-safety, randomized-scheduling, and concurrent stress tests covering `Capacity=2` wraparound, move-only/over-aligned types, throwing construction/assignment, and `MutexRingQueue` parity.
- Automated multi-platform CI across Linux (GCC/Clang Debug & Release, ASan+UBSan with `halt_on_error=1`, TSan) and Windows (MSVC Release + benchmark smoke test) with an installable CMake package (`lfq::spsc_queue`).

## Version B — C++ Systems / Low-Latency Engineer
**C++17 Bounded SPSC Ring Buffer & Concurrency Performance Study** | *C++17, x86-64, Linux, Atomics*
- Engineered a cache-line-separated (`alignas(64)`) bounded SPSC ring buffer with cached remote indices, acquire/release publication & reclamation ordering, zero hot-path allocations, and documented strong/basic exception guarantees.
- Built a controlled WSL2 benchmarking suite comparing `lfq::SPSCQueue` vs a bounded mutex ring (`540.57 M/s` vs `8.73 M/s`, `61.90×` mean-of-medians at 8 B; `288–295 ns` vs `1.42–1.54 µs` median round-trip latency, `706–931 ns` vs `41–69 µs` p99.9, `taskset -c 0,2`).
- Identified and eliminated storage-lifetime and payload-preparation confounders via a matched-lifetime batched SPSC prototype (`B=1 → B=64`: `3.79×` at 8 B, `2.25×` at 64 B, `1.58×` at 256 B; `cons_refreshes` down up to `85×`) and verified x86-64 lowering (zero `mfence`/`lock`, SSE vectorization at 64 B).
