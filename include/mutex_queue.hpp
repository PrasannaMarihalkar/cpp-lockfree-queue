// mutex_queue.hpp
//
// Baseline competitor: a std::queue<T> guarded by a std::mutex.
// This is what 90% of codebases reach for by default, and it's the thing
// you're benchmarking against to prove the lock-free version's value.
//
// Don't strawman this — give it a fair shot: no unnecessary copies, no
// silly sleep-based polling, just a clean mutex + condition_variable-free
// busy-poll-on-empty (matching the SPSC queue's try_pop semantics so the
// comparison is apples-to-apples on *throughput/latency under contention*,
// not "lock-free queue vs a queue that blocks via OS scheduler").

#pragma once

#include <mutex>
#include <queue>

namespace lfq {

template <typename T>
class MutexQueue {
public:
    void push(T item) {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.push(std::move(item));
    }

    bool try_pop(T& out) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (queue_.empty()) return false;
        out = std::move(queue_.front());
        queue_.pop();
        return true;
    }

private:
    std::mutex mutex_;
    std::queue<T> queue_;
};

}  // namespace lfq
