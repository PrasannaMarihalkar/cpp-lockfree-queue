#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <exception>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#if defined(__linux__)
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <pthread.h>
#include <sched.h>
#endif

namespace phase3 {

using Clock = std::chrono::steady_clock;

// Fixed-size, deterministically initialized payloads with no heap allocation
// and non-throwing copy/move operations. Exact size enforced at compile time.
template <std::size_t Bytes>
struct Payload {
    static_assert(Bytes >= sizeof(std::uint64_t), "Payload must hold a uint64_t sequence");
    std::uint64_t seq{0};
    std::array<std::uint8_t, Bytes - sizeof(std::uint64_t)> pad{};

    Payload() noexcept = default;
    explicit Payload(std::uint64_t s) noexcept : seq(s), pad{} {}
    Payload(const Payload&) noexcept = default;
    Payload(Payload&&) noexcept = default;
    Payload& operator=(const Payload&) noexcept = default;
    Payload& operator=(Payload&&) noexcept = default;
    ~Payload() noexcept = default;

    std::uint64_t sequence() const noexcept { return seq; }
};

template <>
struct Payload<8> {
    std::uint64_t seq{0};

    Payload() noexcept = default;
    explicit Payload(std::uint64_t s) noexcept : seq(s) {}
    Payload(const Payload&) noexcept = default;
    Payload(Payload&&) noexcept = default;
    Payload& operator=(const Payload&) noexcept = default;
    Payload& operator=(Payload&&) noexcept = default;
    ~Payload() noexcept = default;

    std::uint64_t sequence() const noexcept { return seq; }
};

static_assert(sizeof(Payload<8>) == 8, "Payload<8> must be exactly 8 bytes");
static_assert(sizeof(Payload<64>) == 64, "Payload<64> must be exactly 64 bytes");
static_assert(sizeof(Payload<256>) == 256, "Payload<256> must be exactly 256 bytes");
static_assert(std::is_trivially_copyable_v<Payload<8>>);
static_assert(std::is_trivially_copyable_v<Payload<64>>);
static_assert(std::is_trivially_copyable_v<Payload<256>>);

// Isolated experimental bounded mutex queue supporting batched push/pop with
// one lock acquisition per batch. Storage is heap-allocated once at
// construction (zero per-operation allocation). Does not modify MutexRingQueue.
template <typename T, std::size_t Capacity>
class BatchedMutexRingQueue {
    static_assert(Capacity >= 2, "Capacity must be at least 2");
    static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");
    static_assert(std::is_nothrow_copy_assignable_v<T>,
                  "BatchedMutexRingQueue requires nothrow copy-assignable T");
    static_assert(std::is_nothrow_default_constructible_v<T>,
                  "BatchedMutexRingQueue requires nothrow default-constructible T");

public:
    BatchedMutexRingQueue() : slots_(std::make_unique<T[]>(Capacity)) {}

    BatchedMutexRingQueue(const BatchedMutexRingQueue&) = delete;
    BatchedMutexRingQueue& operator=(const BatchedMutexRingQueue&) = delete;
    BatchedMutexRingQueue(BatchedMutexRingQueue&&) = delete;
    BatchedMutexRingQueue& operator=(BatchedMutexRingQueue&&) = delete;

    static constexpr std::size_t physical_capacity() noexcept { return Capacity; }
    static constexpr std::size_t capacity() noexcept { return Capacity - 1; }

    // Attempts to push up to `count` items under a single mutex lock.
    // Returns the number of items actually pushed (0 if full).
    std::size_t try_push_batch(const T* src, std::size_t count) noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        const std::size_t used = (head_ - tail_) & kMask;
        const std::size_t free_slots = (Capacity - 1) - used;
        const std::size_t n = std::min(count, free_slots);
        for (std::size_t i = 0; i < n; ++i) {
            slots_[(head_ + i) & kMask] = src[i];
        }
        head_ = (head_ + n) & kMask;
        return n;
    }

    // Attempts to pop up to `max_count` items under a single mutex lock.
    // Returns the number of items actually popped (0 if empty).
    std::size_t try_pop_batch(T* dst, std::size_t max_count) noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        const std::size_t available = (head_ - tail_) & kMask;
        const std::size_t n = std::min(max_count, available);
        for (std::size_t i = 0; i < n; ++i) {
            dst[i] = slots_[(tail_ + i) & kMask];
        }
        tail_ = (tail_ + n) & kMask;
        return n;
    }

private:
    static constexpr std::size_t kMask = Capacity - 1;
    std::mutex mutex_;
    std::unique_ptr<T[]> slots_;
    std::size_t head_{0};
    std::size_t tail_{0};
};

struct StopAndJoinGuard {
    std::atomic<bool>& stop;
    std::thread& thread;
    ~StopAndJoinGuard() noexcept {
        stop.store(true, std::memory_order_release);
        if (thread.joinable()) {
            thread.join();
        }
    }
};

// Nearest-rank percentile (matches benchmarks/benchmark.cpp convention):
// index = clamp(ceil(p * N) - 1, 0, N - 1), no linear interpolation.
inline long long nearest_rank_percentile(const std::vector<long long>& sorted, double p) {
    if (sorted.empty()) {
        return 0;
    }
    const auto rank = static_cast<std::size_t>(std::ceil(p * static_cast<double>(sorted.size())));
    const auto index = rank == 0 ? 0 : std::min(rank - 1, sorted.size() - 1);
    return sorted[index];
}

inline std::string detect_environment() {
#if defined(__linux__)
    std::ifstream pv("/proc/version");
    std::string line;
    if (std::getline(pv, line)) {
        if (line.find("microsoft") != std::string::npos ||
            line.find("Microsoft") != std::string::npos ||
            line.find("WSL") != std::string::npos) {
            return "WSL2";
        }
    }
    return "Linux";
#elif defined(_WIN32)
    return "Windows";
#elif defined(__APPLE__)
    return "macOS";
#else
    return "unknown";
#endif
}

inline std::string iso_timestamp_utc() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tm_buf{};
#if defined(_WIN32)
    gmtime_s(&tm_buf, &tt);
#else
    gmtime_r(&tt, &tm_buf);
#endif
    char buf[32]{};
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm_buf);
    return std::string(buf);
}

#if defined(__linux__)
inline bool pin_current_thread_to_cpu(int cpu_id, std::string& effective_mask,
                                      std::string& error_out) {
    if (cpu_id < 0 || cpu_id >= CPU_SETSIZE) {
        error_out = "CPU ID out of range: " + std::to_string(cpu_id);
        return false;
    }
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(cpu_id, &cpuset);

    const pthread_t self = pthread_self();
    const int rc = pthread_setaffinity_np(self, sizeof(cpu_set_t), &cpuset);
    if (rc != 0) {
        error_out = "pthread_setaffinity_np(cpu=" + std::to_string(cpu_id) +
                    ") failed: " + std::strerror(rc);
        return false;
    }

    cpu_set_t actual;
    CPU_ZERO(&actual);
    const int grc = pthread_getaffinity_np(self, sizeof(cpu_set_t), &actual);
    if (grc != 0) {
        error_out = std::string("pthread_getaffinity_np failed: ") + std::strerror(grc);
        return false;
    }

    std::ostringstream oss;
    bool first = true;
    int count = 0;
    for (int i = 0; i < CPU_SETSIZE; ++i) {
        if (CPU_ISSET(i, &actual)) {
            if (!first) oss << ";";
            oss << i;
            first = false;
            ++count;
        }
    }
    effective_mask = oss.str();

    if (!CPU_ISSET(cpu_id, &actual) || count != 1) {
        error_out = "Effective affinity mask (" + effective_mask +
                    ") does not match requested single CPU " + std::to_string(cpu_id);
        return false;
    }
    return true;
}
#else
inline bool pin_current_thread_to_cpu(int, std::string&, std::string& error_out) {
    error_out = "pthread_setaffinity_np is only supported on Linux";
    return false;
}
#endif

}  // namespace phase3
