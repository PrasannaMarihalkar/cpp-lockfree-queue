# Memory Model — Experimental `BatchedSPSCQueue<T, Capacity>`

- **File**: `benchmarks/experiments/batched_spsc_queue.hpp`
- **Scope**: Experimental only (production `include/spsc_queue.hpp` is unchanged).

## 1. Ownership & Cache-Line Separation
- `ProducerState` (`alignas(64)`, size rounded to multiple of 64 B): owns `std::atomic<std::size_t> head{0}` (sole writer: producer) and non-atomic `std::size_t cached_tail{0}`.
- `ConsumerState` (`alignas(64)`, size rounded to multiple of 64 B): owns `std::atomic<std::size_t> tail{0}` (sole writer: consumer) and non-atomic `std::size_t cached_head{0}`.

## 2. Publication Edge (Producer → Consumer)
1. Producer reads its own `head` with `memory_order_relaxed` (sole writer).
2. Computes free capacity against `producer_.cached_tail`. Only if `free_slots < requested_count` does it refresh `cached_tail` from `consumer_.tail.load(memory_order_acquire)`.
3. Selects `n = min(requested_count, free_slots)`. If `n == 0`, returns `0` with **no** store.
4. Copies all `n` elements into `[head, head + n) mod Capacity` via at most two contiguous `std::copy_n` calls.
5. Publishes `(head + n) & kMask` via **one** `memory_order_release` store to `producer_.head`.

**Batch atomicity**: Because `head` advances only once after all `n` writes complete, a consumer observing `head'` via `memory_order_acquire` synchronizes-with step 5. Every write in step 4 sequenced-before the release **happens-before** every read sequenced-after the acquire. The consumer can never observe a partially published batch.

## 3. Reclamation Edge (Consumer → Producer)
1. Consumer reads its own `tail` with `memory_order_relaxed` (sole writer).
2. Computes available count against `consumer_.cached_head`. Only if `available < maximum_count` does it refresh `cached_head` from `producer_.head.load(memory_order_acquire)`.
3. Selects `n = min(maximum_count, available)`. If `n == 0`, returns `0` with **no** store.
4. Copies all `n` elements out of `[tail, tail + n) mod Capacity` via at most two contiguous `std::copy_n` calls.
5. Reclaims all `n` slots via **one** `memory_order_release` store to `consumer_.tail`.

Every consumer read in step 4 sequenced-before the release **happens-before** any future producer overwrite after the producer's matching `acquire` load of `consumer_.tail`.

## 4. Object Lifetime & Progress Guarantees
- Slots are default-constructed once at queue construction (`std::unique_ptr<T[]>(Capacity)`). Requiring `std::is_trivially_copyable_v<T>`, `std::is_nothrow_default_constructible_v<T>`, and `std::is_nothrow_copy_assignable_v<T>` guarantees `std::copy_n` overwrite is well-defined and `noexcept`.
- Queue destruction requires quiescence (both threads joined).
- The algorithm contains no CAS or retry loops, but hardware lock-freedom depends on `std::atomic<std::size_t>` (`is_lock_free()`).

## 5. Model-Checking Plan (NOT Executed)
A formal model check has **not** been run in this environment. When Relacy or CDSChecker is available, model:
- `Capacity = 2` and `Capacity = 4` with `requested_count ∈ {1, 2, 3}` covering wraparound, partial pushes, and split batches.
- Assert no slot is read before its batch's `head.store(..., release)` and no slot is overwritten before its batch's `tail.store(..., release)`.
- Assert strict FIFO ordering across all interleavings.
