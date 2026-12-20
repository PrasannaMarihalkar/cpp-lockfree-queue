#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "mutex_queue.hpp"
#include "phase3_benchmark_support.hpp"
#include "spsc_queue.hpp"

namespace {

using phase3::BatchedMutexRingQueue;
using phase3::Clock;
using phase3::Payload;
using phase3::StopAndJoinGuard;
using phase3::detect_environment;
using phase3::iso_timestamp_utc;
using phase3::nearest_rank_percentile;
using phase3::pin_current_thread_to_cpu;

constexpr std::size_t kThroughputCapacity = 1U << 16;  // usable 65,535
constexpr std::size_t kLatencyCapacity = 1024;         // usable 1,023
constexpr std::size_t kMaxItems = 1'000'000'000;
constexpr std::size_t kMaxRuns = 100;
constexpr std::size_t kMaxLatencyIters = 2'000'000;

struct Config {
    std::string mode = "unrestricted";  // unrestricted | taskset | per-thread
    int producer_cpu = -1;
    int consumer_cpu = -1;
    std::string payload = "all";        // 8 | 64 | 256 | all
    std::string queue = "all";          // spsc | mutex | batched | all
    std::string batch = "all";          // 1 | 4 | 16 | 64 | all
    std::size_t items = 5'000'000;
    std::size_t runs = 5;
    std::size_t latency_iters = 100'000;
    std::size_t latency_warmup = 10'000;
    std::string experiment_id = "phase3";
    std::size_t invocation_id = 1;
    std::string csv_path;
    bool smoke = false;
};

struct CsvRow {
    std::string timestamp;
    std::string experiment_id;
    std::string environment;
    std::string execution_mode;
    std::string producer_cpu;
    std::string consumer_cpu;
    std::size_t payload_bytes{};
    std::string queue_type;
    std::size_t batch_size{};
    std::size_t invocation_id{};
    std::size_t repetition_id{};
    std::size_t items{};
    std::size_t usable_capacity{};
    double throughput_items_per_second{};
    double lock_acquisitions_per_item{};
    long long rt_median_ns{};
    long long rt_p99_ns{};
    long long rt_p999_ns{};
    bool sequence_verified{};
    int exit_code{};
};

void write_csv_row(const std::string& path, const CsvRow& r) {
    if (path.empty()) return;
    bool exists = false;
    {
        std::ifstream check(path);
        exists = check.good() && check.peek() != std::ifstream::traits_type::eof();
    }
    std::ofstream out(path, std::ios::app);
    if (!out) {
        std::fprintf(stderr, "ERROR: Failed to open CSV file for append: %s\n", path.c_str());
        return;
    }
    if (!exists) {
        out << "timestamp,experiment_id,environment,execution_mode,producer_cpu,consumer_cpu,"
               "payload_bytes,queue_type,batch_size,invocation_id,repetition_id,items,"
               "usable_capacity,throughput_items_per_second,lock_acquisitions_per_item,"
               "round_trip_median_ns,round_trip_p99_ns,round_trip_p999_ns,"
               "sequence_verified,exit_code\n";
    }
    out << r.timestamp << ',' << r.experiment_id << ',' << r.environment << ','
        << r.execution_mode << ',' << r.producer_cpu << ',' << r.consumer_cpu << ','
        << r.payload_bytes << ',' << r.queue_type << ',' << r.batch_size << ','
        << r.invocation_id << ',' << r.repetition_id << ',' << r.items << ','
        << r.usable_capacity << ',' << r.throughput_items_per_second << ','
        << r.lock_acquisitions_per_item << ',' << r.rt_median_ns << ','
        << r.rt_p99_ns << ',' << r.rt_p999_ns << ','
        << (r.sequence_verified ? "true" : "false") << ',' << r.exit_code << '\n';
}

struct WorkerMetrics {
    double items_per_second{};
    double lock_acquisitions_per_item{};
    bool verified{false};
};

// Runs a single-element throughput pass for SPSCQueue or MutexRingQueue.
template <typename Queue, typename T>
WorkerMetrics run_single_throughput(Queue& queue, std::size_t item_count,
                                    const Config& cfg, double locks_per_item) {
    std::atomic<unsigned> ready{0};
    std::atomic<bool> start{false};
    std::atomic<bool> stop{false};
    std::atomic<bool> verified{true};
    std::exception_ptr prod_err;
    std::exception_ptr cons_err;
    std::string prod_pin_err, cons_pin_err;
    std::string prod_mask, cons_mask;
    Clock::time_point finished{};

    std::thread producer([&] {
        try {
            if (cfg.mode == "per-thread") {
                if (!pin_current_thread_to_cpu(cfg.producer_cpu, prod_mask, prod_pin_err)) {
                    stop.store(true, std::memory_order_release);
                    ready.fetch_add(1, std::memory_order_release);
                    return;
                }
            }
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            for (std::uint64_t seq = 0; seq < item_count; ++seq) {
                T item(seq);
                while (!queue.try_push(item)) {
                    if (stop.load(std::memory_order_acquire)) return;
                    std::this_thread::yield();
                }
            }
        } catch (...) {
            prod_err = std::current_exception();
            stop.store(true, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
        }
    });
    StopAndJoinGuard join_prod{stop, producer};

    std::thread consumer([&] {
        try {
            if (cfg.mode == "per-thread") {
                if (!pin_current_thread_to_cpu(cfg.consumer_cpu, cons_mask, cons_pin_err)) {
                    stop.store(true, std::memory_order_release);
                    ready.fetch_add(1, std::memory_order_release);
                    return;
                }
            }
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            T out{};
            for (std::uint64_t expected = 0; expected < item_count; ++expected) {
                while (!queue.try_pop(out)) {
                    if (stop.load(std::memory_order_acquire)) return;
                    std::this_thread::yield();
                }
                if (out.sequence() != expected) {
                    verified.store(false, std::memory_order_relaxed);
                }
            }
            finished = Clock::now();
        } catch (...) {
            cons_err = std::current_exception();
            stop.store(true, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
        }
    });
    StopAndJoinGuard join_cons{stop, consumer};

    while (ready.load(std::memory_order_acquire) < 2 &&
           !stop.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    if (stop.load(std::memory_order_acquire)) {
        if (producer.joinable()) producer.join();
        if (consumer.joinable()) consumer.join();
        if (prod_err) std::rethrow_exception(prod_err);
        if (cons_err) std::rethrow_exception(cons_err);
        if (!prod_pin_err.empty()) throw std::runtime_error("Producer pin error: " + prod_pin_err);
        if (!cons_pin_err.empty()) throw std::runtime_error("Consumer pin error: " + cons_pin_err);
    }

    const auto started = Clock::now();
    start.store(true, std::memory_order_release);

    if (producer.joinable()) producer.join();
    if (consumer.joinable()) consumer.join();
    if (prod_err) std::rethrow_exception(prod_err);
    if (cons_err) std::rethrow_exception(cons_err);

    const double secs = std::chrono::duration<double>(finished - started).count();
    return {static_cast<double>(item_count) / secs,
            locks_per_item,
            verified.load(std::memory_order_relaxed)};
}

// Runs a batched mutex throughput pass with fixed batch size B.
template <typename T>
WorkerMetrics run_batched_throughput(BatchedMutexRingQueue<T, kThroughputCapacity>& queue,
                                     std::size_t item_count, std::size_t batch_size,
                                     const Config& cfg) {
    std::atomic<unsigned> ready{0};
    std::atomic<bool> start{false};
    std::atomic<bool> stop{false};
    std::atomic<bool> verified{true};
    std::atomic<std::uint64_t> prod_locks{0};
    std::atomic<std::uint64_t> cons_locks{0};
    std::exception_ptr prod_err;
    std::exception_ptr cons_err;
    std::string prod_pin_err, cons_pin_err;
    std::string prod_mask, cons_mask;
    Clock::time_point finished{};

    std::thread producer([&] {
        try {
            if (cfg.mode == "per-thread") {
                if (!pin_current_thread_to_cpu(cfg.producer_cpu, prod_mask, prod_pin_err)) {
                    stop.store(true, std::memory_order_release);
                    ready.fetch_add(1, std::memory_order_release);
                    return;
                }
            }
            std::vector<T> buf(batch_size);
            std::uint64_t locks = 0;
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            std::uint64_t seq = 0;
            while (seq < item_count) {
                const std::size_t want = std::min(batch_size, item_count - static_cast<std::size_t>(seq));
                for (std::size_t i = 0; i < want; ++i) {
                    buf[i] = T(seq + i);
                }
                std::size_t pushed = 0;
                while (pushed < want) {
                    const std::size_t n = queue.try_push_batch(buf.data() + pushed, want - pushed);
                    ++locks;
                    pushed += n;
                    if (n == 0) {
                        if (stop.load(std::memory_order_acquire)) return;
                        std::this_thread::yield();
                    }
                }
                seq += want;
            }
            prod_locks.store(locks, std::memory_order_relaxed);
        } catch (...) {
            prod_err = std::current_exception();
            stop.store(true, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
        }
    });
    StopAndJoinGuard join_prod{stop, producer};

    std::thread consumer([&] {
        try {
            if (cfg.mode == "per-thread") {
                if (!pin_current_thread_to_cpu(cfg.consumer_cpu, cons_mask, cons_pin_err)) {
                    stop.store(true, std::memory_order_release);
                    ready.fetch_add(1, std::memory_order_release);
                    return;
                }
            }
            std::vector<T> buf(batch_size);
            std::uint64_t locks = 0;
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            std::uint64_t expected = 0;
            while (expected < item_count) {
                const std::size_t want = std::min(batch_size, item_count - static_cast<std::size_t>(expected));
                const std::size_t got = queue.try_pop_batch(buf.data(), want);
                ++locks;
                if (got == 0) {
                    if (stop.load(std::memory_order_acquire)) return;
                    std::this_thread::yield();
                    continue;
                }
                for (std::size_t i = 0; i < got; ++i) {
                    if (buf[i].sequence() != expected) {
                        verified.store(false, std::memory_order_relaxed);
                    }
                    ++expected;
                }
            }
            finished = Clock::now();
            cons_locks.store(locks, std::memory_order_relaxed);
        } catch (...) {
            cons_err = std::current_exception();
            stop.store(true, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
        }
    });
    StopAndJoinGuard join_cons{stop, consumer};

    while (ready.load(std::memory_order_acquire) < 2 &&
           !stop.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    if (stop.load(std::memory_order_acquire)) {
        if (producer.joinable()) producer.join();
        if (consumer.joinable()) consumer.join();
        if (prod_err) std::rethrow_exception(prod_err);
        if (cons_err) std::rethrow_exception(cons_err);
        if (!prod_pin_err.empty()) throw std::runtime_error("Producer pin error: " + prod_pin_err);
        if (!cons_pin_err.empty()) throw std::runtime_error("Consumer pin error: " + cons_pin_err);
    }

    const auto started = Clock::now();
    start.store(true, std::memory_order_release);

    if (producer.joinable()) producer.join();
    if (consumer.joinable()) consumer.join();
    if (prod_err) std::rethrow_exception(prod_err);
    if (cons_err) std::rethrow_exception(cons_err);

    const double secs = std::chrono::duration<double>(finished - started).count();
    const double total_locks = static_cast<double>(
        prod_locks.load(std::memory_order_relaxed) + cons_locks.load(std::memory_order_relaxed));
    return {static_cast<double>(item_count) / secs,
            total_locks / static_cast<double>(item_count),
            verified.load(std::memory_order_relaxed)};
}

struct LatencyMetrics {
    long long median_ns{};
    long long p99_ns{};
    long long p999_ns{};
    bool verified{false};
};

// Single-element ping-pong round-trip latency (NOT one-way).
template <typename Queue, typename T>
LatencyMetrics run_single_latency(const Config& cfg) {
    Queue outbound;
    Queue inbound;
    const std::size_t total = cfg.latency_warmup + cfg.latency_iters;
    std::vector<long long> samples;
    samples.reserve(cfg.latency_iters);

    std::atomic<unsigned> ready{0};
    std::atomic<bool> start{false};
    std::atomic<bool> stop{false};
    std::atomic<bool> verified{true};
    std::exception_ptr resp_err;
    std::string prod_pin_err, resp_pin_err;
    std::string prod_mask, resp_mask;

    if (cfg.mode == "per-thread") {
        if (!pin_current_thread_to_cpu(cfg.producer_cpu, prod_mask, prod_pin_err)) {
            throw std::runtime_error("Initiator pin error: " + prod_pin_err);
        }
    }

    std::thread responder([&] {
        try {
            if (cfg.mode == "per-thread") {
                if (!pin_current_thread_to_cpu(cfg.consumer_cpu, resp_mask, resp_pin_err)) {
                    stop.store(true, std::memory_order_release);
                    ready.fetch_add(1, std::memory_order_release);
                    return;
                }
            }
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            T token{};
            for (std::size_t i = 0; i < total; ++i) {
                while (!outbound.try_pop(token)) {
                    if (stop.load(std::memory_order_acquire)) return;
                }
                while (!inbound.try_push(token)) {
                    if (stop.load(std::memory_order_acquire)) return;
                }
            }
        } catch (...) {
            resp_err = std::current_exception();
            stop.store(true, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
        }
    });
    StopAndJoinGuard join_resp{stop, responder};

    while (ready.load(std::memory_order_acquire) < 1 &&
           !stop.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    if (!resp_pin_err.empty()) throw std::runtime_error("Responder pin error: " + resp_pin_err);

    start.store(true, std::memory_order_release);
    T echoed{};
    for (std::size_t i = 0; i < total; ++i) {
        if (stop.load(std::memory_order_acquire)) break;
        const T token(static_cast<std::uint64_t>(i));
        const auto t0 = Clock::now();
        while (!outbound.try_push(token)) {
            if (stop.load(std::memory_order_acquire)) break;
        }
        while (!inbound.try_pop(echoed)) {
            if (stop.load(std::memory_order_acquire)) break;
        }
        const auto t1 = Clock::now();
        if (echoed.sequence() != token.sequence()) {
            verified.store(false, std::memory_order_relaxed);
        }
        if (i >= cfg.latency_warmup) {
            samples.push_back(
                std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        }
    }
    if (responder.joinable()) responder.join();
    if (resp_err) std::rethrow_exception(resp_err);

    std::sort(samples.begin(), samples.end());
    const bool ok = verified.load(std::memory_order_relaxed) &&
                    samples.size() == cfg.latency_iters;
    return {nearest_rank_percentile(samples, 0.50),
            nearest_rank_percentile(samples, 0.99),
            nearest_rank_percentile(samples, 0.999),
            ok};
}

// Batched mutex ping-pong latency: measures full batch-of-B round trip
// (explicitly NOT per-element single-item latency).
template <typename T>
LatencyMetrics run_batched_latency(std::size_t batch_size, const Config& cfg) {
    BatchedMutexRingQueue<T, kLatencyCapacity> outbound;
    BatchedMutexRingQueue<T, kLatencyCapacity> inbound;
    const std::size_t iters = std::max<std::size_t>(100, cfg.latency_iters / std::min<std::size_t>(batch_size, 16));
    const std::size_t warmup = std::max<std::size_t>(20, cfg.latency_warmup / std::min<std::size_t>(batch_size, 16));
    const std::size_t total = warmup + iters;
    std::vector<long long> samples;
    samples.reserve(iters);

    std::atomic<unsigned> ready{0};
    std::atomic<bool> start{false};
    std::atomic<bool> stop{false};
    std::atomic<bool> verified{true};
    std::exception_ptr resp_err;
    std::string prod_pin_err, resp_pin_err;
    std::string prod_mask, resp_mask;

    if (cfg.mode == "per-thread") {
        if (!pin_current_thread_to_cpu(cfg.producer_cpu, prod_mask, prod_pin_err)) {
            throw std::runtime_error("Initiator pin error: " + prod_pin_err);
        }
    }

    std::thread responder([&] {
        try {
            if (cfg.mode == "per-thread") {
                if (!pin_current_thread_to_cpu(cfg.consumer_cpu, resp_mask, resp_pin_err)) {
                    stop.store(true, std::memory_order_release);
                    ready.fetch_add(1, std::memory_order_release);
                    return;
                }
            }
            std::vector<T> buf(batch_size);
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            for (std::size_t i = 0; i < total; ++i) {
                std::size_t got = 0;
                while (got < batch_size) {
                    got += outbound.try_pop_batch(buf.data() + got, batch_size - got);
                    if (stop.load(std::memory_order_acquire)) return;
                }
                std::size_t pushed = 0;
                while (pushed < batch_size) {
                    pushed += inbound.try_push_batch(buf.data() + pushed, batch_size - pushed);
                    if (stop.load(std::memory_order_acquire)) return;
                }
            }
        } catch (...) {
            resp_err = std::current_exception();
            stop.store(true, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
        }
    });
    StopAndJoinGuard join_resp{stop, responder};

    while (ready.load(std::memory_order_acquire) < 1 &&
           !stop.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    if (!resp_pin_err.empty()) throw std::runtime_error("Responder pin error: " + resp_pin_err);

    std::vector<T> send_buf(batch_size);
    std::vector<T> recv_buf(batch_size);
    start.store(true, std::memory_order_release);
    for (std::size_t i = 0; i < total; ++i) {
        if (stop.load(std::memory_order_acquire)) break;
        const std::uint64_t base = static_cast<std::uint64_t>(i * batch_size);
        for (std::size_t j = 0; j < batch_size; ++j) send_buf[j] = T(base + j);

        const auto t0 = Clock::now();
        std::size_t pushed = 0;
        while (pushed < batch_size) {
            pushed += outbound.try_push_batch(send_buf.data() + pushed, batch_size - pushed);
            if (stop.load(std::memory_order_acquire)) break;
        }
        std::size_t got = 0;
        while (got < batch_size) {
            got += inbound.try_pop_batch(recv_buf.data() + got, batch_size - got);
            if (stop.load(std::memory_order_acquire)) break;
        }
        const auto t1 = Clock::now();
        for (std::size_t j = 0; j < batch_size; ++j) {
            if (recv_buf[j].sequence() != base + j) {
                verified.store(false, std::memory_order_relaxed);
            }
        }
        if (i >= warmup) {
            samples.push_back(
                std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        }
    }
    if (responder.joinable()) responder.join();
    if (resp_err) std::rethrow_exception(resp_err);

    std::sort(samples.begin(), samples.end());
    const bool ok = verified.load(std::memory_order_relaxed) && samples.size() == iters;
    return {nearest_rank_percentile(samples, 0.50),
            nearest_rank_percentile(samples, 0.99),
            nearest_rank_percentile(samples, 0.999),
            ok};
}

template <std::size_t Bytes>
bool run_payload_suite(const Config& cfg, const std::string& env) {
    using T = Payload<Bytes>;
    const std::string pcpu = cfg.producer_cpu >= 0 ? std::to_string(cfg.producer_cpu) : "auto";
    const std::string ccpu = cfg.consumer_cpu >= 0 ? std::to_string(cfg.consumer_cpu) : "auto";
    bool all_ok = true;

    const auto run_queue_tp_lat = [&](const std::string& qname, std::size_t bsize) {
        std::printf("\n[payload=%zuB queue=%s batch=%zu mode=%s pcpu=%s ccpu=%s]\n",
                    Bytes, qname.c_str(), bsize, cfg.mode.c_str(), pcpu.c_str(), ccpu.c_str());

        // Warm-up (validated, excluded from CSV)
        const std::size_t warm_items = std::max<std::size_t>(10'000, cfg.items / 20);
        WorkerMetrics warm{};
        if (qname == "spsc") {
            lfq::SPSCQueue<T, kThroughputCapacity> q;
            warm = run_single_throughput<decltype(q), T>(q, warm_items, cfg, 0.0);
        } else if (qname == "mutex") {
            lfq::MutexRingQueue<T, kThroughputCapacity> q;
            warm = run_single_throughput<decltype(q), T>(q, warm_items, cfg, 2.0);
        } else {
            BatchedMutexRingQueue<T, kThroughputCapacity> q;
            warm = run_batched_throughput<T>(q, warm_items, bsize, cfg);
        }
        if (!warm.verified) {
            std::fprintf(stderr, "ERROR: warm-up verification FAILED for %s payload=%zu batch=%zu\n",
                         qname.c_str(), Bytes, bsize);
            all_ok = false;
            return;
        }

        // Round-trip latency
        LatencyMetrics lat{};
        if (qname == "spsc") {
            lat = run_single_latency<lfq::SPSCQueue<T, kLatencyCapacity>, T>(cfg);
        } else if (qname == "mutex") {
            lat = run_single_latency<lfq::MutexRingQueue<T, kLatencyCapacity>, T>(cfg);
        } else {
            lat = run_batched_latency<T>(bsize, cfg);
        }
        std::printf("  RT latency (%s): median=%lld ns | p99=%lld ns | p99.9=%lld ns | %s\n",
                    qname == "batched_mutex" ? "full-batch" : "single-item",
                    lat.median_ns, lat.p99_ns, lat.p999_ns, lat.verified ? "verified" : "FAILED");
        all_ok = all_ok && lat.verified;

        // Measured throughput repetitions
        for (std::size_t rep = 1; rep <= cfg.runs; ++rep) {
            WorkerMetrics wm{};
            if (qname == "spsc") {
                lfq::SPSCQueue<T, kThroughputCapacity> q;
                wm = run_single_throughput<decltype(q), T>(q, cfg.items, cfg, 0.0);
            } else if (qname == "mutex") {
                lfq::MutexRingQueue<T, kThroughputCapacity> q;
                wm = run_single_throughput<decltype(q), T>(q, cfg.items, cfg, 2.0);
            } else {
                BatchedMutexRingQueue<T, kThroughputCapacity> q;
                wm = run_batched_throughput<T>(q, cfg.items, bsize, cfg);
            }
            all_ok = all_ok && wm.verified;
            std::printf("  rep %zu/%zu: %10.2f M items/s | locks/item=%.4f | %s\n",
                        rep, cfg.runs, wm.items_per_second / 1.0e6,
                        wm.lock_acquisitions_per_item, wm.verified ? "verified" : "FAILED");

            CsvRow row;
            row.timestamp = iso_timestamp_utc();
            row.experiment_id = cfg.experiment_id;
            row.environment = env;
            row.execution_mode = cfg.mode;
            row.producer_cpu = pcpu;
            row.consumer_cpu = ccpu;
            row.payload_bytes = Bytes;
            row.queue_type = qname;
            row.batch_size = bsize;
            row.invocation_id = cfg.invocation_id;
            row.repetition_id = rep;
            row.items = cfg.items;
            row.usable_capacity = kThroughputCapacity - 1;
            row.throughput_items_per_second = wm.items_per_second;
            row.lock_acquisitions_per_item = wm.lock_acquisitions_per_item;
            row.rt_median_ns = (rep == 1) ? lat.median_ns : 0;
            row.rt_p99_ns = (rep == 1) ? lat.p99_ns : 0;
            row.rt_p999_ns = (rep == 1) ? lat.p999_ns : 0;
            row.sequence_verified = wm.verified && lat.verified;
            row.exit_code = (wm.verified && lat.verified) ? 0 : 1;
            write_csv_row(cfg.csv_path, row);
        }
    };

    if (cfg.queue == "all" || cfg.queue == "spsc") {
        run_queue_tp_lat("spsc", 1);
    }
    if (cfg.queue == "all" || cfg.queue == "mutex") {
        run_queue_tp_lat("mutex", 1);
    }
    if (cfg.queue == "all" || cfg.queue == "batched") {
        for (std::size_t b : {std::size_t{1}, std::size_t{4}, std::size_t{16}, std::size_t{64}}) {
            if (cfg.batch == "all" || std::to_string(b) == cfg.batch) {
                run_queue_tp_lat("batched_mutex", b);
            }
        }
    }
    return all_ok;
}

bool parse_size(const std::string& text, std::size_t& out, std::size_t max_val) {
    if (text.empty() || text[0] == '-') return false;
    char* end = nullptr;
    errno = 0;
    const unsigned long long v = std::strtoull(text.c_str(), &end, 10);
    if (errno == ERANGE || end == text.c_str() || *end != '\0' || v == 0 || v > max_val) {
        return false;
    }
    out = static_cast<std::size_t>(v);
    return true;
}

bool parse_int(const std::string& text, int& out) {
    if (text.empty()) return false;
    char* end = nullptr;
    errno = 0;
    const long v = std::strtol(text.c_str(), &end, 10);
    if (errno == ERANGE || end == text.c_str() || *end != '\0' || v < 0 || v > 1023) {
        return false;
    }
    out = static_cast<int>(v);
    return true;
}

std::string flag_value(std::string_view arg, std::string_view prefix, bool& matched) {
    if (arg.substr(0, prefix.size()) == prefix) {
        matched = true;
        return std::string(arg.substr(prefix.size()));
    }
    matched = false;
    return {};
}

}  // namespace

int main(int argc, char** argv) {
    try {
        Config cfg;
        for (int i = 1; i < argc; ++i) {
            std::string_view a(argv[i]);
            bool m = false;
            std::string v;
            if (a == "--help" || a == "-h") {
                std::puts(
                    "Usage: phase3_benchmark [options]\n"
                    "  --mode=unrestricted|taskset|per-thread\n"
                    "  --producer-cpu=N  --consumer-cpu=N  (required for per-thread)\n"
                    "  --payload=8|64|256|all\n"
                    "  --queue=spsc|mutex|batched|all\n"
                    "  --batch=1|4|16|64|all\n"
                    "  --items=N         (1..1000000000)\n"
                    "  --runs=N          (1..100)\n"
                    "  --latency-iters=N (100..2000000)\n"
                    "  --experiment-id=STR  --invocation=N  --csv=PATH  --smoke");
                return EXIT_SUCCESS;
            } else if (a == "--smoke") {
                cfg.smoke = true;
                cfg.items = 100'000;
                cfg.runs = 2;
                cfg.latency_iters = 5'000;
                cfg.latency_warmup = 1'000;
            } else if ((v = flag_value(a, "--mode=", m)), m) {
                cfg.mode = v;
            } else if ((v = flag_value(a, "--producer-cpu=", m)), m) {
                if (!parse_int(v, cfg.producer_cpu)) throw std::invalid_argument("Invalid --producer-cpu");
            } else if ((v = flag_value(a, "--consumer-cpu=", m)), m) {
                if (!parse_int(v, cfg.consumer_cpu)) throw std::invalid_argument("Invalid --consumer-cpu");
            } else if ((v = flag_value(a, "--payload=", m)), m) {
                cfg.payload = v;
            } else if ((v = flag_value(a, "--queue=", m)), m) {
                cfg.queue = v;
            } else if ((v = flag_value(a, "--batch=", m)), m) {
                cfg.batch = v;
            } else if ((v = flag_value(a, "--items=", m)), m) {
                if (!parse_size(v, cfg.items, kMaxItems)) throw std::invalid_argument("Invalid --items");
            } else if ((v = flag_value(a, "--runs=", m)), m) {
                if (!parse_size(v, cfg.runs, kMaxRuns)) throw std::invalid_argument("Invalid --runs");
            } else if ((v = flag_value(a, "--latency-iters=", m)), m) {
                if (!parse_size(v, cfg.latency_iters, kMaxLatencyIters) || cfg.latency_iters < 100) {
                    throw std::invalid_argument("Invalid --latency-iters (100..2000000)");
                }
            } else if ((v = flag_value(a, "--experiment-id=", m)), m) {
                cfg.experiment_id = v;
            } else if ((v = flag_value(a, "--invocation=", m)), m) {
                if (!parse_size(v, cfg.invocation_id, 10000)) throw std::invalid_argument("Invalid --invocation");
            } else if ((v = flag_value(a, "--csv=", m)), m) {
                cfg.csv_path = v;
            } else {
                std::fprintf(stderr, "Unknown argument: %s\n", argv[i]);
                return EXIT_FAILURE;
            }
        }

        if (cfg.mode != "unrestricted" && cfg.mode != "taskset" && cfg.mode != "per-thread") {
            throw std::invalid_argument("Invalid --mode: " + cfg.mode);
        }
        if (cfg.mode == "per-thread") {
            if (cfg.producer_cpu < 0 || cfg.consumer_cpu < 0) {
                throw std::invalid_argument("--mode=per-thread requires --producer-cpu and --consumer-cpu");
            }
            if (cfg.producer_cpu == cfg.consumer_cpu) {
                throw std::invalid_argument("--producer-cpu and --consumer-cpu must differ");
            }
        }

        const std::string env = detect_environment();
        std::printf("Phase 3 Benchmark | env=%s | mode=%s | items=%zu | runs=%zu | lat_iters=%zu | usable_cap=%zu\n",
                    env.c_str(), cfg.mode.c_str(), cfg.items, cfg.runs,
                    cfg.latency_iters, kThroughputCapacity - 1);
#if defined(__GNUC__) && !defined(__clang__)
        std::printf("Compiler: GCC %s | C++: %ld\n", __VERSION__, static_cast<long>(__cplusplus));
#elif defined(__clang__)
        std::printf("Compiler: Clang %s | C++: %ld\n", __clang_version__, static_cast<long>(__cplusplus));
#endif

        bool ok = true;
        if (cfg.payload == "all" || cfg.payload == "8") ok = run_payload_suite<8>(cfg, env) && ok;
        if (cfg.payload == "all" || cfg.payload == "64") ok = run_payload_suite<64>(cfg, env) && ok;
        if (cfg.payload == "all" || cfg.payload == "256") ok = run_payload_suite<256>(cfg, env) && ok;
        return ok ? EXIT_SUCCESS : EXIT_FAILURE;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ERROR: %s\n", e.what());
        return EXIT_FAILURE;
    } catch (...) {
        std::fprintf(stderr, "ERROR: unknown exception\n");
        return EXIT_FAILURE;
    }
}
