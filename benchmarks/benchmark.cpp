// benchmark.cpp
//
// Two benchmarks, both standard in HFT-style interviews:
//
// 1. THROUGHPUT: producer pushes N items as fast as possible, consumer
//    drains them as fast as possible. Measures items/sec.
//
// 2. PING-PONG LATENCY: thread A pushes a timestamped token, thread B
//    pops it and immediately pushes it back, A measures round-trip time.
//    This isolates *latency*, not throughput — the metric that actually
//    matters in HFT (you care about the 99.9th percentile tick-to-trade
//    latency far more than raw ops/sec). We report median, p99, p99.9,
//    and max because mean is close to useless for latency-sensitive
//    systems — a single GC-style pause or cache miss tail dominates
//    decision-making far more than the average.
//
// Build: see CMakeLists.txt (Release mode, -O3, pin threads if possible)
//
// NOTE on methodology honesty: numbers below depend heavily on CPU,
// whether threads are pinned to separate physical cores (use taskset /
// SetThreadAffinityMask for production benchmarking), and whether
// hyperthreading siblings are involved. This harness does NOT pin
// threads by default — see README for how to do that for "real" numbers
// you'd defend in an interview.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <numeric>
#include <thread>
#include <vector>

#include "mutex_queue.hpp"
#include "spsc_queue.hpp"

using Clock = std::chrono::steady_clock;

constexpr std::size_t kQueueCapacity = 1 << 16;  // 65536, power of two
constexpr std::size_t kThroughputItems = 20'000'000;
constexpr std::size_t kLatencyIterations = 200'000;

// ---------------------------------------------------------------------
// Throughput benchmark
// ---------------------------------------------------------------------

template <typename PushFn, typename PopFn>
double run_throughput(const char* name, PushFn push, PopFn pop) {
    std::atomic<bool> start{false};
    std::atomic<std::size_t> consumed{0};

    std::thread producer([&] {
        while (!start.load(std::memory_order_acquire)) {}
        for (std::size_t i = 0; i < kThroughputItems; ++i) {
            while (!push(i)) {
                std::this_thread::yield();  // backpressure: queue full
            }
        }
    });

    std::thread consumer([&] {
        while (!start.load(std::memory_order_acquire)) {}
        std::size_t val;
        std::size_t n = 0;
        while (n < kThroughputItems) {
            if (pop(val)) {
                ++n;
            } else {
                std::this_thread::yield();  // backpressure: queue empty
            }
        }
        consumed.store(n, std::memory_order_release);
    });

    auto t0 = Clock::now();
    start.store(true, std::memory_order_release);
    producer.join();
    consumer.join();
    auto t1 = Clock::now();

    double seconds = std::chrono::duration<double>(t1 - t0).count();
    double items_per_sec = kThroughputItems / seconds;

    std::printf("[%-18s] throughput: %12.0f items/sec  (%.3f sec for %zu items)\n",
                name, items_per_sec, seconds, kThroughputItems);
    return items_per_sec;
}

// ---------------------------------------------------------------------
// Ping-pong latency benchmark (SPSC only — mutex version included too)
// ---------------------------------------------------------------------

void run_latency_spsc() {
    lfq::SPSCQueue<std::uint64_t, 1024> a_to_b;
    lfq::SPSCQueue<std::uint64_t, 1024> b_to_a;
    std::vector<long long> latencies_ns;
    latencies_ns.reserve(kLatencyIterations);

    std::atomic<bool> start{false};

    std::thread responder([&] {
        while (!start.load(std::memory_order_acquire)) {}
        std::uint64_t token;
        for (std::size_t i = 0; i < kLatencyIterations; ++i) {
            while (!a_to_b.try_pop(token)) { /* spin */ }
            while (!b_to_a.try_push(token)) { /* spin */ }
        }
    });

    start.store(true, std::memory_order_release);
    std::uint64_t token = 0;
    for (std::size_t i = 0; i < kLatencyIterations; ++i) {
        auto t0 = Clock::now();
        while (!a_to_b.try_push(token)) { /* spin */ }
        std::uint64_t echoed;
        while (!b_to_a.try_pop(echoed)) { /* spin */ }
        auto t1 = Clock::now();
        latencies_ns.push_back(
            std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        ++token;
    }
    responder.join();

    std::sort(latencies_ns.begin(), latencies_ns.end());
    auto pct = [&](double p) {
        std::size_t idx = static_cast<std::size_t>(p * latencies_ns.size());
        if (idx >= latencies_ns.size()) idx = latencies_ns.size() - 1;
        return latencies_ns[idx];
    };
    double mean = std::accumulate(latencies_ns.begin(), latencies_ns.end(), 0.0) /
                  latencies_ns.size();

    std::printf("\n[SPSC ping-pong latency, round-trip, %zu iters]\n", kLatencyIterations);
    std::printf("  min:    %6lld ns\n", latencies_ns.front());
    std::printf("  mean:   %6.0f ns\n", mean);
    std::printf("  median: %6lld ns\n", pct(0.50));
    std::printf("  p99:    %6lld ns\n", pct(0.99));
    std::printf("  p99.9:  %6lld ns\n", pct(0.999));
    std::printf("  max:    %6lld ns\n", latencies_ns.back());
}

void run_latency_mutex() {
    lfq::MutexQueue<std::uint64_t> a_to_b;
    lfq::MutexQueue<std::uint64_t> b_to_a;
    std::vector<long long> latencies_ns;
    latencies_ns.reserve(kLatencyIterations);

    std::atomic<bool> start{false};

    std::thread responder([&] {
        while (!start.load(std::memory_order_acquire)) {}
        std::uint64_t token;
        for (std::size_t i = 0; i < kLatencyIterations; ++i) {
            while (!a_to_b.try_pop(token)) { /* spin */ }
            b_to_a.push(token);
        }
    });

    start.store(true, std::memory_order_release);
    std::uint64_t token = 0;
    for (std::size_t i = 0; i < kLatencyIterations; ++i) {
        auto t0 = Clock::now();
        a_to_b.push(token);
        std::uint64_t echoed;
        while (!b_to_a.try_pop(echoed)) { /* spin */ }
        auto t1 = Clock::now();
        latencies_ns.push_back(
            std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        ++token;
    }
    responder.join();

    std::sort(latencies_ns.begin(), latencies_ns.end());
    auto pct = [&](double p) {
        std::size_t idx = static_cast<std::size_t>(p * latencies_ns.size());
        if (idx >= latencies_ns.size()) idx = latencies_ns.size() - 1;
        return latencies_ns[idx];
    };
    double mean = std::accumulate(latencies_ns.begin(), latencies_ns.end(), 0.0) /
                  latencies_ns.size();

    std::printf("\n[Mutex ping-pong latency, round-trip, %zu iters]\n", kLatencyIterations);
    std::printf("  min:    %6lld ns\n", latencies_ns.front());
    std::printf("  mean:   %6.0f ns\n", mean);
    std::printf("  median: %6lld ns\n", pct(0.50));
    std::printf("  p99:    %6lld ns\n", pct(0.99));
    std::printf("  p99.9:  %6lld ns\n", pct(0.999));
    std::printf("  max:    %6lld ns\n", latencies_ns.back());
}

int main() {
    std::printf("=== Throughput benchmark (%zu items, %zu capacity) ===\n",
                kThroughputItems, kQueueCapacity);

    {
        lfq::SPSCQueue<std::size_t, kQueueCapacity> q;
        run_throughput(
            "lock-free SPSC",
            [&](std::size_t v) { return q.try_push(v); },
            [&](std::size_t& out) { return q.try_pop(out); });
    }
    {
        lfq::MutexQueue<std::size_t> q;
        run_throughput(
            "mutex queue",
            [&](std::size_t v) { q.push(v); return true; },
            [&](std::size_t& out) { return q.try_pop(out); });
    }

    run_latency_spsc();
    run_latency_mutex();

    return 0;
}
