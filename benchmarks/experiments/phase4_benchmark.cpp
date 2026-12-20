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
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "direct_batch_mutex_queue.hpp"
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
using phase4::DirectBatchMutexRingQueue;

constexpr std::size_t kCapacity = 1U << 16;  // usable 65,535
constexpr std::size_t kMaxItems = 1'000'000'000;
constexpr std::size_t kMaxRuns = 100;

struct Config {
    std::string mode = "unrestricted";  // unrestricted | per-thread
    int producer_cpu = -1;
    int consumer_cpu = -1;
    std::string payload = "all";        // 8 | 64 | 256 | all
    std::string queue = "all";          // spsc | mutex | staged | direct | all
    std::string batch = "all";          // 1 | 4 | 16 | 64 | all
    std::size_t items = 5'000'000;
    std::size_t runs = 5;
    std::size_t latency_samples = 100'000;
    std::string experiment_id = "phase4";
    std::size_t invocation_id = 1;
    std::string csv_path;
    bool smoke = false;
};

struct ThroughputMetrics {
    double items_per_sec{};
    std::uint64_t prod_locks{};
    std::uint64_t cons_locks{};
    double batch_occupancy{};
    bool verified{false};
};

struct LatencyMetrics {
    std::string batch_service_median_ns;   // blank if N/A
    std::string residence_median_ns;
    std::string residence_p99_ns;
    std::string residence_p999_ns;
    bool verified{true};
};

void append_csv(const std::string& path, const Config& cfg, const std::string& env,
                std::size_t payload_bytes, const std::string& qtype,
                std::size_t batch_size, std::size_t rep,
                const ThroughputMetrics& tp, const LatencyMetrics& lat) {
    if (path.empty()) return;
    bool has_content = false;
    {
        std::ifstream chk(path);
        has_content = chk.good() && chk.peek() != std::ifstream::traits_type::eof();
    }
    std::ofstream out(path, std::ios::app);
    if (!out) {
        std::fprintf(stderr, "ERROR: cannot open CSV: %s\n", path.c_str());
        return;
    }
    if (!has_content) {
        out << "timestamp,experiment_id,environment,execution_mode,producer_cpu,consumer_cpu,"
               "payload_bytes,queue_type,batch_size,invocation_id,repetition_id,"
               "items_transferred,usable_capacity,throughput_items_per_second,"
               "batch_service_median_ns,item_residence_median_ns,item_residence_p99_ns,"
               "item_residence_p999_ns,producer_lock_acquisitions,consumer_lock_acquisitions,"
               "lock_acquisitions_per_item,batch_occupancy,sequence_verified,exit_code\n";
    }
    const std::string pcpu = cfg.producer_cpu >= 0 ? std::to_string(cfg.producer_cpu) : "auto";
    const std::string ccpu = cfg.consumer_cpu >= 0 ? std::to_string(cfg.consumer_cpu) : "auto";
    const double locks_per_item =
        static_cast<double>(tp.prod_locks + tp.cons_locks) / static_cast<double>(cfg.items);
    const bool ok = tp.verified && lat.verified;
    out << iso_timestamp_utc() << ',' << cfg.experiment_id << ',' << env << ','
        << cfg.mode << ',' << pcpu << ',' << ccpu << ','
        << payload_bytes << ',' << qtype << ',' << batch_size << ','
        << cfg.invocation_id << ',' << rep << ','
        << cfg.items << ',' << (kCapacity - 1) << ',' << tp.items_per_sec << ','
        << (rep == 1 ? lat.batch_service_median_ns : "") << ','
        << (rep == 1 ? lat.residence_median_ns : "") << ','
        << (rep == 1 ? lat.residence_p99_ns : "") << ','
        << (rep == 1 ? lat.residence_p999_ns : "") << ','
        << tp.prod_locks << ',' << tp.cons_locks << ','
        << locks_per_item << ',' << tp.batch_occupancy << ','
        << (ok ? "true" : "false") << ',' << (ok ? 0 : 1) << '\n';
}

template <typename Queue, typename T>
ThroughputMetrics run_single_tp(Queue& q, std::size_t items, const Config& cfg,
                                bool is_mutex) {
    std::atomic<unsigned> ready{0};
    std::atomic<bool> start{false};
    std::atomic<bool> stop{false};
    std::atomic<bool> ok{true};
    std::exception_ptr pe, ce;
    std::string p_err, c_err, p_mask, c_mask;
    Clock::time_point finished{};

    std::thread prod([&] {
        try {
            if (cfg.mode == "per-thread" &&
                !pin_current_thread_to_cpu(cfg.producer_cpu, p_mask, p_err)) {
                stop.store(true, std::memory_order_release);
                ready.fetch_add(1, std::memory_order_release);
                return;
            }
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            for (std::uint64_t i = 0; i < items; ++i) {
                T item(i);
                while (!q.try_push(item)) {
                    if (stop.load(std::memory_order_acquire)) return;
                    std::this_thread::yield();
                }
            }
        } catch (...) {
            pe = std::current_exception();
            stop.store(true, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
        }
    });
    StopAndJoinGuard jp{stop, prod};

    std::thread cons([&] {
        try {
            if (cfg.mode == "per-thread" &&
                !pin_current_thread_to_cpu(cfg.consumer_cpu, c_mask, c_err)) {
                stop.store(true, std::memory_order_release);
                ready.fetch_add(1, std::memory_order_release);
                return;
            }
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            T out{};
            for (std::uint64_t i = 0; i < items; ++i) {
                while (!q.try_pop(out)) {
                    if (stop.load(std::memory_order_acquire)) return;
                    std::this_thread::yield();
                }
                if (out.sequence() != i) ok.store(false, std::memory_order_relaxed);
            }
            finished = Clock::now();
        } catch (...) {
            ce = std::current_exception();
            stop.store(true, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
        }
    });
    StopAndJoinGuard jc{stop, cons};

    while (ready.load(std::memory_order_acquire) < 2 && !stop.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    if (stop.load(std::memory_order_acquire)) {
        if (prod.joinable()) prod.join();
        if (cons.joinable()) cons.join();
        if (pe) std::rethrow_exception(pe);
        if (ce) std::rethrow_exception(ce);
        if (!p_err.empty()) throw std::runtime_error("Producer pin error: " + p_err);
        if (!c_err.empty()) throw std::runtime_error("Consumer pin error: " + c_err);
    }
    const auto t0 = Clock::now();
    start.store(true, std::memory_order_release);
    if (prod.joinable()) prod.join();
    if (cons.joinable()) cons.join();
    if (pe) std::rethrow_exception(pe);
    if (ce) std::rethrow_exception(ce);

    const double secs = std::chrono::duration<double>(finished - t0).count();
    const std::uint64_t lk = is_mutex ? static_cast<std::uint64_t>(items) : 0ULL;
    return {static_cast<double>(items) / secs, lk, lk, 1.0, ok.load(std::memory_order_relaxed)};
}

// Measures staged (Phase 3 BatchedMutexRingQueue with per-batch staging refill)
// or direct (DirectBatchMutexRingQueue with preallocated caller buffer &
// contiguous std::copy_n wraparound transfer).
template <typename BatchQ, typename T, bool DirectPrebuilt>
ThroughputMetrics run_batch_tp(BatchQ& q, std::size_t items, std::size_t bs, const Config& cfg) {
    std::atomic<unsigned> ready{0};
    std::atomic<bool> start{false};
    std::atomic<bool> stop{false};
    std::atomic<bool> ok{true};
    std::atomic<std::uint64_t> p_locks{0}, c_locks{0}, total_batches{0};
    std::exception_ptr pe, ce;
    std::string p_err, c_err, p_mask, c_mask;
    Clock::time_point finished{};

    std::thread prod([&] {
        try {
            if (cfg.mode == "per-thread" &&
                !pin_current_thread_to_cpu(cfg.producer_cpu, p_mask, p_err)) {
                stop.store(true, std::memory_order_release);
                ready.fetch_add(1, std::memory_order_release);
                return;
            }
            std::vector<T> buf(bs);
            if constexpr (DirectPrebuilt) {
                for (std::size_t i = 0; i < bs; ++i) buf[i] = T(static_cast<std::uint64_t>(i));
            }
            std::uint64_t locks = 0;
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            std::size_t sent = 0;
            std::size_t prod_wrap = 0;
            while (sent < items) {
                const std::size_t want = std::min(bs, items - sent);
                if constexpr (!DirectPrebuilt) {
                    for (std::size_t i = 0; i < want; ++i) {
                        buf[i] = T(static_cast<std::uint64_t>(sent + i));
                    }
                }
                std::size_t pushed = 0;
                while (pushed < want) {
                    const std::size_t offset = DirectPrebuilt ? prod_wrap : pushed;
                    const std::size_t avail = DirectPrebuilt ? std::min(want - pushed, bs - offset) : (want - pushed);
                    const std::size_t n = q.try_push_batch(buf.data() + offset, avail);
                    ++locks;
                    pushed += n;
                    if constexpr (DirectPrebuilt) {
                        prod_wrap += n;
                        if (prod_wrap >= bs) prod_wrap -= bs;
                    }
                    if (n == 0) {
                        if (stop.load(std::memory_order_acquire)) return;
                        std::this_thread::yield();
                    }
                }
                sent += want;
            }
            p_locks.store(locks, std::memory_order_relaxed);
        } catch (...) {
            pe = std::current_exception();
            stop.store(true, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
        }
    });
    StopAndJoinGuard jp{stop, prod};

    std::thread cons([&] {
        try {
            if (cfg.mode == "per-thread" &&
                !pin_current_thread_to_cpu(cfg.consumer_cpu, c_mask, c_err)) {
                stop.store(true, std::memory_order_release);
                ready.fetch_add(1, std::memory_order_release);
                return;
            }
            std::vector<T> buf(bs);
            std::uint64_t locks = 0, batches = 0;
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            std::size_t recvd = 0;
            std::size_t cons_wrap = 0;
            while (recvd < items) {
                const std::size_t want = std::min(bs, items - recvd);
                const std::size_t got = q.try_pop_batch(buf.data(), want);
                ++locks;
                if (got == 0) {
                    if (stop.load(std::memory_order_acquire)) return;
                    std::this_thread::yield();
                    continue;
                }
                ++batches;
                for (std::size_t i = 0; i < got; ++i) {
                    const std::uint64_t expected = DirectPrebuilt
                                                       ? static_cast<std::uint64_t>(cons_wrap)
                                                       : static_cast<std::uint64_t>(recvd + i);
                    if (buf[i].sequence() != expected) {
                        ok.store(false, std::memory_order_relaxed);
                    }
                    if constexpr (DirectPrebuilt) {
                        if (++cons_wrap == bs) cons_wrap = 0;
                    }
                }
                recvd += got;
            }
            finished = Clock::now();
            c_locks.store(locks, std::memory_order_relaxed);
            total_batches.store(batches, std::memory_order_relaxed);
        } catch (...) {
            ce = std::current_exception();
            stop.store(true, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
        }
    });
    StopAndJoinGuard jc{stop, cons};

    while (ready.load(std::memory_order_acquire) < 2 && !stop.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    if (stop.load(std::memory_order_acquire)) {
        if (prod.joinable()) prod.join();
        if (cons.joinable()) cons.join();
        if (pe) std::rethrow_exception(pe);
        if (ce) std::rethrow_exception(ce);
        if (!p_err.empty()) throw std::runtime_error("Producer pin error: " + p_err);
        if (!c_err.empty()) throw std::runtime_error("Consumer pin error: " + c_err);
    }
    const auto t0 = Clock::now();
    start.store(true, std::memory_order_release);
    if (prod.joinable()) prod.join();
    if (cons.joinable()) cons.join();
    if (pe) std::rethrow_exception(pe);
    if (ce) std::rethrow_exception(ce);

    const double secs = std::chrono::duration<double>(finished - t0).count();
    const std::uint64_t batches = total_batches.load(std::memory_order_relaxed);
    const double occ = batches > 0 ? static_cast<double>(items) / static_cast<double>(batches) : 0.0;
    return {static_cast<double>(items) / secs,
            p_locks.load(std::memory_order_relaxed),
            c_locks.load(std::memory_order_relaxed),
            occ,
            ok.load(std::memory_order_relaxed)};
}

// Measures Category 1 (batch service time: push+pop batch call without waiting)
// and Category 2 (per-item residence time: enqueue-ready timestamp to dequeue
// timestamp using preallocated timestamp vector, NOT including external arrivals).
template <typename BatchQ, typename T>
LatencyMetrics run_batch_latency(std::size_t bs, std::size_t target_items, const Config& cfg) {
    BatchQ q;
    const std::size_t n_batches = std::max<std::size_t>(200, target_items / bs);
    const std::size_t total_items = n_batches * bs;

    // Category 1: single-threaded uncontended batch service time (push+pop)
    std::vector<T> src(bs), dst(bs);
    for (std::size_t i = 0; i < bs; ++i) src[i] = T(static_cast<std::uint64_t>(i));
    std::vector<long long> svc_samples;
    svc_samples.reserve(n_batches);
    for (std::size_t b = 0; b < n_batches; ++b) {
        const auto t0 = Clock::now();
        const std::size_t p = q.try_push_batch(src.data(), bs);
        const std::size_t g = q.try_pop_batch(dst.data(), bs);
        const auto t1 = Clock::now();
        if (p != bs || g != bs) return {"", "", "", "", false};
        if (b >= n_batches / 10) {
            svc_samples.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        }
    }
    std::sort(svc_samples.begin(), svc_samples.end());
    const long long svc_med = nearest_rank_percentile(svc_samples, 0.50);

    // Category 2: concurrent per-item residence time (preallocated timestamp array)
    std::vector<Clock::time_point> enq_ts(total_items);
    std::vector<long long> res_samples;
    res_samples.reserve(total_items);
    std::atomic<bool> stop{false};
    std::atomic<unsigned> ready{0};
    std::atomic<bool> start{false};
    std::string p_err, c_err, p_mask, c_mask;
    std::exception_ptr pe, ce;

    std::thread prod([&] {
        try {
            if (cfg.mode == "per-thread" &&
                !pin_current_thread_to_cpu(cfg.producer_cpu, p_mask, p_err)) {
                stop.store(true, std::memory_order_release);
                ready.fetch_add(1, std::memory_order_release);
                return;
            }
            std::vector<T> buf(bs);
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            for (std::size_t b = 0; b < n_batches; ++b) {
                const std::size_t base = b * bs;
                const auto now = Clock::now();
                for (std::size_t i = 0; i < bs; ++i) {
                    buf[i] = T(static_cast<std::uint64_t>(base + i));
                    enq_ts[base + i] = now;
                }
                std::size_t pushed = 0;
                while (pushed < bs) {
                    pushed += q.try_push_batch(buf.data() + pushed, bs - pushed);
                    if (stop.load(std::memory_order_acquire)) return;
                }
            }
        } catch (...) {
            pe = std::current_exception();
            stop.store(true, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
        }
    });
    StopAndJoinGuard jp{stop, prod};

    std::thread cons([&] {
        try {
            if (cfg.mode == "per-thread" &&
                !pin_current_thread_to_cpu(cfg.consumer_cpu, c_mask, c_err)) {
                stop.store(true, std::memory_order_release);
                ready.fetch_add(1, std::memory_order_release);
                return;
            }
            std::vector<T> buf(bs);
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            std::size_t recvd = 0;
            while (recvd < total_items) {
                const std::size_t got = q.try_pop_batch(buf.data(), bs);
                if (got == 0) {
                    if (stop.load(std::memory_order_acquire)) return;
                    continue;
                }
                const auto now = Clock::now();
                for (std::size_t i = 0; i < got; ++i) {
                    const std::size_t idx = static_cast<std::size_t>(buf[i].sequence());
                    if (idx >= total_items / 10) {
                        res_samples.push_back(
                            std::chrono::duration_cast<std::chrono::nanoseconds>(now - enq_ts[idx]).count());
                    }
                }
                recvd += got;
            }
        } catch (...) {
            ce = std::current_exception();
            stop.store(true, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
        }
    });
    StopAndJoinGuard jc{stop, cons};

    while (ready.load(std::memory_order_acquire) < 2 && !stop.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    if (stop.load(std::memory_order_acquire)) {
        if (prod.joinable()) prod.join();
        if (cons.joinable()) cons.join();
        if (pe) std::rethrow_exception(pe);
        if (ce) std::rethrow_exception(ce);
        if (!p_err.empty()) throw std::runtime_error("Producer pin error: " + p_err);
        if (!c_err.empty()) throw std::runtime_error("Consumer pin error: " + c_err);
    }
    start.store(true, std::memory_order_release);
    if (prod.joinable()) prod.join();
    if (cons.joinable()) cons.join();
    if (pe) std::rethrow_exception(pe);
    if (ce) std::rethrow_exception(ce);

    std::sort(res_samples.begin(), res_samples.end());
    return {std::to_string(svc_med),
            std::to_string(nearest_rank_percentile(res_samples, 0.50)),
            std::to_string(nearest_rank_percentile(res_samples, 0.99)),
            std::to_string(nearest_rank_percentile(res_samples, 0.999)),
            true};
}

template <std::size_t Bytes>
bool run_payload(const Config& cfg, const std::string& env) {
    using T = Payload<Bytes>;
    bool all_ok = true;
    const std::size_t warm_items = std::max<std::size_t>(10'000, cfg.items / 20);

    auto run_one = [&](const std::string& qname, std::size_t bs) {
        std::printf("\n[payload=%zuB queue=%s batch=%zu mode=%s]\n",
                    Bytes, qname.c_str(), bs, cfg.mode.c_str());

        // Warm-up (validated)
        ThroughputMetrics w{};
        if (qname == "spsc") {
            lfq::SPSCQueue<T, kCapacity> q;
            w = run_single_tp<decltype(q), T>(q, warm_items, cfg, false);
        } else if (qname == "mutex") {
            lfq::MutexRingQueue<T, kCapacity> q;
            w = run_single_tp<decltype(q), T>(q, warm_items, cfg, true);
        } else if (qname == "staged_mutex") {
            BatchedMutexRingQueue<T, kCapacity> q;
            w = run_batch_tp<decltype(q), T, false>(q, warm_items, bs, cfg);
        } else {
            DirectBatchMutexRingQueue<T, kCapacity> q;
            w = run_batch_tp<decltype(q), T, true>(q, warm_items, bs, cfg);
        }
        if (!w.verified) {
            std::fprintf(stderr, "ERROR: warm-up failed for %s\n", qname.c_str());
            all_ok = false;
            return;
        }

        // Latency (recorded on rep 1)
        LatencyMetrics lat{};
        if (qname == "staged_mutex") {
            lat = run_batch_latency<BatchedMutexRingQueue<T, kCapacity>, T>(bs, cfg.latency_samples, cfg);
            std::printf("  svc_med=%s ns | item_res p50=%s p99=%s p99.9=%s ns\n",
                        lat.batch_service_median_ns.c_str(), lat.residence_median_ns.c_str(),
                        lat.residence_p99_ns.c_str(), lat.residence_p999_ns.c_str());
        } else if (qname == "direct_mutex") {
            lat = run_batch_latency<DirectBatchMutexRingQueue<T, kCapacity>, T>(bs, cfg.latency_samples, cfg);
            std::printf("  svc_med=%s ns | item_res p50=%s p99=%s p99.9=%s ns\n",
                        lat.batch_service_median_ns.c_str(), lat.residence_median_ns.c_str(),
                        lat.residence_p99_ns.c_str(), lat.residence_p999_ns.c_str());
        }
        all_ok = all_ok && lat.verified;

        for (std::size_t rep = 1; rep <= cfg.runs; ++rep) {
            ThroughputMetrics tp{};
            if (qname == "spsc") {
                lfq::SPSCQueue<T, kCapacity> q;
                tp = run_single_tp<decltype(q), T>(q, cfg.items, cfg, false);
            } else if (qname == "mutex") {
                lfq::MutexRingQueue<T, kCapacity> q;
                tp = run_single_tp<decltype(q), T>(q, cfg.items, cfg, true);
            } else if (qname == "staged_mutex") {
                BatchedMutexRingQueue<T, kCapacity> q;
                tp = run_batch_tp<decltype(q), T, false>(q, cfg.items, bs, cfg);
            } else {
                DirectBatchMutexRingQueue<T, kCapacity> q;
                tp = run_batch_tp<decltype(q), T, true>(q, cfg.items, bs, cfg);
            }
            all_ok = all_ok && tp.verified;
            const double lpi = static_cast<double>(tp.prod_locks + tp.cons_locks) / static_cast<double>(cfg.items);
            std::printf("  rep %zu/%zu: %10.2f M/s | locks/item=%.4f | occ=%.2f | %s\n",
                        rep, cfg.runs, tp.items_per_sec / 1e6, lpi, tp.batch_occupancy,
                        tp.verified ? "verified" : "FAILED");
            append_csv(cfg.csv_path, cfg, env, Bytes, qname, bs, rep, tp, lat);
        }
    };

    if (cfg.queue == "all" || cfg.queue == "spsc") run_one("spsc", 1);
    if (cfg.queue == "all" || cfg.queue == "mutex") run_one("mutex", 1);
    if (cfg.queue == "all" || cfg.queue == "staged") {
        for (std::size_t b : {std::size_t{1}, std::size_t{4}, std::size_t{16}, std::size_t{64}}) {
            if (cfg.batch == "all" || std::to_string(b) == cfg.batch) run_one("staged_mutex", b);
        }
    }
    if (cfg.queue == "all" || cfg.queue == "direct") {
        for (std::size_t b : {std::size_t{1}, std::size_t{4}, std::size_t{16}, std::size_t{64}}) {
            if (cfg.batch == "all" || std::to_string(b) == cfg.batch) run_one("direct_mutex", b);
        }
    }
    return all_ok;
}

bool parse_size(const std::string& text, std::size_t& out, std::size_t max_val) {
    if (text.empty() || text[0] == '-') return false;
    char* end = nullptr;
    errno = 0;
    const unsigned long long v = std::strtoull(text.c_str(), &end, 10);
    if (errno == ERANGE || end == text.c_str() || *end != '\0' || v == 0 || v > max_val) return false;
    out = static_cast<std::size_t>(v);
    return true;
}

bool parse_int(const std::string& text, int& out) {
    if (text.empty()) return false;
    char* end = nullptr;
    errno = 0;
    const long v = std::strtol(text.c_str(), &end, 10);
    if (errno == ERANGE || end == text.c_str() || *end != '\0' || v < 0 || v > 1023) return false;
    out = static_cast<int>(v);
    return true;
}

std::string fv(std::string_view a, std::string_view p, bool& m) {
    if (a.substr(0, p.size()) == p) { m = true; return std::string(a.substr(p.size())); }
    m = false; return {};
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
                std::puts("Usage: phase4_benchmark [--mode=unrestricted|per-thread] [--producer-cpu=N] [--consumer-cpu=N] [--payload=8|64|256|all] [--queue=spsc|mutex|staged|direct|all] [--batch=1|4|16|64|all] [--items=N] [--runs=N] [--latency-samples=N] [--experiment-id=STR] [--invocation=N] [--csv=PATH] [--smoke]");
                return EXIT_SUCCESS;
            } else if (a == "--smoke") {
                cfg.smoke = true; cfg.items = 100'000; cfg.runs = 2; cfg.latency_samples = 10'000;
            } else if ((v = fv(a, "--mode=", m)), m) cfg.mode = v;
            else if ((v = fv(a, "--producer-cpu=", m)), m) { if (!parse_int(v, cfg.producer_cpu)) throw std::invalid_argument("Invalid --producer-cpu"); }
            else if ((v = fv(a, "--consumer-cpu=", m)), m) { if (!parse_int(v, cfg.consumer_cpu)) throw std::invalid_argument("Invalid --consumer-cpu"); }
            else if ((v = fv(a, "--payload=", m)), m) cfg.payload = v;
            else if ((v = fv(a, "--queue=", m)), m) cfg.queue = v;
            else if ((v = fv(a, "--batch=", m)), m) cfg.batch = v;
            else if ((v = fv(a, "--items=", m)), m) { if (!parse_size(v, cfg.items, kMaxItems)) throw std::invalid_argument("Invalid --items"); }
            else if ((v = fv(a, "--runs=", m)), m) { if (!parse_size(v, cfg.runs, kMaxRuns)) throw std::invalid_argument("Invalid --runs"); }
            else if ((v = fv(a, "--latency-samples=", m)), m) { if (!parse_size(v, cfg.latency_samples, 2'000'000)) throw std::invalid_argument("Invalid --latency-samples"); }
            else if ((v = fv(a, "--experiment-id=", m)), m) cfg.experiment_id = v;
            else if ((v = fv(a, "--invocation=", m)), m) { if (!parse_size(v, cfg.invocation_id, 10000)) throw std::invalid_argument("Invalid --invocation"); }
            else if ((v = fv(a, "--csv=", m)), m) cfg.csv_path = v;
            else { std::fprintf(stderr, "Unknown argument: %s\n", argv[i]); return EXIT_FAILURE; }
        }
        if (cfg.mode != "unrestricted" && cfg.mode != "per-thread") {
            throw std::invalid_argument("Invalid --mode: " + cfg.mode);
        }
        if (cfg.mode == "per-thread" && (cfg.producer_cpu < 0 || cfg.consumer_cpu < 0 || cfg.producer_cpu == cfg.consumer_cpu)) {
            throw std::invalid_argument("--mode=per-thread requires distinct --producer-cpu and --consumer-cpu");
        }
        const std::string env = detect_environment();
        std::printf("Phase 4 Benchmark | env=%s | mode=%s | items=%zu | runs=%zu | lat_samples=%zu | usable_cap=%zu\n",
                    env.c_str(), cfg.mode.c_str(), cfg.items, cfg.runs, cfg.latency_samples, kCapacity - 1);
        bool ok = true;
        if (cfg.payload == "all" || cfg.payload == "8") ok = run_payload<8>(cfg, env) && ok;
        if (cfg.payload == "all" || cfg.payload == "64") ok = run_payload<64>(cfg, env) && ok;
        if (cfg.payload == "all" || cfg.payload == "256") ok = run_payload<256>(cfg, env) && ok;
        return ok ? EXIT_SUCCESS : EXIT_FAILURE;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ERROR: %s\n", e.what());
        return EXIT_FAILURE;
    }
}
