#pragma once

#include <cstddef>
#include <memory>
#include <mutex>
#include <optional>
#include <type_traits>
#include <utility>

namespace lfq {

// Bounded mutex-protected ring buffer used as a closer benchmark baseline to
// SPSCQueue: same physical/usable capacity and no per-operation allocation.
// Unlike SPSCQueue, this class safely serializes multiple producers/consumers.
template <typename T, std::size_t Capacity>
class MutexRingQueue {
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

public:
    MutexRingQueue() : slots_(std::make_unique<std::optional<T>[]>(Capacity)) {}

    static constexpr std::size_t capacity() noexcept { return Capacity - 1; }

    template <typename... Args>
    bool try_emplace(Args&&... args) {
        std::lock_guard<std::mutex> lock(mutex_);
        const std::size_t next_head = increment(head_);
        if (next_head == tail_) {
            return false;
        }
        slots_[head_].emplace(std::forward<Args>(args)...);
        head_ = next_head;
        return true;
    }

    template <typename U,
              typename = std::enable_if_t<std::is_constructible_v<T, U&&>>>
    bool try_push(U&& value) {
        return try_emplace(std::forward<U>(value));
    }

    bool try_pop(T& out) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (tail_ == head_) {
            return false;
        }
        out = std::move(*slots_[tail_]);
        slots_[tail_].reset();
        tail_ = increment(tail_);
        return true;
    }

private:
    static constexpr std::size_t kMask = Capacity - 1;
    static constexpr std::size_t increment(std::size_t index) noexcept {
        return (index + 1) & kMask;
    }

    std::mutex mutex_;
    std::unique_ptr<std::optional<T>[]> slots_;
    std::size_t head_{0};
    std::size_t tail_{0};
};

}  // namespace lfq
