// spsc_queue.hpp
//
// A single-producer single-consumer (SPSC) lock-free ring buffer.
//
// WHY THIS DESIGN (read this before the interview, not after):
//
// 1. SPSC is the *easiest* lock-free structure to reason about because there
//    is no contention on the same atomic from two writers. Exactly one
//    thread ever writes `head_`, exactly one thread ever writes `tail_`.
//    This means we never need compare_exchange / CAS loops — that's an
//    MPMC problem. If an interviewer asks "why not CAS here", the answer
//    is: CAS solves the problem of multiple threads racing to update the
//    same atomic. We don't have that problem, so a CAS loop here would be
//    pessimistic and wrong design intuition.
//
// 2. Cache-line padding (false sharing): head_ is written only by the
//    producer, tail_ is written only by the consumer, but they're each
//    READ by the *other* thread. If head_ and tail_ live on the same
//    64-byte cache line, every time the producer updates head_, MESI
//    forces an invalidation of that cache line for the consumer's core
//    too — even though the consumer doesn't care about head_'s exact
//    value (it just reads it). This is "false sharing" and it's the
//    single biggest perf killer in naive SPSC queues. We pad each atomic
//    to its own cache line (alignas(64), commonly hardware_destructive_
//    interference_size on platforms that define it).
//
// 3. Memory ordering: we don't need seq_cst (the default, and the most
//    expensive). We need:
//      - release on the write that publishes new data (producer storing
//        into the buffer slot, then publishing head_)
//      - acquire on the read that consumes it (consumer loading head_,
//        then reading the buffer slot)
//    This release/acquire pair establishes a happens-before edge: if the
//    consumer sees the new head_ value, it is GUARANTEED to also see the
//    data the producer wrote into the slot before publishing head_. This
//    is the crux of lock-free correctness and the #1 thing interviewers
//    probe with "walk me through your memory ordering."
//
// 4. Capacity is a power of two so we can mask instead of modulo (`& mask_`
//    instead of `% capacity_`). Cheap, predictable, no branch.
//
// 5. We cache the producer's last-seen tail_ (and vice versa) to avoid
//    re-reading the other thread's atomic on every single push/pop. This
//    is the classic "cached index" optimization seen in Disruptor-style
//    queues — it cuts cross-core traffic dramatically because most of the
//    time the queue isn't actually full/empty, so we don't need a fresh
//    cross-core read to know that.

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>

namespace lfq {

#if defined(__cpp_lib_hardware_interference_size)
inline constexpr std::size_t kCacheLineSize =
    std::hardware_destructive_interference_size;
#else
inline constexpr std::size_t kCacheLineSize = 64;
#endif

// Rounds n up to the next power of two. Used to validate/derive capacity.
constexpr std::size_t next_pow2(std::size_t n) {
    std::size_t p = 1;
    while (p < n) p <<= 1;
    return p;
}

// SPSCQueue<T, Capacity>
//   - Capacity MUST be a power of two (enforced via static_assert).
//   - Fixed-size, pre-allocated storage (no dynamic allocation on the hot
//     path — important, because malloc/free are themselves lock-protected
//     and would silently reintroduce blocking into a "lock-free" queue).
//   - Single producer calls try_push(). Single consumer calls try_pop().
//     Calling push from two threads, or pop from two threads, is undefined
//     behavior — this class does NOT protect against that. That's the
//     deal you make for SPSC's speed.
template <typename T, std::size_t Capacity>
class SPSCQueue {
    static_assert(Capacity >= 2, "Capacity must be at least 2");
    static_assert((Capacity & (Capacity - 1)) == 0,
                  "Capacity must be a power of two (for fast index masking)");
    static_assert(std::is_nothrow_move_constructible_v<T> ||
                      std::is_nothrow_copy_constructible_v<T>,
                  "T should be nothrow movable/copyable for a queue meant "
                  "to be used on a hot path");

public:
    SPSCQueue() : buffer_(static_cast<T*>(::operator new[](sizeof(T) * Capacity, std::align_val_t(alignof(T))))) {}

    ~SPSCQueue() {
        // Drain any constructed-but-unpopped elements.
        while (try_pop_destroy()) {}
        ::operator delete[](buffer_, std::align_val_t(alignof(T)));
    }

    SPSCQueue(const SPSCQueue&) = delete;
    SPSCQueue& operator=(const SPSCQueue&) = delete;

    // Producer side. Returns false if the queue is full (never blocks).
    template <typename U>
    bool try_push(U&& item) noexcept(std::is_nothrow_constructible_v<T, U&&>) {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t next_head = (head + 1) & mask_;

        // Fast path: use our cached view of tail_ first. Only fall back to
        // a fresh atomic load (which forces a cross-core cache fetch) if
        // our cached value suggests we might actually be full. This is
        // the optimization mentioned in point 5 above.
        if (next_head == cached_tail_) {
            cached_tail_ = tail_.load(std::memory_order_acquire);
            if (next_head == cached_tail_) {
                return false;  // genuinely full
            }
        }

        // Placement-construct into the slot. This is the "do the work"
        // step that must complete BEFORE we publish head_.
        ::new (static_cast<void*>(&buffer_[head])) T(std::forward<U>(item));

        // release: publishes both the new head_ value AND everything
        // written before this point (the placement-new above) to any
        // thread that subsequently acquire-loads head_.
        head_.store(next_head, std::memory_order_release);
        return true;
    }

    // Consumer side. Returns false if the queue is empty (never blocks).
    bool try_pop(T& out) noexcept(std::is_nothrow_move_assignable_v<T>) {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);

        if (tail == cached_head_) {
            cached_head_ = head_.load(std::memory_order_acquire);
            if (tail == cached_head_) {
                return false;  // genuinely empty
            }
        }

        T* slot = &buffer_[tail];
        out = std::move(*slot);
        slot->~T();

        tail_.store((tail + 1) & mask_, std::memory_order_release);
        return true;
    }

    // Approximate size — only safe as a hint (e.g. for metrics/logging),
    // never for control flow, because by the time you read it, the other
    // thread may have already changed it.
    std::size_t size_approx() const noexcept {
        std::size_t h = head_.load(std::memory_order_acquire);
        std::size_t t = tail_.load(std::memory_order_acquire);
        return (h - t) & mask_;
    }

    static constexpr std::size_t capacity() noexcept { return Capacity - 1; }

private:
    bool try_pop_destroy() {
        T tmp;
        if constexpr (std::is_default_constructible_v<T>) {
            return try_pop(tmp);
        } else {
            // For non-default-constructible T, drain manually.
            const std::size_t tail = tail_.load(std::memory_order_relaxed);
            const std::size_t head = head_.load(std::memory_order_acquire);
            if (tail == head) return false;
            buffer_[tail].~T();
            tail_.store((tail + 1) & mask_, std::memory_order_release);
            return true;
        }
    }

    static constexpr std::size_t mask_ = Capacity - 1;
    T* buffer_;

    // --- Producer-owned line ---
    alignas(kCacheLineSize) std::atomic<std::size_t> head_{0};
    std::size_t cached_tail_{0};  // producer's private cache of tail_, no padding needed (single-threaded access)
    char pad1_[kCacheLineSize - sizeof(std::atomic<std::size_t>) - sizeof(std::size_t)];

    // --- Consumer-owned line ---
    alignas(kCacheLineSize) std::atomic<std::size_t> tail_{0};
    std::size_t cached_head_{0};
    char pad2_[kCacheLineSize - sizeof(std::atomic<std::size_t>) - sizeof(std::size_t)];
};

}  // namespace lfq
