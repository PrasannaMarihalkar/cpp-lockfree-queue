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

#include "batched_spsc_matched_queue.hpp"
#include "batched_spsc_queue.hpp"
#include "direct_batch_mutex_queue.hpp"
#include "mutex_queue.hpp"
#include "phase3_benchmark_support.hpp"
#include "spsc_queue.hpp"

namespace {

using phase3::Clock;
using phase3::Payload;
using phase3::StopAndJoinGuard;
using phase3::detect_environment;
using phase3::iso_timestamp_utc;
using phase3::nearest_rank_percentile;
using phase3::pin_current_thread_to_cpu;
using phase4::DirectBatchMutexRingQueue;
using phase5::BatchedSPSCQueue;
using phase5::MatchedLifetimeBatchedSPSCQueue;

constexpr std::size_t kCapacity = 1U << 16;  // usable 65,535
constexpr std::size_t kMaxItems = 1'000'000'000;
constexpr std::size_t kMaxRuns = 100;

struct Config {
    std::string mode = "unrestricted";
    int producer_cpu = -1;
    int consumer_cpu = -1;
    std::string payload = "all";
    std::string queue = "all";
    std::string batch = "all";
    std::size_t items = 5'000'000;
    std::size_t runs = 5;
    std::size_t invocation_id = 1;
    std::string csv_path;
    bool smoke = false;
    bool formation_audit = false;
    bool overhead_study = false;
};

struct FairMetrics {
    double items_per_sec{};
    std::uint64_t prod_syncs{};
    std::uint64_t cons_syncs{};
    std::uint64_t prod_refreshes{};
    std::uint64_t cons_refreshes{};
    std::uint64_t full_obs{};
    std::uint64_t empty_obs{};
    std::uint64_t partials{};
    double prod_occ{};
    double cons_occ{};
    bool verified{false};
};

void append_csv(const std::string& path, const Config& cfg, const std::string& env,
                std::size_t pb, const std::string& qname, std::size_t bs,
                std::size_t rep, const FairMetrics& m) {
    if (path.empty()) return;
    bool exists = false;
    {
        std::ifstream chk(path);
        exists = chk.good() && chk.peek() != std::ifstream::traits_type::eof();
    }
    std::ofstream out(path, std::ios::app);
    if (!out) {
        throw std::runtime_error("Failed to open CSV file for append: " + path);
    }
    if (!exists) {
        out << "timestamp,environment,execution_mode,producer_cpu,consumer_cpu,"
               "payload_bytes,queue_type,batch_size,invocation_id,repetition_id,"
               "items,usable_capacity,throughput_items_per_second,"
               "prod_syncs,cons_syncs,sync_ops_per_item,"
               "prod_refreshes,cons_refreshes,full_obs,empty_obs,partial_batches,"
               "prod_batch_occ,cons_batch_occ,sequence_verified,exit_code\n";
    }
    const std::string pc = cfg.mode == "per-thread" ? std::to_string(cfg.producer_cpu) : "auto";
    const std::string cc = cfg.mode == "per-thread" ? std::to_string(cfg.consumer_cpu) : "auto";
    const double spi = static_cast<double>(m.prod_syncs + m.cons_syncs) / static_cast<double>(cfg.items);
    out << iso_timestamp_utc() << ',' << env << ',' << cfg.mode << ',' << pc << ',' << cc << ','
        << pb << ',' << qname << ',' << bs << ',' << cfg.invocation_id << ',' << rep << ','
        << cfg.items << ',' << (kCapacity - 1) << ',' << m.items_per_sec << ','
        << m.prod_syncs << ',' << m.cons_syncs << ',' << spi << ','
        << m.prod_refreshes << ',' << m.cons_refreshes << ','
        << m.full_obs << ',' << m.empty_obs << ',' << m.partials << ','
        << m.prod_occ << ',' << m.cons_occ << ','
        << (m.verified ? "true" : "false") << ',' << (m.verified ? 0 : 1) << '\n';
}

// FAIR single-item worker: uses IDENTICAL payload generation (buf[0] = T(sent))
// and IDENTICAL validation (buf[0].sequence() == recvd) as the batched worker.
template <typename Queue, typename T>
FairMetrics run_fair_single(Queue& q, std::size_t items, const Config& cfg) {
    std::atomic<unsigned> ready{0};
    std::atomic<bool> start{false}, stop{false}, ok{true};
    std::atomic<std::uint64_t> p_sync{0}, c_sync{0}, full_o{0}, empty_o{0};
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
            std::vector<T> buf(1);
            std::uint64_t syncs = 0, fulls = 0;
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            for (std::size_t sent = 0; sent < items; ++sent) {
                buf[0] = T(static_cast<std::uint64_t>(sent));
                while (!q.try_push(buf[0])) {
                    ++fulls;
                    if (stop.load(std::memory_order_acquire)) return;
                    std::this_thread::yield();
                }
                ++syncs;
            }
            p_sync.store(syncs, std::memory_order_relaxed);
            full_o.store(fulls, std::memory_order_relaxed);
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
            std::vector<T> buf(1);
            std::uint64_t syncs = 0, empties = 0;
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            for (std::size_t recvd = 0; recvd < items; ++recvd) {
                while (!q.try_pop(buf[0])) {
                    ++empties;
                    if (stop.load(std::memory_order_acquire)) return;
                    std::this_thread::yield();
                }
                ++syncs;
                if (buf[0].sequence() != recvd) ok.store(false, std::memory_order_relaxed);
            }
            finished = Clock::now();
            c_sync.store(syncs, std::memory_order_relaxed);
            empty_o.store(empties, std::memory_order_relaxed);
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
    return {static_cast<double>(items) / secs,
            p_sync.load(std::memory_order_relaxed),
            c_sync.load(std::memory_order_relaxed),
            0, 0,
            full_o.load(std::memory_order_relaxed),
            empty_o.load(std::memory_order_relaxed),
            0, 1.0, 1.0, ok.load(std::memory_order_relaxed)};
}

// FAIR batched worker: IDENTICAL payload generation (buf[i] = T(sent + i)) and
// IDENTICAL sequence validation (buf[i].sequence() == recvd + i) for ALL batch queues.
template <typename BatchQ, typename T, bool TrackRefreshes>
FairMetrics run_fair_batch(BatchQ& q, std::size_t items, std::size_t bs, const Config& cfg) {
    std::atomic<unsigned> ready{0};
    std::atomic<bool> start{false}, stop{false}, ok{true};
    std::atomic<std::uint64_t> p_sync{0}, c_sync{0}, p_ref{0}, c_ref{0};
    std::atomic<std::uint64_t> full_o{0}, empty_o{0}, parts{0};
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
            std::uint64_t syncs = 0, refs = 0, fulls = 0;
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            std::size_t sent = 0;
            while (sent < items) {
                const std::size_t want = std::min(bs, items - sent);
                for (std::size_t i = 0; i < want; ++i) {
                    buf[i] = T(static_cast<std::uint64_t>(sent + i));
                }
                std::size_t pushed = 0;
                while (pushed < want) {
                    std::size_t n = 0;
                    if constexpr (TrackRefreshes) {
                        bool ref = false;
                        n = q.try_push_batch(buf.data() + pushed, want - pushed, &ref);
                        if (ref) ++refs;
                    } else {
                        n = q.try_push_batch(buf.data() + pushed, want - pushed);
                    }
                    if (n > 0) {
                        ++syncs;
                        pushed += n;
                    } else {
                        ++fulls;
                        if (stop.load(std::memory_order_acquire)) return;
                        std::this_thread::yield();
                    }
                }
                sent += want;
            }
            p_sync.store(syncs, std::memory_order_relaxed);
            p_ref.store(refs, std::memory_order_relaxed);
            full_o.store(fulls, std::memory_order_relaxed);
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
            std::uint64_t syncs = 0, refs = 0, empties = 0, np = 0;
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield();
            }
            std::size_t recvd = 0;
            while (recvd < items) {
                const std::size_t want = std::min(bs, items - recvd);
                std::size_t got = 0;
                if constexpr (TrackRefreshes) {
                    bool ref = false;
                    got = q.try_pop_batch(buf.data(), want, &ref);
                    if (ref) ++refs;
                } else {
                    got = q.try_pop_batch(buf.data(), want);
                }
                if (got == 0) {
                    ++empties;
                    if (stop.load(std::memory_order_acquire)) return;
                    std::this_thread::yield();
                    continue;
                }
                ++syncs;
                if (got < bs && recvd + got < items) ++np;
                for (std::size_t i = 0; i < got; ++i) {
                    if (buf[i].sequence() != recvd + i) ok.store(false, std::memory_order_relaxed);
                }
                recvd += got;
            }
            finished = Clock::now();
            c_sync.store(syncs, std::memory_order_relaxed);
            c_ref.store(refs, std::memory_order_relaxed);
            empty_o.store(empties, std::memory_order_relaxed);
            parts.store(np, std::memory_order_relaxed);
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
    const std::uint64_t ps = p_sync.load(std::memory_order_relaxed);
    const std::uint64_t cs = c_sync.load(std::memory_order_relaxed);
    return {static_cast<double>(items) / secs,
            ps, cs,
            p_ref.load(std::memory_order_relaxed),
            c_ref.load(std::memory_order_relaxed),
            full_o.load(std::memory_order_relaxed),
            empty_o.load(std::memory_order_relaxed),
            parts.load(std::memory_order_relaxed),
            ps > 0 ? static_cast<double>(items) / static_cast<double>(ps) : 0.0,
            cs > 0 ? static_cast<double>(items) / static_cast<double>(cs) : 0.0,
            ok.load(std::memory_order_relaxed)};
}

// Quantifies timestamp-instrumentation overhead on MatchedLifetimeBatchedSPSCQueue B=16.
void run_overhead_study(const Config& cfg) {
    using T = Payload<8>;
    constexpr std::size_t kItems = 2'000'000;
    constexpr std::size_t kBs = 16;
    MatchedLifetimeBatchedSPSCQueue<T, kCapacity> q1, q2;
    const auto uninst = run_fair_batch<decltype(q1), T, false>(q1, kItems, kBs, cfg);

    // Instrumented pass recording ready + dequeue timestamps
    std::vector<Clock::time_point> enq(kItems), deq(kItems);
    std::atomic<bool> stop{false};
    const auto t0 = Clock::now();
    std::thread p([&] {
        std::vector<T> buf(kBs);
        std::size_t s = 0;
        while (s < kItems) {
            const std::size_t w = std::min(kBs, kItems - s);
            const auto now = Clock::now();
            for (std::size_t i = 0; i < w; ++i) { buf[i] = T(s + i); enq[s + i] = now; }
            std::size_t pushed = 0;
            while (pushed < w) {
                pushed += q2.try_push_batch(buf.data() + pushed, w - pushed);
                if (stop.load(std::memory_order_acquire)) return;
            }
            s += w;
        }
    });
    std::thread c([&] {
        std::vector<T> buf(kBs);
        std::size_t r = 0;
        while (r < kItems) {
            const std::size_t got = q2.try_pop_batch(buf.data(), std::min(kBs, kItems - r));
            if (got == 0) continue;
            const auto now = Clock::now();
            for (std::size_t i = 0; i < got; ++i) deq[r + i] = now;
            r += got;
        }
    });
    p.join(); c.join();
    const double inst_secs = std::chrono::duration<double>(Clock::now() - t0).count();
    const double inst_tps = static_cast<double>(kItems) / inst_secs;
    const double overhead_pct = ((uninst.items_per_sec - inst_tps) / uninst.items_per_sec) * 100.0;
    std::puts("\n=== Timestamp Instrumentation Overhead Study (8B Matched SPSC B=16, 2M items) ===");
    std::printf("  Uninstrumented throughput: %8.2f M items/s\n", uninst.items_per_sec / 1e6);
    std::printf("  Instrumented throughput:   %8.2f M items/s (delta: %+.1f%%)\n",
                inst_tps / 1e6, -overhead_pct);
}

// Audited Phase 5G paced arrival study: measures TARGET vs ACTUAL arrival rate,
// arrival jitter, deadline misses, batch formation delay, and residence latency.
void run_formation_audit() {
    using T = Payload<8>;
    constexpr std::size_t kItems = 20'000;
    constexpr std::int64_t kIntervalNs = 500;  // target 2.00 M items/s

    struct Case { const char* label; std::size_t bs; std::int64_t max_wait_ns; };
    const Case cases[] = {
        {"immediate (B=1)", 1, 0},
        {"batch=16 (no deadline)", 16, 0},
        {"batch=16 (flush 2000ns)", 16, 2000},
    };

    std::puts("\n=== Audited Phase 5G Batch-Formation Model (8B MatchedLifetimeBatchedSPSCQueue) ===");
    std::puts("Target arrival rate: 2.00 M items/s (500 ns nominal interval; busy-wait, no sleep)");
    for (const auto& tc : cases) {
        MatchedLifetimeBatchedSPSCQueue<T, kCapacity> q;
        std::vector<Clock::time_point> ready_ts(kItems);
        std::vector<long long> jitter_ns, e2e_ns, form_ns;
        jitter_ns.reserve(kItems); e2e_ns.reserve(kItems); form_ns.reserve(kItems);
        std::atomic<std::uint64_t> flushes{0}, deadline_flushes{0}, items_flushed{0};

        const auto epoch = Clock::now();
        std::thread prod([&] {
            std::vector<T> buf(tc.bs);
            std::size_t buffered = 0, seq = 0;
            Clock::time_point oldest{};
            while (seq < kItems) {
                const auto planned = epoch + std::chrono::nanoseconds(static_cast<std::int64_t>(seq) * kIntervalNs);
                while (Clock::now() < planned) {
                    if (buffered > 0 && tc.max_wait_ns > 0 &&
                        std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - oldest).count() >= tc.max_wait_ns) {
                        const auto fnow = Clock::now();
                        form_ns.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(fnow - oldest).count());
                        std::size_t p = 0;
                        while (p < buffered) p += q.try_push_batch(buf.data() + p, buffered - p);
                        flushes.fetch_add(1, std::memory_order_relaxed);
                        deadline_flushes.fetch_add(1, std::memory_order_relaxed);
                        items_flushed.fetch_add(buffered, std::memory_order_relaxed);
                        buffered = 0;
                    }
                }
                const auto actual = Clock::now();
                jitter_ns.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(actual - planned).count());
                if (buffered == 0) oldest = actual;
                ready_ts[seq] = actual;
                buf[buffered++] = T(static_cast<std::uint64_t>(seq));
                ++seq;
                if (buffered == tc.bs || seq == kItems) {
                    form_ns.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(actual - oldest).count());
                    std::size_t p = 0;
                    while (p < buffered) p += q.try_push_batch(buf.data() + p, buffered - p);
                    flushes.fetch_add(1, std::memory_order_relaxed);
                    items_flushed.fetch_add(buffered, std::memory_order_relaxed);
                    buffered = 0;
                }
            }
        });
        std::thread cons([&] {
            std::vector<T> buf(tc.bs);
            std::size_t r = 0;
            while (r < kItems) {
                const std::size_t got = q.try_pop_batch(buf.data(), tc.bs);
                if (got == 0) continue;
                const auto now = Clock::now();
                for (std::size_t i = 0; i < got; ++i) {
                    const std::size_t idx = static_cast<std::size_t>(buf[i].sequence());
                    if (idx >= kItems / 10) {
                        e2e_ns.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(now - ready_ts[idx]).count());
                    }
                }
                r += got;
            }
        });
        prod.join(); cons.join();
        const double total_s = std::chrono::duration<double>(ready_ts.back() - ready_ts.front()).count();
        const double actual_rate = static_cast<double>(kItems - 1) / total_s / 1e6;
        std::sort(jitter_ns.begin(), jitter_ns.end());
        std::sort(form_ns.begin(), form_ns.end());
        std::sort(e2e_ns.begin(), e2e_ns.end());
        const double occ = static_cast<double>(items_flushed.load()) / std::max<std::uint64_t>(1, flushes.load());
        std::printf("\n  [%s]\n", tc.label);
        std::printf("    actual_rate=%.2f M/s (target 2.00) | occ=%.2f | deadline_flushes=%llu/%llu\n",
                    actual_rate, occ,
                    static_cast<unsigned long long>(deadline_flushes.load()),
                    static_cast<unsigned long long>(flushes.load()));
        std::printf("    arrival_jitter: p50=%lld p99=%lld p99.9=%lld max=%lld ns\n",
                    nearest_rank_percentile(jitter_ns, 0.50),
                    nearest_rank_percentile(jitter_ns, 0.99),
                    nearest_rank_percentile(jitter_ns, 0.999), jitter_ns.back());
        std::printf("    batch_form:     p50=%lld p99=%lld max=%lld ns\n",
                    nearest_rank_percentile(form_ns, 0.50),
                    nearest_rank_percentile(form_ns, 0.99), form_ns.back());
        std::printf("    e2e_residence:  p50=%lld p99=%lld p99.9=%lld max=%lld ns\n",
                    nearest_rank_percentile(e2e_ns, 0.50),
                    nearest_rank_percentile(e2e_ns, 0.99),
                    nearest_rank_percentile(e2e_ns, 0.999), e2e_ns.back());
    }
}

template <std::size_t Bytes>
bool run_payload(const Config& cfg, const std::string& env) {
    using T = Payload<Bytes>;
    bool all_ok = true;
    const std::size_t warm = std::max<std::size_t>(10'000, cfg.items / 20);

    auto run_one = [&](const std::string& qname, std::size_t bs) {
        std::printf("\n[FAIR payload=%zuB queue=%s batch=%zu mode=%s]\n",
                    Bytes, qname.c_str(), bs, cfg.mode.c_str());
        FairMetrics wm{};
        if (qname == "spsc") { lfq::SPSCQueue<T, kCapacity> q; wm = run_fair_single<decltype(q), T>(q, warm, cfg); }
        else if (qname == "matched_spsc") { MatchedLifetimeBatchedSPSCQueue<T, kCapacity> q; wm = run_fair_batch<decltype(q), T, true>(q, warm, bs, cfg); }
        else if (qname == "preconstructed_spsc") { BatchedSPSCQueue<T, kCapacity> q; wm = run_fair_batch<decltype(q), T, false>(q, warm, bs, cfg); }
        else if (qname == "mutex") { lfq::MutexRingQueue<T, kCapacity> q; wm = run_fair_single<decltype(q), T>(q, warm, cfg); }
        else { DirectBatchMutexRingQueue<T, kCapacity> q; wm = run_fair_batch<decltype(q), T, false>(q, warm, bs, cfg); }
        if (!wm.verified) { std::fprintf(stderr, "Warm-up FAILED for %s\n", qname.c_str()); all_ok = false; return; }

        for (std::size_t rep = 1; rep <= cfg.runs; ++rep) {
            FairMetrics m{};
            if (qname == "spsc") { lfq::SPSCQueue<T, kCapacity> q; m = run_fair_single<decltype(q), T>(q, cfg.items, cfg); }
            else if (qname == "matched_spsc") { MatchedLifetimeBatchedSPSCQueue<T, kCapacity> q; m = run_fair_batch<decltype(q), T, true>(q, cfg.items, bs, cfg); }
            else if (qname == "preconstructed_spsc") { BatchedSPSCQueue<T, kCapacity> q; m = run_fair_batch<decltype(q), T, false>(q, cfg.items, bs, cfg); }
            else if (qname == "mutex") { lfq::MutexRingQueue<T, kCapacity> q; m = run_fair_single<decltype(q), T>(q, cfg.items, cfg); }
            else { DirectBatchMutexRingQueue<T, kCapacity> q; m = run_fair_batch<decltype(q), T, false>(q, cfg.items, bs, cfg); }
            all_ok = all_ok && m.verified;
            const double spi = static_cast<double>(m.prod_syncs + m.cons_syncs) / static_cast<double>(cfg.items);
            std::printf("  rep %zu/%zu: %8.2f M/s | sync/i=%.4f | ref=%llu/%llu | occ=%.2f/%.2f | %s\n",
                        rep, cfg.runs, m.items_per_sec / 1e6, spi,
                        static_cast<unsigned long long>(m.prod_refreshes),
                        static_cast<unsigned long long>(m.cons_refreshes),
                        m.prod_occ, m.cons_occ, m.verified ? "verified" : "FAILED");
            append_csv(cfg.csv_path, cfg, env, Bytes, qname, bs, rep, m);
        }
    };

    if (cfg.queue == "all" || cfg.queue == "spsc") run_one("spsc", 1);
    if (cfg.queue == "all" || cfg.queue == "matched_spsc") {
        for (std::size_t b : {std::size_t{1}, std::size_t{4}, std::size_t{16}, std::size_t{64}}) {
            if (cfg.batch == "all" || std::to_string(b) == cfg.batch) run_one("matched_spsc", b);
        }
    }
    if (cfg.queue == "all" || cfg.queue == "preconstructed_spsc") {
        for (std::size_t b : {std::size_t{1}, std::size_t{16}, std::size_t{64}}) {
            if (cfg.batch == "all" || std::to_string(b) == cfg.batch) run_one("preconstructed_spsc", b);
        }
    }
    if (cfg.queue == "all" || cfg.queue == "mutex") run_one("mutex", 1);
    if (cfg.queue == "all" || cfg.queue == "direct_mutex") {
        for (std::size_t b : {std::size_t{16}, std::size_t{64}}) {
            if (cfg.batch == "all" || std::to_string(b) == cfg.batch) run_one("direct_mutex", b);
        }
    }
    return all_ok;
}

bool parse_size(const std::string& t, std::size_t& out, std::size_t mx) {
    if (t.empty() || t[0] == '-') return false;
    char* end = nullptr; errno = 0;
    const unsigned long long v = std::strtoull(t.c_str(), &end, 10);
    if (errno == ERANGE || end == t.c_str() || *end != '\0' || v == 0 || v > mx) return false;
    out = static_cast<std::size_t>(v); return true;
}
bool parse_int(const std::string& t, int& out) {
    if (t.empty()) return false;
    char* end = nullptr; errno = 0;
    const long v = std::strtol(t.c_str(), &end, 10);
    if (errno == ERANGE || end == t.c_str() || *end != '\0' || v < 0 || v > 1023) return false;
    out = static_cast<int>(v); return true;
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
            std::string_view a(argv[i]); bool m = false; std::string v;
            if (a == "--help" || a == "-h") {
                std::puts("Usage: phase5_fair_benchmark [--mode=unrestricted|per-thread] [--producer-cpu=N] [--consumer-cpu=N] [--payload=8|64|256|all] [--queue=spsc|matched_spsc|preconstructed_spsc|mutex|direct_mutex|all] [--batch=1|4|16|64|all] [--items=N] [--runs=N] [--invocation=N] [--csv=PATH] [--smoke] [--formation-audit] [--overhead-study]");
                return EXIT_SUCCESS;
            } else if (a == "--smoke") { cfg.smoke = true; cfg.items = 100'000; cfg.runs = 2; }
            else if (a == "--formation-audit") cfg.formation_audit = true;
            else if (a == "--overhead-study") cfg.overhead_study = true;
            else if ((v = fv(a, "--mode=", m)), m) cfg.mode = v;
            else if ((v = fv(a, "--producer-cpu=", m)), m) { if (!parse_int(v, cfg.producer_cpu)) throw std::invalid_argument("bad --producer-cpu"); }
            else if ((v = fv(a, "--consumer-cpu=", m)), m) { if (!parse_int(v, cfg.consumer_cpu)) throw std::invalid_argument("bad --consumer-cpu"); }
            else if ((v = fv(a, "--payload=", m)), m) cfg.payload = v;
            else if ((v = fv(a, "--queue=", m)), m) cfg.queue = v;
            else if ((v = fv(a, "--batch=", m)), m) cfg.batch = v;
            else if ((v = fv(a, "--items=", m)), m) { if (!parse_size(v, cfg.items, kMaxItems)) throw std::invalid_argument("bad --items"); }
            else if ((v = fv(a, "--runs=", m)), m) { if (!parse_size(v, cfg.runs, kMaxRuns)) throw std::invalid_argument("bad --runs"); }
            else if ((v = fv(a, "--invocation=", m)), m) { if (!parse_size(v, cfg.invocation_id, 10000)) throw std::invalid_argument("bad --invocation"); }
            else if ((v = fv(a, "--csv=", m)), m) cfg.csv_path = v;
            else { std::fprintf(stderr, "Unknown arg: %s\n", argv[i]); return EXIT_FAILURE; }
        }
        if (cfg.mode != "unrestricted" && cfg.mode != "per-thread") {
            throw std::invalid_argument("Invalid --mode: " + cfg.mode);
        }
        if (cfg.mode == "per-thread" &&
            (cfg.producer_cpu < 0 || cfg.consumer_cpu < 0 || cfg.producer_cpu == cfg.consumer_cpu)) {
            throw std::invalid_argument("--mode=per-thread requires distinct non-negative --producer-cpu and --consumer-cpu");
        }
        if (cfg.payload != "all" && cfg.payload != "8" && cfg.payload != "64" && cfg.payload != "256") {
            throw std::invalid_argument("Invalid --payload: " + cfg.payload);
        }
        if (cfg.queue != "all" && cfg.queue != "spsc" && cfg.queue != "matched_spsc" &&
            cfg.queue != "preconstructed_spsc" && cfg.queue != "mutex" && cfg.queue != "direct_mutex") {
            throw std::invalid_argument("Invalid --queue: " + cfg.queue);
        }
        if (cfg.batch != "all" && cfg.batch != "1" && cfg.batch != "4" && cfg.batch != "16" && cfg.batch != "64") {
            throw std::invalid_argument("Invalid --batch: " + cfg.batch);
        }
        const std::string env = detect_environment();
        std::printf("Phase 5 Fair Benchmark | env=%s | mode=%s | items=%zu | runs=%zu | usable_cap=%zu\n",
                    env.c_str(), cfg.mode.c_str(), cfg.items, cfg.runs, kCapacity - 1);
        if (cfg.overhead_study) { run_overhead_study(cfg); return EXIT_SUCCESS; }
        if (cfg.formation_audit) { run_formation_audit(); return EXIT_SUCCESS; }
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
