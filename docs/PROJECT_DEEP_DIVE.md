# Project Deep Dive — `lfq::SPSCQueue<T, Capacity>`

## Design Decisions & Trade-Offs

### 1. Why Single-Producer / Single-Consumer?
General MPMC queues require CAS retry loops (`compare_exchange_weak`) and ABA/reclamation schemes (sequence numbers, hazard pointers, or epoch reclamation). Restricting ownership to **one producer and one consumer** eliminates multi-writer contention completely: `head` has one writer, `tail` has one writer.

### 2. Power-of-Two Capacity & Sentinel Slot
- Physical capacity `Capacity` is enforced `>= 2` and power-of-two via `static_assert`.
- Usable capacity is `Capacity - 1`. One sentinel slot distinguishes empty (`head == tail`) from full (`increment(head) == tail`) without an extra shared count atomic.
- Wraparound uses `(index + 1) & (Capacity - 1)` instead of integer division/modulo.

### 3. Cache-Line Separation & Cached Remote Indices
- `ProducerState` (`head`, `cached_tail`) and `ConsumerState` (`tail`, `cached_head`) are separate `alignas(64)` structs rounded to whole 64-byte multiples (`static_assert`).
- Each endpoint caches its last-observed peer index in non-atomic thread-local metadata. On the common path (neither full nor empty), neither thread issues a cross-core acquire load.
- *Caveat:* `64` bytes is a conservative tuning assumption for common x86-64 CPUs, not universal hardware alignment (e.g., 128-byte lines on Apple Silicon/POWER).

### 4. Object Lifetime & Exception Safety
- Raw storage is allocated once using `std::allocator<T>` with an explicit `Capacity > max_size()` check (`std::bad_array_new_length`).
- Elements are constructed via `allocator_traits::construct` and accessed/destroyed via `std::launder` + `allocator_traits::destroy` (safe for non-default-constructible, move-only, and over-aligned types).
- `try_emplace()`/`try_push()` provide the **strong** exception guarantee; `try_pop()` provides the **basic** guarantee (if output move-assignment throws, `tail` is not advanced and the slot stays live, though the moved-from value may be mutated).

### 5. What the Phase 2–5 Research Story Uncovered
1. **Confounder detection**: Original Phase 5 appeared to show `64 B batched_spsc B=1` (`151.92 M/s`) beating `lfq::SPSCQueue` (`53.68 M/s`) by `2.83×`. Auditing revealed asymmetric payload preparation (cyclic prebuilt buffer vs fresh `T(i)`), storage-lifetime mismatch, and a runtime `% bs` modulo in the consumer loop.
2. **Matched-lifetime controlled experiment (WSL2)**: Once object lifetime, payload generation, validation, and capacity were controlled, `MatchedLifetimeBatchedSPSCQueue` scaled monotonically from `B=1 → B=64` on every payload (`3.79×` at 8 B, `2.25×` at 64 B, `1.58×` at 256 B) while cutting `cons_refreshes` by `85×` (8 B) and `4.2–4.5×` (64/256 B).
3. **x86-64 disassembly check**: Confirmed zero `mfence`/`lfence`/`lock` instructions; `acquire`/`release` lower to plain `mov` under x86-64 TSO; 64 B copies auto-vectorize to 4× `movdqu`/`movups`; `matched B=1` trails `prod spsc` because of null/zero guards and two-segment loop setup.
