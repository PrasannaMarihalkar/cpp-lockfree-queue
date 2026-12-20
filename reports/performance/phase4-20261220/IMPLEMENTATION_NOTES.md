# Phase 4 Implementation Notes — `DirectBatchMutexRingQueue`

- **Source**: `benchmarks/experiments/direct_batch_mutex_queue.hpp`
- **Isolation**: Completely separate from `include/spsc_queue.hpp`, `include/mutex_queue.hpp`, `benchmarks/benchmark.cpp`, and Phase 3 experimental sources.

## Terminology
This implementation is **not zero-copy**. Payloads are still copied directly between caller-owned preallocated buffers and the ring's storage. It eliminates the **intermediate staging refill** performed by Phase 3's `BatchedMutexRingQueue` benchmark worker and replaces element-by-element wraparound indexing with two contiguous `std::copy_n` segments.

## Invariants & Contract
- Fixed power-of-two physical capacity (`Capacity >= 2`); one sentinel slot distinguishes full (`(head_ + 1) & kMask == tail_`) from empty (`head_ == tail_`), yielding usable capacity `Capacity - 1`.
- Heap-allocated once in constructor (`std::unique_ptr<T[]>(Capacity)`); zero allocations in push/pop.
- Requires `std::is_trivially_copyable_v<T>`, `std::is_nothrow_default_constructible_v<T>`, and `std::is_nothrow_copy_assignable_v<T>` so both batch operations are `noexcept` and cannot leave `head_` / `tail_` inconsistent.
- Exactly one `std::lock_guard<std::mutex>` acquisition per `try_push_batch` / `try_pop_batch` call.
- Partial-batch semantics: returns the exact number of elements transferred (`0` if empty/full, null pointer, or zero requested count).

## Two-Segment Contiguous Wraparound
```cpp
const std::size_t first = std::min(n, Capacity - head_);
std::copy_n(source, first, slots_.get() + head_);
const std::size_t second = n - first;
if (second > 0) {
    std::copy_n(source + first, second, slots_.get());
}
head_ = (head_ + n) & kMask;
```
Handles contiguous region 1 (`second == 0`), contiguous region 2 after wraparound (`head_ < tail_`), and split batches crossing `Capacity` (`second > 0`). Symmetrical logic is used in `try_pop_batch`.
