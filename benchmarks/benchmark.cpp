#include <algorithm>
#include <atomic>
#include <chrono>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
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
constexpr std::size_t kMaxItems = 1'000'000'000;
constexpr std::size_t kDefaultRuns = 5;
constexpr std::size_t kMaxRuns = 100;
constexpr std::size_t kLatencyIterations = 100'000;
constexpr std::size_t kLatencyWarmupIterations = 10'000;

struct ThreadJoiner {
    std::atomic<bool>& stop;
    std::thread& thread;
    ~ThreadJoiner() noexcept {
        stop.store(true, std::memory_order_release);
        if (thread.joinable()) {
            thread.join();
        }
    }
};

struct ThroughputResult {
    double items_per_second{};
    bool data_valid{true};
    bool ok{true};
};

// The two worker threads are created before timing begins and rendezvous at a
// start gate. Timing ends when the consumer has validated the final item, not
// after the main thread has paid for thread joins.
template <typename Queue>
ThroughputResult run_throughput(Queue& queue, std::size_t item_count) {
    std::atomic<unsigned> ready{0};
    std::atomic<bool> start{false};
    std::atomic<bool> stop{false};
    std::atomic<bool> data_valid{true};
    std::exception_ptr producer_error;
    std::exception_ptr consumer_error;
    Clock::time_point finished{};

    std::thread producer([&] {
        try {
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) {
                    return;
                }
                std::this_thread::yield();
            }
            for (std::size_t value = 0; value < item_count; ++value) {
                while (!queue.try_push(value)) {
                    if (stop.load(std::memory_order_acquire)) {
                        return;
                    }
                    std::this_thread::yield();
                }
            }
        } catch (...) {
            producer_error = std::current_exception();
            stop.store(true, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
        }
    });
    ThreadJoiner join_producer{stop, producer};

    std::thread consumer([&] {
        try {
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) {
                    return;
                }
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
                    if (stop.load(std::memory_order_acquire)) {
                        return;
                    }
                    std::this_thread::yield();
                }
            }
            finished = Clock::now();
        } catch (...) {
            consumer_error = std::current_exception();
            stop.store(true, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
        }
    });
    ThreadJoiner join_consumer{stop, consumer};

    while (ready.load(std::memory_order_acquire) < 2 &&
           !stop.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    const auto started = Clock::now();
    start.store(true, std::memory_order_release);

    if (producer.joinable()) {
        producer.join();
    }
    if (consumer.joinable()) {
        consumer.join();
    }

    if (producer_error) {
        std::rethrow_exception(producer_error);
    }
    if (consumer_error) {
        std::rethrow_exception(consumer_error);
    }

    const double seconds = std::chrono::duration<double>(finished - started).count();
    return {static_cast<double>(item_count) / seconds,
            data_valid.load(std::memory_order_relaxed),
            data_valid.load(std::memory_order_relaxed)};
}

template <typename Queue>
bool benchmark_throughput(const char* label, std::size_t item_count,
                          std::size_t runs) {
    // Warm-up is deliberately discarded from statistics, but validation errors
    // are never silently ignored.
    {
        Queue warmup_queue;
        const auto warmup = run_throughput(
            warmup_queue, std::max<std::size_t>(100'000, item_count / 20));
        if (!warmup.data_valid || !warmup.ok) {
            std::fprintf(stderr, "%-24s warm-up validation FAILED\n", label);
            return false;
        }
    }

    std::vector<double> samples;
    samples.reserve(runs);
    bool all_valid = true;
    for (std::size_t run = 0; run < runs; ++run) {
        Queue queue;
        const auto result = run_throughput(queue, item_count);
        samples.push_back(result.items_per_second);
        all_valid = all_valid && result.data_valid && result.ok;
    }

    std::sort(samples.begin(), samples.end());
    const std::size_t n = samples.size();
    const double median = (n % 2 == 0)
                              ? (samples[n / 2 - 1] + samples[n / 2]) * 0.5
                              : samples[n / 2];
    const double mean = std::accumulate(samples.begin(), samples.end(), 0.0) /
                        static_cast<double>(samples.size());
    std::printf("%-24s median %10.2f M items/s | mean %10.2f M items/s | data %s\n",
                label, median / 1.0e6, mean / 1.0e6,
                all_valid ? "verified" : "FAILED");
    return all_valid;
}

long long percentile(const std::vector<long long>& sorted, double p) {
    const auto rank = static_cast<std::size_t>(std::ceil(p * sorted.size()));
    const auto index = rank == 0 ? 0 : std::min(rank - 1, sorted.size() - 1);
    return sorted[index];
}

template <typename Queue>
bool benchmark_round_trip_latency(const char* label) {
    Queue outbound;
    Queue inbound;
    std::vector<long long> samples;
    samples.reserve(kLatencyIterations);
    std::atomic<unsigned> ready{0};
    std::atomic<bool> start{false};
    std::atomic<bool> stop{false};
    std::atomic<bool> data_valid{true};
    std::exception_ptr responder_error;

    std::thread responder([&] {
        try {
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) {
                    return;
                }
                std::this_thread::yield();
            }
            std::uint64_t token = 0;
            for (std::size_t i = 0; i < kLatencyWarmupIterations + kLatencyIterations; ++i) {
                while (!outbound.try_pop(token)) {
                    if (stop.load(std::memory_order_acquire)) {
                        return;
                    }
                }
                while (!inbound.try_push(token)) {
                    if (stop.load(std::memory_order_acquire)) {
                        return;
                    }
                }
            }
        } catch (...) {
            responder_error = std::current_exception();
            stop.store(true, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
        }
    });
    ThreadJoiner join_responder{stop, responder};

    while (ready.load(std::memory_order_acquire) < 1 &&
           !stop.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    start.store(true, std::memory_order_release);

    for (std::size_t i = 0; i < kLatencyWarmupIterations + kLatencyIterations; ++i) {
        if (stop.load(std::memory_order_acquire)) {
            break;
        }
        const auto t0 = Clock::now();
        const auto token = static_cast<std::uint64_t>(i);
        while (!outbound.try_push(token)) {
            if (stop.load(std::memory_order_acquire)) {
                break;
            }
        }
        if (stop.load(std::memory_order_acquire)) {
            break;
        }
        std::uint64_t echoed = 0;
        while (!inbound.try_pop(echoed)) {
            if (stop.load(std::memory_order_acquire)) {
                break;
            }
        }
        if (stop.load(std::memory_order_acquire)) {
            break;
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
    if (responder.joinable()) {
        responder.join();
    }
    if (responder_error) {
        std::rethrow_exception(responder_error);
    }

    const bool valid = data_valid.load(std::memory_order_relaxed) &&
                       samples.size() == kLatencyIterations;
    std::sort(samples.begin(), samples.end());
    const double mean = samples.empty()
                            ? 0.0
                            : std::accumulate(samples.begin(), samples.end(), 0.0) /
                                  static_cast<double>(samples.size());
    std::printf("%-24s median %6lld ns | p99 %6lld ns | p99.9 %7lld ns | mean %7.1f ns | data %s\n",
                label,
                samples.empty() ? 0LL : percentile(samples, 0.50),
                samples.empty() ? 0LL : percentile(samples, 0.99),
                samples.empty() ? 0LL : percentile(samples, 0.999),
                mean, valid ? "verified" : "FAILED");
    return valid;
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

bool parse_size(const char* text, std::size_t& value, std::size_t max_value) {
    if (text[0] == '-' || text[0] == '\0') {
        return false;
    }
    char* end = nullptr;
    errno = 0;
    const unsigned long long parsed = std::strtoull(text, &end, 10);
    if (errno == ERANGE || text == end || *end != '\0' || parsed == 0 ||
        parsed > max_value) {
        return false;
    }
    value = static_cast<std::size_t>(parsed);
    return static_cast<unsigned long long>(value) == parsed;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        std::size_t items = kDefaultItems;
        std::size_t runs = kDefaultRuns;
        for (int i = 1; i < argc; ++i) {
            if (std::string_view(argv[i]) == "--items" && i + 1 < argc) {
                if (!parse_size(argv[++i], items, kMaxItems)) {
                    std::fprintf(stderr, "Invalid --items value (must be 1..%zu)\n",
                                 kMaxItems);
                    return EXIT_FAILURE;
                }
            } else if (std::string_view(argv[i]) == "--runs" && i + 1 < argc) {
                if (!parse_size(argv[++i], runs, kMaxRuns)) {
                    std::fprintf(stderr, "Invalid --runs value (must be 1..%zu)\n",
                                 kMaxRuns);
                    return EXIT_FAILURE;
                }
            } else if (std::string_view(argv[i]) == "--help") {
                std::printf("Usage: benchmark [--items N (1..%zu)] [--runs N (1..%zu)]\n",
                            kMaxItems, kMaxRuns);
                return EXIT_SUCCESS;
            } else {
                std::fprintf(stderr, "Unknown or incomplete argument: %s\n", argv[i]);
                return EXIT_FAILURE;
            }
        }

        print_build_info();
        std::printf("Throughput: %zu items x %zu measured runs (+ warm-up), capacity %zu\n\n",
                    items, runs, kQueueCapacity - 1);
        bool all_ok = true;
        all_ok = benchmark_throughput<lfq::SPSCQueue<std::size_t, kQueueCapacity>>(
                     "atomic SPSC ring", items, runs) &&
                 all_ok;
        all_ok = benchmark_throughput<lfq::MutexRingQueue<std::size_t, kQueueCapacity>>(
                     "bounded mutex ring", items, runs) &&
                 all_ok;

        std::puts("\nRound-trip latency (not one-way queue latency):");
        all_ok = benchmark_round_trip_latency<lfq::SPSCQueue<std::uint64_t, kLatencyCapacity>>(
                     "atomic SPSC ring") &&
                 all_ok;
        all_ok = benchmark_round_trip_latency<lfq::MutexRingQueue<std::uint64_t, kLatencyCapacity>>(
                     "bounded mutex ring") &&
                 all_ok;
        return all_ok ? EXIT_SUCCESS : EXIT_FAILURE;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Benchmark failed with exception: %s\n", e.what());
        return EXIT_FAILURE;
    } catch (...) {
        std::fprintf(stderr, "Benchmark failed with unknown exception\n");
        return EXIT_FAILURE;
    }
}
