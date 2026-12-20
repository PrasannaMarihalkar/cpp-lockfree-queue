#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace phase5 {

// Experimental bounded SPSC ring buffer whose object-lifetime semantics MATCH
// the production lfq::SPSCQueue<T, Capacity>:
//   * std::allocator<T> uninitialized storage allocated once in constructor
//     with max_size() check.
//   * Explicit AllocatorTraits::construct() on push.
//   * std::launder() + move-assign + AllocatorTraits::destroy() on pop.
//   * Identical alignas(64) ProducerState / ConsumerState ownership blocks.
//   * One memory_order_release store publishes an entire committed batch prefix;
//     one memory_order_release store reclaims an entire consumed batch prefix.
//
// Experimental type constraints: requires nothrow copy construction, nothrow
// move assignment, and nothrow destruction so batch transfers are noexcept and
// can never leave a partially constructed or partially destroyed prefix.
template <typename T, std::size_t Capacity>
class MatchedLifetimeBatchedSPSCQueue {
    static_assert(Capacity >= 2, "Capacity must be at least 2");
    static_assert((Capacity & (Capacity - 1)) == 0,
                  "Capacity must be a power of two");
    static_assert(std::is_object_v<T> && !std::is_array_v<T>,
                  "T must be a non-array object type");
    static_assert(std::is_same_v<T, std::remove_cv_t<T>>,
                  "T must be cv-unqualified");
    static_assert(std::is_nothrow_copy_constructible_v<T>,
                  "MatchedLifetimeBatchedSPSCQueue requires nothrow copy-constructible T");
    static_assert(std::is_nothrow_move_assignable_v<T>,
                  "MatchedLifetimeBatchedSPSCQueue requires nothrow move-assignable T");
    static_assert(std::is_nothrow_destructible_v<T>,
                  "MatchedLifetimeBatchedSPSCQueue requires nothrow destructible T");

    using Allocator = std::allocator<T>;
    using AllocatorTraits = std::allocator_traits<Allocator>;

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
    static constexpr std::size_t physical_capacity() noexcept { return Capacity; }
    static constexpr std::size_t capacity() noexcept { return Capacity - 1; }

    MatchedLifetimeBatchedSPSCQueue() : storage_(allocate_storage(allocator_)) {}

    ~MatchedLifetimeBatchedSPSCQueue() noexcept {
        // Quiescent teardown: both producer and consumer threads must be joined.
        std::size_t tail = consumer_.tail.load(std::memory_order_relaxed);
        const std::size_t head = producer_.head.load(std::memory_order_relaxed);
        while (tail != head) {
            AllocatorTraits::destroy(allocator_, std::launder(storage_ + tail));
            tail = (tail + 1) & kMask;
        }
        AllocatorTraits::deallocate(allocator_, storage_, Capacity);
    }

    MatchedLifetimeBatchedSPSCQueue(const MatchedLifetimeBatchedSPSCQueue&) = delete;
    MatchedLifetimeBatchedSPSCQueue& operator=(const MatchedLifetimeBatchedSPSCQueue&) = delete;
    MatchedLifetimeBatchedSPSCQueue(MatchedLifetimeBatchedSPSCQueue&&) = delete;
    MatchedLifetimeBatchedSPSCQueue& operator=(MatchedLifetimeBatchedSPSCQueue&&) = delete;

    // Constructs up to `requested_count` items in uninitialized ring slots and
    // publishes them together with ONE memory_order_release store.
    // Returns 0 (with no store) if full, source==nullptr, or requested_count==0.
    std::size_t try_push_batch(const T* source,
                               std::size_t requested_count,
                               bool* refreshed_remote = nullptr) noexcept {
        if (refreshed_remote) *refreshed_remote = false;
        if (source == nullptr || requested_count == 0) {
            return 0;
        }
        const std::size_t clamped_req = std::min(requested_count, Capacity - 1);
        const std::size_t head = producer_.head.load(std::memory_order_relaxed);
        std::size_t free_slots = (Capacity - 1) - ((head - producer_.cached_tail) & kMask);
        if (free_slots < clamped_req) {
            producer_.cached_tail = consumer_.tail.load(std::memory_order_acquire);
            if (refreshed_remote) *refreshed_remote = true;
            free_slots = (Capacity - 1) - ((head - producer_.cached_tail) & kMask);
        }
        const std::size_t n = std::min(clamped_req, free_slots);
        if (n == 0) {
            return 0;
        }

        const std::size_t first = std::min(n, Capacity - head);
        for (std::size_t i = 0; i < first; ++i) {
            AllocatorTraits::construct(allocator_, storage_ + head + i, source[i]);
        }
        const std::size_t second = n - first;
        for (std::size_t i = 0; i < second; ++i) {
            AllocatorTraits::construct(allocator_, storage_ + i, source[first + i]);
        }

        producer_.head.store((head + n) & kMask, std::memory_order_release);
        return n;
    }

    // Moves up to `maximum_count` published items into `destination`, destroys
    // their ring slots, and reclaims them together with ONE release store.
    // Returns 0 (with no store) if empty, destination==nullptr, or maximum_count==0.
    std::size_t try_pop_batch(T* destination,
                              std::size_t maximum_count,
                              bool* refreshed_remote = nullptr) noexcept {
        if (refreshed_remote) *refreshed_remote = false;
        if (destination == nullptr || maximum_count == 0) {
            return 0;
        }
        const std::size_t clamped_max = std::min(maximum_count, Capacity - 1);
        const std::size_t tail = consumer_.tail.load(std::memory_order_relaxed);
        std::size_t available = (consumer_.cached_head - tail) & kMask;
        if (available < clamped_max) {
            consumer_.cached_head = producer_.head.load(std::memory_order_acquire);
            if (refreshed_remote) *refreshed_remote = true;
            available = (consumer_.cached_head - tail) & kMask;
        }
        const std::size_t n = std::min(clamped_max, available);
        if (n == 0) {
            return 0;
        }

        const std::size_t first = std::min(n, Capacity - tail);
        for (std::size_t i = 0; i < first; ++i) {
            T* const slot = std::launder(storage_ + tail + i);
            destination[i] = std::move(*slot);
            AllocatorTraits::destroy(allocator_, slot);
        }
        const std::size_t second = n - first;
        for (std::size_t i = 0; i < second; ++i) {
            T* const slot = std::launder(storage_ + i);
            destination[first + i] = std::move(*slot);
            AllocatorTraits::destroy(allocator_, slot);
        }

        consumer_.tail.store((tail + n) & kMask, std::memory_order_release);
        return n;
    }

    // Single-item wrappers delegating directly to the matched-lifetime batch path.
    bool try_push(const T& value) noexcept { return try_push_batch(std::addressof(value), 1) == 1; }
    bool try_pop(T& output) noexcept { return try_pop_batch(std::addressof(output), 1) == 1; }

    // A hint for telemetry only. Concurrent calls do not take a consistent
    // snapshot and must never be used to decide whether push/pop will succeed.
    std::size_t size_approx() const noexcept {
        const std::size_t t = consumer_.tail.load(std::memory_order_relaxed);
        const std::size_t h = producer_.head.load(std::memory_order_relaxed);
        return (h - t) & kMask;
    }

    // Checks only the queue's internal head and tail index atomics, not T ops.
    bool is_lock_free() const noexcept {
        return producer_.head.is_lock_free() && consumer_.tail.is_lock_free();
    }

private:
    static T* allocate_storage(Allocator& allocator) {
        if (Capacity > AllocatorTraits::max_size(allocator)) {
            throw std::bad_array_new_length();
        }
        return AllocatorTraits::allocate(allocator, Capacity);
    }

    Allocator allocator_{};
    T* storage_;
    ProducerState producer_{};
    ConsumerState consumer_{};
};

}  // namespace phase5
