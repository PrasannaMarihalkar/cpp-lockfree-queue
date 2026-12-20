# Phase 5 Closure — Fairness Audit

## Asymmetries in Original Phase 5 Comparison
1. **Storage / lifetime**: Production `lfq::SPSCQueue` uses `std::allocator<T>` uninitialized storage with explicit `construct` / `std::launder` / `destroy`. Original experimental `phase5::BatchedSPSCQueue` used `std::unique_ptr<T[]>` default-constructed once and overwritten via `std::copy_n`.
2. **Input preparation**: Original `spsc` constructed a fresh `T(i)` on each loop iteration inside the timed loop; original `batched_spsc` read from a pre-populated cyclic caller buffer `buf[(sent + pushed) % bs]`.
3. **Copy path**: Original `batched_spsc` invoked `std::copy_n` even at `B=1`, confounding copy mechanism with batching.

## Controls Enforced in `phase5_fair_benchmark.cpp`
- **Matched object lifetime**: `MatchedLifetimeBatchedSPSCQueue<T, 65536>` uses `std::allocator<T>`, `AllocatorTraits::construct`, `std::launder`, and `AllocatorTraits::destroy` identically to `lfq::SPSCQueue`.
- **Identical producer preparation**: Both `run_fair_single` and `run_fair_batch` refill a preallocated `std::vector<T> buf(bs)` via `buf[i] = T(sent + i)` inside the timed loop before pushing.
- **Identical consumer validation**: Both assign into a preallocated `std::vector<T> buf(bs)` and validate `buf[i].sequence() == recvd + i` for every single item.
- **Matched capacity**: Physical `65,536`, usable `65,535` across every implementation.
- **Remaining unavoidable difference**: At `B=1`, `spsc` takes `try_push(const T&)` / `try_pop(T&)`, whereas `matched_spsc` enters `try_push_batch(const T*, 1)` / `try_pop_batch(T*, 1)` with a 1-element loop and null/zero-count guard. This is explicitly isolated by the **matched `B=1` control experiment**.
