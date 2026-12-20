#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace lfq {

// A conservative default for common desktop/server CPUs. This is a tuning
// assumption, not a universally guaranteed hardware cache-line size.
inline constexpr std::size_t kDestructiveInterferenceSize = 64;

// Bounded single-producer/single-consumer ring buffer.
//
// Contract:
//   * Exactly one thread may call try_emplace()/try_push().
//   * Exactly one other thread may call try_pop().
//   * The queue must outlive both threads; stop/join them before destruction.
//   * Capacity is the physical slot count. One slot is reserved to distinguish
//     full from empty, so usable capacity is Capacity - 1.
//   * The queue allocates once during construction and never allocates on its
//     push/pop hot paths.
//
// Progress:
//   The queue-side algorithm performs a bounded number of atomic operations
//   per call and contains no retry loop. Whether the atomics are lock-free is
//   implementation-dependent; inspect is_lock_free() on the target platform.
//   User-provided T construction/assignment/destruction is outside the queue's
//   progress guarantee. Do not describe arbitrary T operations as wait-free.
template <typename T, std::size_t Capacity>
class SPSCQueue {
    static_assert(Capacity >= 2, "Capacity must be at least 2");
    static_assert((Capacity & (Capacity - 1)) == 0,
                  "Capacity must be a power of two");
    static_assert(std::is_object_v<T> && !std::is_array_v<T>,
                  "T must be a non-array object type");
    static_assert(std::is_same_v<T, std::remove_cv_t<T>>,
                  "T must be cv-unqualified");
    static_assert(!std::is_abstract_v<T>,
                  "T must not be an abstract type");
    static_assert(std::is_nothrow_destructible_v<T>,
                  "T must have a non-throwing destructor");

    using Allocator = std::allocator<T>;
    using AllocatorTraits = std::allocator_traits<Allocator>;

    struct alignas(kDestructiveInterferenceSize) ProducerState {
        std::atomic<std::size_t> head{0};
        std::size_t cached_tail{0};
    };

    struct alignas(kDestructiveInterferenceSize) ConsumerState {
        std::atomic<std::size_t> tail{0};
        std::size_t cached_head{0};
    };

    static_assert(sizeof(ProducerState) % kDestructiveInterferenceSize == 0,
                  "Producer state must occupy whole assumed cache lines");
    static_assert(sizeof(ConsumerState) % kDestructiveInterferenceSize == 0,
                  "Consumer state must occupy whole assumed cache lines");

public:
    static constexpr std::size_t physical_capacity() noexcept { return Capacity; }
    static constexpr std::size_t capacity() noexcept { return Capacity - 1; }

    SPSCQueue() : storage_(allocate_storage(allocator_)) {}

    ~SPSCQueue() noexcept {
        // Destruction is only valid after producer and consumer have stopped.
        // In that quiescent state, every live element is in [tail, head).
        std::size_t tail = consumer_.tail.load(std::memory_order_relaxed);
        const std::size_t head = producer_.head.load(std::memory_order_relaxed);
        while (tail != head) {
            AllocatorTraits::destroy(allocator_, std::launder(storage_ + tail));
            tail = increment(tail);
        }
        AllocatorTraits::deallocate(allocator_, storage_, Capacity);
    }

    SPSCQueue(const SPSCQueue&) = delete;
    SPSCQueue& operator=(const SPSCQueue&) = delete;
    SPSCQueue(SPSCQueue&&) = delete;
    SPSCQueue& operator=(SPSCQueue&&) = delete;

    // Construct an element in-place. If T's constructor throws, the queue's
    // indices are not advanced and the slot remains unpublished.
    template <typename... Args>
    bool try_emplace(Args&&... args) noexcept(
        std::is_nothrow_constructible_v<T, Args&&...>) {
        const std::size_t head = producer_.head.load(std::memory_order_relaxed);
        const std::size_t next_head = increment(head);

        if (next_head == producer_.cached_tail) {
            producer_.cached_tail = consumer_.tail.load(std::memory_order_acquire);
            if (next_head == producer_.cached_tail) {
                return false;
            }
        }

        AllocatorTraits::construct(allocator_, storage_ + head,
                                   std::forward<Args>(args)...);
        // Publish the fully constructed object to the consumer.
        producer_.head.store(next_head, std::memory_order_release);
        return true;
    }

    template <typename U,
              typename = std::enable_if_t<std::is_constructible_v<T, U&&>>>
    bool try_push(U&& value) noexcept(std::is_nothrow_constructible_v<T, U&&>) {
        return try_emplace(std::forward<U>(value));
    }

    // On successful return, out receives the front element and that slot is
    // destroyed. If assignment throws:
    //   * The consumer index (tail) is not advanced.
    //   * The slot remains a live, constructed object.
    //   * The element's value may have been changed or moved-from.
    //   * Retrying try_pop() is memory-safe under the SPSC contract, but
    //     cannot guarantee recovery of the original payload.
    //   * Only the basic exception guarantee holds; the original queue value
    //     is not guaranteed to be preserved.
    bool try_pop(T& out) noexcept(std::is_nothrow_assignable_v<T&, T&&>) {
        const std::size_t tail = consumer_.tail.load(std::memory_order_relaxed);

        if (tail == consumer_.cached_head) {
            consumer_.cached_head = producer_.head.load(std::memory_order_acquire);
            if (tail == consumer_.cached_head) {
                return false;
            }
        }

        T* const slot = std::launder(storage_ + tail);
        out = std::move(*slot);
        AllocatorTraits::destroy(allocator_, slot);

        // Release the slot only after its object lifetime has ended.
        consumer_.tail.store(increment(tail), std::memory_order_release);
        return true;
    }

    // A hint for telemetry only. Concurrent calls do not take a consistent
    // snapshot and must never be used to decide whether push/pop will succeed.
    // Loading tail before head avoids a single push+pop between loads wrapping
    // the reported difference to Capacity - 1.
    std::size_t size_approx() const noexcept {
        const std::size_t tail = consumer_.tail.load(std::memory_order_relaxed);
        const std::size_t head = producer_.head.load(std::memory_order_relaxed);
        return (head - tail) & kMask;
    }

    // Reports whether the queue's internal head and tail index atomics are
    // lock-free on the target platform. This does not check user-provided T
    // constructors, assignment operators, or destructors.
    bool is_lock_free() const noexcept {
        return producer_.head.is_lock_free() && consumer_.tail.is_lock_free();
    }

private:
    static constexpr std::size_t kMask = Capacity - 1;

    static T* allocate_storage(Allocator& allocator) {
        if (Capacity > AllocatorTraits::max_size(allocator)) {
            throw std::bad_array_new_length();
        }
        return AllocatorTraits::allocate(allocator, Capacity);
    }

    static constexpr std::size_t increment(std::size_t index) noexcept {
        return (index + 1) & kMask;
    }

    Allocator allocator_{};
    T* storage_;
    ProducerState producer_{};
    ConsumerState consumer_{};
};

}  // namespace lfq
