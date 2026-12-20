# Memory Model — `MatchedLifetimeBatchedSPSCQueue<T, Capacity>`

- **File**: `benchmarks/experiments/batched_spsc_matched_queue.hpp`
- **Scope**: Experimental only; matches `include/spsc_queue.hpp` object-lifetime rules.

## Ownership & Layout
- `ProducerState` (`alignas(64)`, whole cache-line multiple): `std::atomic<std::size_t> head{0}` (producer writes, consumer acquire-loads) + non-atomic `std::size_t cached_tail{0}`.
- `ConsumerState` (`alignas(64)`, whole cache-line multiple): `std::atomic<std::size_t> tail{0}` (consumer writes, producer acquire-loads) + non-atomic `std::size_t cached_head{0}`.

## Happens-Before Edges
- **Publication (`try_push_batch`)**:
  1. `head = producer_.head.load(relaxed)`.
  2. Refresh `cached_tail = consumer_.tail.load(acquire)` only if cached free space `< requested_count`.
  3. Construct `n = min(requested_count, free_slots)` elements in uninitialized storage via `AllocatorTraits::construct` (up to two contiguous segments across wraparound). If `n == 0`, return `0` with no store.
  4. Single `producer_.head.store((head + n) & kMask, release)` publishes the entire committed prefix atomically. A consumer observing that `head'` via `acquire` cannot observe any unconstructed slot.
- **Reclamation (`try_pop_batch`)**:
  1. `tail = consumer_.tail.load(relaxed)`.
  2. Refresh `cached_head = producer_.head.load(acquire)` only if cached available `< maximum_count`.
  3. For all `n = min(maximum_count, available)` slots: `std::launder`, move-assign to caller destination, `AllocatorTraits::destroy`. If `n == 0`, return `0` with no store.
  4. Single `consumer_.tail.store((tail + n) & kMask, release)` reclaims the entire consumed prefix only after all moves and destructions finish.

## Teardown & Progress
- Destructor requires quiescence (both threads stopped/joined) and destroys all live slots in `[tail, head)`.
- No CAS/retry loops; `is_lock_free()` checks only the two index atomics.
- Formal model checking (Relacy / CDSChecker): **PENDING (not executed)**.
