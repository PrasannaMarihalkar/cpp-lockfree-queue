#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <memory>
#include <type_traits>

namespace phase5 {

// Experimental bounded SPSC ring buffer with batched acquire/release
// synchronization amortization.
//
// Contract:
//   * Exactly one thread may call try_push_batch().
//   * Exactly one other thread may call try_pop_batch().
//   * Stop and join both threads before destroying the queue.
//   * Physical slot count is Capacity (power of two >= 2); one sentinel slot
//     yields usable capacity Capacity - 1.
//   * Single heap allocation in constructor (`std::unique_ptr<T[]>(Capacity)`),
//     value-initializing trivially copyable slots once. Zero allocations in
//     push/pop hot paths.
//
// Synchronization:
//   * Producer copies up to `n` items into free slots, then executes ONE
//     `memory_order_release` store to `producer_.head`. The consumer can never
//     observe a partially published batch.
//   * Consumer copies up to `m` items from published slots, then executes ONE
//     `memory_order_release` store to `consumer_.tail`. The producer can never
//     overwrite an unconsumed slot.
//   * Cached remote indices are updated via `memory_order_acquire` only when
//     the cached view reports fewer free slots / available items than requested.
//
// Progress:
//   No retry/CAS loops exist in the algorithm. Whether std::atomic<std::size_t>
//   is lock-free is implementation-dependent; check is_lock_free().
//
// Object-lifetime model:
//   Requires trivially copyable, nothrow default/copy-assignable T. Slots are
//   valid objects for the entire lifetime of the queue and are overwritten via
//   std::copy_n (no per-item placement-new/destroy).
template <typename T, std::size_t Capacity>
class BatchedSPSCQueue {
    static_assert(Capacity >= 2, "Capacity must be at least 2");
    static_assert((Capacity & (Capacity - 1)) == 0,
                  "Capacity must be a power of two");
    static_assert(std::is_trivially_copyable_v<T>,
                  "BatchedSPSCQueue requires trivially copyable T");
    static_assert(std::is_nothrow_default_constructible_v<T>,
                  "BatchedSPSCQueue requires nothrow default-constructible T");
    static_assert(std::is_nothrow_copy_assignable_v<T>,
                  "BatchedSPSCQueue requires nothrow copy-assignable T");

    static constexpr std::size_t kCacheLine = 64;
    static constexpr std::size_t kMask = Capacity - 1;

    struct alignas(kCacheLine) ProducerState {
        std::atomic<std::size_t> head{0};
        std::size_t cached_tail{0};
    };

    struct alignas(kCacheLine) ConsumerState {
        std::atomic<std::size_t> tail{0};
        std::size_t cached_head{0};
    };

    static_assert(sizeof(ProducerState) % kCacheLine == 0,
                  "ProducerState must occupy whole assumed cache lines");
    static_assert(sizeof(ConsumerState) % kCacheLine == 0,
                  "ConsumerState must occupy whole assumed cache lines");

public:
    BatchedSPSCQueue() : slots_(std::make_unique<T[]>(Capacity)) {}

    BatchedSPSCQueue(const BatchedSPSCQueue&) = delete;
    BatchedSPSCQueue& operator=(const BatchedSPSCQueue&) = delete;
    BatchedSPSCQueue(BatchedSPSCQueue&&) = delete;
    BatchedSPSCQueue& operator=(BatchedSPSCQueue&&) = delete;

    static constexpr std::size_t physical_capacity() noexcept { return Capacity; }
    static constexpr std::size_t capacity() noexcept { return Capacity - 1; }

    // Attempts to publish up to `requested_count` elements with at most ONE
    // acquire load (on cached-space miss) and exactly ONE release store when
    // returning n > 0. Returns 0 without storing if full or invalid args.
    std::size_t try_push_batch(const T* source,
                               std::size_t requested_count) noexcept {
        if (source == nullptr || requested_count == 0) {
            return 0;
        }
        const std::size_t clamped_req = std::min(requested_count, Capacity - 1);
        const std::size_t head = producer_.head.load(std::memory_order_relaxed);
        std::size_t free_slots = (Capacity - 1) - ((head - producer_.cached_tail) & kMask);
        if (free_slots < clamped_req) {
            producer_.cached_tail = consumer_.tail.load(std::memory_order_acquire);
            free_slots = (Capacity - 1) - ((head - producer_.cached_tail) & kMask);
        }
        const std::size_t n = std::min(clamped_req, free_slots);
        if (n == 0) {
            return 0;
        }

        const std::size_t first = std::min(n, Capacity - head);
        std::copy_n(source, first, slots_.get() + head);
        const std::size_t second = n - first;
        if (second > 0) {
            std::copy_n(source + first, second, slots_.get());
        }

        // Single release store publishes all `n` copied elements together.
        producer_.head.store((head + n) & kMask, std::memory_order_release);
        return n;
    }

    // Attempts to consume up to `maximum_count` elements with at most ONE
    // acquire load (on cached-data miss) and exactly ONE release store when
    // returning n > 0. Returns 0 without storing if empty or invalid args.
    std::size_t try_pop_batch(T* destination,
                              std::size_t maximum_count) noexcept {
        if (destination == nullptr || maximum_count == 0) {
            return 0;
        }
        const std::size_t clamped_max = std::min(maximum_count, Capacity - 1);
        const std::size_t tail = consumer_.tail.load(std::memory_order_relaxed);
        std::size_t available = (consumer_.cached_head - tail) & kMask;
        if (available < clamped_max) {
            consumer_.cached_head = producer_.head.load(std::memory_order_acquire);
            available = (consumer_.cached_head - tail) & kMask;
        }
        const std::size_t n = std::min(clamped_max, available);
        if (n == 0) {
            return 0;
        }

        const std::size_t first = std::min(n, Capacity - tail);
        std::copy_n(slots_.get() + tail, first, destination);
        const std::size_t second = n - first;
        if (second > 0) {
            std::copy_n(slots_.get(), second, destination + first);
        }

        // Single release store reclaims all `n` slots only after copies finish.
        consumer_.tail.store((tail + n) & kMask, std::memory_order_release);
        return n;
    }

    // A hint for telemetry only. Concurrent calls do not take a consistent
    // snapshot and must never be used to decide whether push/pop will succeed.
    std::size_t size_approx() const noexcept {
        const std::size_t t = consumer_.tail.load(std::memory_order_relaxed);
        const std::size_t h = producer_.head.load(std::memory_order_relaxed);
        return (h - t) & kMask;
    }

    // Checks only the queue's internal head and tail index atomics.
    bool is_lock_free() const noexcept {
        return producer_.head.is_lock_free() && consumer_.tail.is_lock_free();
    }

private:
    std::unique_ptr<T[]> slots_;
    ProducerState producer_{};
    ConsumerState consumer_{};
};

}  // namespace phase5
