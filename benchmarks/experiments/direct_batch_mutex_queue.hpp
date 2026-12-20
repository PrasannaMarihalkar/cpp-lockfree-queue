#pragma once

#include <algorithm>
#include <cstddef>
#include <memory>
#include <mutex>
#include <type_traits>

namespace phase4 {

// Experimental bounded mutex-protected ring buffer with direct two-segment
// contiguous batch transfer (no intermediate staging buffer).
// Thread safety: MPMC-safe via mutex_ (not lock-free).
//
// Terminology: this is NOT zero-copy; payloads are copied directly between the
// caller-owned source/destination buffer and the ring's preallocated storage.
//
// Guarantees:
//   * Fixed physical capacity `Capacity` (power of two >= 2); one sentinel
//     slot distinguishes full from empty, so usable capacity is `Capacity - 1`.
//   * Single heap allocation in the constructor; zero allocations in push/pop.
//   * Exactly one `std::mutex` lock acquisition per try_push_batch /
//     try_pop_batch call.
//   * Partial batches are supported and returned as the exact count transferred.
//   * Split batches crossing the physical end of the ring are copied as two
//     contiguous segments with `std::copy_n`.
//   * Element transfer itself is noexcept (requires trivially copyable, nothrow
//     default/copy-assignable T); mutex locking may throw std::system_error.
template <typename T, std::size_t Capacity>
class DirectBatchMutexRingQueue {
    static_assert(Capacity >= 2, "Capacity must be at least 2");
    static_assert((Capacity & (Capacity - 1)) == 0,
                  "Capacity must be a power of two");
    static_assert(std::is_trivially_copyable_v<T>,
                  "DirectBatchMutexRingQueue requires trivially copyable T");
    static_assert(std::is_nothrow_default_constructible_v<T>,
                  "DirectBatchMutexRingQueue requires nothrow default-constructible T");
    static_assert(std::is_nothrow_copy_assignable_v<T>,
                  "DirectBatchMutexRingQueue requires nothrow copy-assignable T");

public:
    DirectBatchMutexRingQueue() : slots_(std::make_unique<T[]>(Capacity)) {}

    DirectBatchMutexRingQueue(const DirectBatchMutexRingQueue&) = delete;
    DirectBatchMutexRingQueue& operator=(const DirectBatchMutexRingQueue&) = delete;
    DirectBatchMutexRingQueue(DirectBatchMutexRingQueue&&) = delete;
    DirectBatchMutexRingQueue& operator=(DirectBatchMutexRingQueue&&) = delete;

    static constexpr std::size_t physical_capacity() noexcept { return Capacity; }
    static constexpr std::size_t capacity() noexcept { return Capacity - 1; }

    // Transfers up to `requested_count` items directly from `source` into the
    // ring under a single mutex acquisition. Returns items actually pushed.
    std::size_t try_push_batch(const T* source,
                               std::size_t requested_count) {
        if (source == nullptr || requested_count == 0) {
            return 0;
        }
        std::lock_guard<std::mutex> lock(mutex_);
        const std::size_t used = (head_ - tail_) & kMask;
        const std::size_t free_slots = (Capacity - 1) - used;
        const std::size_t n = std::min(requested_count, free_slots);
        if (n == 0) {
            return 0;
        }
        const std::size_t first = std::min(n, Capacity - head_);
        std::copy_n(source, first, slots_.get() + head_);
        const std::size_t second = n - first;
        if (second > 0) {
            std::copy_n(source + first, second, slots_.get());
        }
        head_ = (head_ + n) & kMask;
        return n;
    }

    // Transfers up to `maximum_count` items directly from the ring into
    // `destination` under a single mutex acquisition. Returns items popped.
    std::size_t try_pop_batch(T* destination,
                              std::size_t maximum_count) {
        if (destination == nullptr || maximum_count == 0) {
            return 0;
        }
        std::lock_guard<std::mutex> lock(mutex_);
        const std::size_t available = (head_ - tail_) & kMask;
        const std::size_t n = std::min(maximum_count, available);
        if (n == 0) {
            return 0;
        }
        const std::size_t first = std::min(n, Capacity - tail_);
        std::copy_n(slots_.get() + tail_, first, destination);
        const std::size_t second = n - first;
        if (second > 0) {
            std::copy_n(slots_.get(), second, destination + first);
        }
        tail_ = (tail_ + n) & kMask;
        return n;
    }

    std::size_t size_approx() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return (head_ - tail_) & kMask;
    }

private:
    static constexpr std::size_t kMask = Capacity - 1;
    mutable std::mutex mutex_;
    std::unique_ptr<T[]> slots_;
    std::size_t head_{0};
    std::size_t tail_{0};
};

}  // namespace phase4
