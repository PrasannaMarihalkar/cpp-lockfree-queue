#include <algorithm>
#include <atomic>
#include <chrono>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <cstdlib>
#include <numeric>
#include <thread>
#include <string>
#include <string_view>
#include <vector>

#include "mutex_queue.hpp"
#include "spsc_queue.hpp"

namespace {

using Clock = std::chrono::steady_clock;
constexpr std::size_t kQueueCapacity = 1U << 16;
constexpr std::size_t kLatencyCapacity = 1024;
constexpr std::size_t kDefaultItems = 5'000'000;
constexpr std::size_t kDefaultRuns = 5;
constexpr std::size_t kLatencyIterations = 100'000;
constexpr std::size_t kLatencyWarmupIterations = 10'000;

struct ThroughputResult {
    double items_per_second{};
    bool data_valid{true};
};

// The two worker threads are created before timing begins and rendezvous at a
// start gate. Timing ends when the consumer has validated the final item, not
// after the main thread has paid for thread joins.
template <typename Queue>
ThroughputResult run_throughput(Queue& queue, std::size_t item_count) {
    std::atomic<unsigned> ready{0};
    std::atomic<bool> start{false};
    std::atomic<bool> data_valid{true};
    Clock::time_point finished{};

    std::thread producer([&] {
        ready.fetch_add(1, std::memory_order_release);
        while (!start.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        for (std::size_t value = 0; value < item_count; ++value) {
            while (!queue.try_push(value)) {
                std::this_thread::yield();
            }
        }
    });

    std::thread consumer([&] {
        ready.fetch_add(1, std::memory_order_release);
        while (!start.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        std::size_t expected = 0;
        std::size_t value = 0;
        while (expected < item_count) {
            if (queue.try_pop(value)) {
                if (value != expected) {
                    data_valid.store(false, std::memory_order_relaxed);
                }
                ++expected;
            } else {
                std::this_thread::yield();
            }
        }
        finished = Clock::now();
    });

    while (ready.load(std::memory_order_acquire) != 2) {
        std::this_thread::yield();
    }
    const auto started = Clock::now();
    start.store(true, std::memory_order_release);

    producer.join();
    consumer.join();

    const double seconds = std::chrono::duration<double>(finished - started).count();
    return {static_cast<double>(item_count) / seconds,
            data_valid.load(std::memory_order_relaxed)};
}

template <typename Queue>
void benchmark_throughput(const char* label, std::size_t item_count,
                          std::size_t runs) {
    // Warm-up is deliberately discarded.
    {
        Queue warmup_queue;
        (void)run_throughput(warmup_queue, std::max<std::size_t>(100'000, item_count / 20));
    }

    std::vector<double> samples;
    samples.reserve(runs);
    bool all_valid = true;
    for (std::size_t run = 0; run < runs; ++run) {
        Queue queue;
        const auto result = run_throughput(queue, item_count);
        samples.push_back(result.items_per_second);
        all_valid = all_valid && result.data_valid;
    }

    std::sort(samples.begin(), samples.end());
    const double median = samples[samples.size() / 2];
    const double mean = std::accumulate(samples.begin(), samples.end(), 0.0) /
                        static_cast<double>(samples.size());
    std::printf("%-24s median %10.2f M items/s | mean %10.2f M items/s | data %s\n",
                label, median / 1.0e6, mean / 1.0e6,
                all_valid ? "verified" : "FAILED");
}

long long percentile(const std::vector<long long>& sorted, double p) {
    const auto rank = static_cast<std::size_t>(std::ceil(p * sorted.size()));
    const auto index = rank == 0 ? 0 : std::min(rank - 1, sorted.size() - 1);
    return sorted[index];
}

template <typename Queue>
void benchmark_round_trip_latency(const char* label) {
    Queue outbound;
    Queue inbound;
    std::vector<long long> samples;
    samples.reserve(kLatencyIterations);
    std::atomic<unsigned> ready{0};
    std::atomic<bool> start{false};
    std::atomic<bool> data_valid{true};

    std::thread responder([&] {
        ready.fetch_add(1, std::memory_order_release);
        while (!start.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        std::uint64_t token = 0;
        for (std::size_t i = 0; i < kLatencyWarmupIterations + kLatencyIterations; ++i) {
            while (!outbound.try_pop(token)) {
            }
            while (!inbound.try_push(token)) {
            }
        }
    });

    while (ready.load(std::memory_order_acquire) != 1) {
        std::this_thread::yield();
    }
    start.store(true, std::memory_order_release);

    for (std::size_t i = 0; i < kLatencyWarmupIterations + kLatencyIterations; ++i) {
        const auto t0 = Clock::now();
        const auto token = static_cast<std::uint64_t>(i);
        while (!outbound.try_push(token)) {
        }
        std::uint64_t echoed = 0;
        while (!inbound.try_pop(echoed)) {
        }
        const auto t1 = Clock::now();
        if (echoed != token) {
            data_valid.store(false, std::memory_order_relaxed);
        }
        if (i >= kLatencyWarmupIterations) {
            samples.push_back(
                std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        }
    }
    responder.join();

    std::sort(samples.begin(), samples.end());
    const double mean = std::accumulate(samples.begin(), samples.end(), 0.0) /
                        static_cast<double>(samples.size());
    std::printf("%-24s median %6lld ns | p99 %6lld ns | p99.9 %7lld ns | mean %7.1f ns | data %s\n",
                label, percentile(samples, 0.50), percentile(samples, 0.99),
                percentile(samples, 0.999), mean,
                data_valid.load(std::memory_order_relaxed) ? "verified" : "FAILED");
}

void print_build_info() {
#if defined(__clang__)
    std::printf("Compiler: Clang %s\n", __clang_version__);
#elif defined(__GNUC__)
    std::printf("Compiler: GCC %s\n", __VERSION__);
#elif defined(_MSC_VER)
    std::printf("Compiler: MSVC %d\n", _MSC_VER);
#else
    std::puts("Compiler: unknown");
#endif
    std::printf("C++ standard: %ld\n", static_cast<long>(__cplusplus));
#if defined(__linux__)
    std::puts("Operating system: Linux");
    std::ifstream cpuinfo("/proc/cpuinfo");
    std::string line;
    while (std::getline(cpuinfo, line)) {
        if (line.find("model name") == 0) {
            const auto separator = line.find(':');
            if (separator != std::string::npos) {
                std::printf("CPU model: %s\n", line.substr(separator + 1).c_str());
            }
            break;
        }
    }
#elif defined(_WIN32)
    std::puts("Operating system: Windows");
#elif defined(__APPLE__)
    std::puts("Operating system: macOS");
#else
    std::puts("Operating system: unknown");
#endif
    std::printf("Hardware threads reported: %u\n", std::thread::hardware_concurrency());
    std::puts("Timing source: std::chrono::steady_clock");
    std::puts("Affinity: not set by this program (use taskset on Linux when appropriate)");
}

bool parse_size(const char* text, std::size_t& value) {
    if (text[0] == '-') {
        return false;
    }
    char* end = nullptr;
    errno = 0;
    const unsigned long long parsed = std::strtoull(text, &end, 10);
    if (errno == ERANGE || text == end || *end != '\0' || parsed == 0) {
        return false;
    }
    value = static_cast<std::size_t>(parsed);
    return static_cast<unsigned long long>(value) == parsed;
}

}  // namespace

int main(int argc, char** argv) {
    std::size_t items = kDefaultItems;
    std::size_t runs = kDefaultRuns;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--items" && i + 1 < argc) {
            if (!parse_size(argv[++i], items)) {
                std::fprintf(stderr, "Invalid --items value\n");
                return EXIT_FAILURE;
            }
        } else if (std::string_view(argv[i]) == "--runs" && i + 1 < argc) {
            if (!parse_size(argv[++i], runs)) {
                std::fprintf(stderr, "Invalid --runs value\n");
                return EXIT_FAILURE;
            }
        } else if (std::string_view(argv[i]) == "--help") {
            std::puts("Usage: benchmark [--items N] [--runs N]");
            return EXIT_SUCCESS;
        } else {
            std::fprintf(stderr, "Unknown or incomplete argument: %s\n", argv[i]);
            return EXIT_FAILURE;
        }
    }

    print_build_info();
    std::printf("Throughput: %zu items x %zu measured runs (+ warm-up), capacity %zu\n\n",
                items, runs, kQueueCapacity - 1);
    benchmark_throughput<lfq::SPSCQueue<std::size_t, kQueueCapacity>>(
        "atomic SPSC ring", items, runs);
    benchmark_throughput<lfq::MutexRingQueue<std::size_t, kQueueCapacity>>(
        "bounded mutex ring", items, runs);

    std::puts("\nRound-trip latency (not one-way queue latency):");
    benchmark_round_trip_latency<lfq::SPSCQueue<std::uint64_t, kLatencyCapacity>>(
        "atomic SPSC ring");
    benchmark_round_trip_latency<lfq::MutexRingQueue<std::uint64_t, kLatencyCapacity>>(
        "bounded mutex ring");
    return EXIT_SUCCESS;
}
