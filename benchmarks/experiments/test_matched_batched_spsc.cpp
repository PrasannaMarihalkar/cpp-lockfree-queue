#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

#include "batched_spsc_matched_queue.hpp"
#include "phase3_benchmark_support.hpp"

#define CHECK(cond)                                                             \
    do {                                                                        \
        if (!(cond)) {                                                          \
            std::fprintf(stderr, "CHECK FAILED (%s:%d): %s\n", __FILE__,        \
                         __LINE__, #cond);                                      \
            std::abort();                                                       \
        }                                                                       \
    } while (false)

struct TrackedPayload {
    static inline std::atomic<std::int64_t> alive{0};
    static inline std::atomic<std::int64_t> constructed{0};
    static inline std::atomic<std::int64_t> destroyed{0};
    std::uint64_t seq{0};

    explicit TrackedPayload(std::uint64_t s = 0) noexcept : seq(s) {
        alive.fetch_add(1, std::memory_order_relaxed);
        constructed.fetch_add(1, std::memory_order_relaxed);
    }
    TrackedPayload(const TrackedPayload& o) noexcept : seq(o.seq) {
        alive.fetch_add(1, std::memory_order_relaxed);
        constructed.fetch_add(1, std::memory_order_relaxed);
    }
    TrackedPayload(TrackedPayload&& o) noexcept : seq(o.seq) {
        alive.fetch_add(1, std::memory_order_relaxed);
        constructed.fetch_add(1, std::memory_order_relaxed);
    }
    TrackedPayload& operator=(const TrackedPayload&) noexcept = default;
    TrackedPayload& operator=(TrackedPayload&&) noexcept = default;
    ~TrackedPayload() noexcept {
        alive.fetch_sub(1, std::memory_order_relaxed);
        destroyed.fetch_add(1, std::memory_order_relaxed);
    }
};

void test_min_cap_and_wrappers() {
    phase5::MatchedLifetimeBatchedSPSCQueue<phase3::Payload<8>, 2> q;
    CHECK(q.capacity() == 1 && q.physical_capacity() == 2);
    phase3::Payload<8> out{};
    CHECK(!q.try_pop(out));
    CHECK(q.try_push(phase3::Payload<8>(99)));
    CHECK(!q.try_push(phase3::Payload<8>(100)));
    CHECK(q.try_pop(out) && out.sequence() == 99);
    CHECK(!q.try_pop(out));
    CHECK(q.try_push_batch(nullptr, 2) == 0);
    CHECK(q.try_pop_batch(nullptr, 2) == 0);
    CHECK(q.try_push_batch(&out, 0) == 0);
    CHECK(q.try_pop_batch(&out, 0) == 0);
}

void test_occupied_wrapped_destruction() {
    TrackedPayload::alive.store(0, std::memory_order_relaxed);
    TrackedPayload::constructed.store(0, std::memory_order_relaxed);
    TrackedPayload::destroyed.store(0, std::memory_order_relaxed);
    {
        phase5::MatchedLifetimeBatchedSPSCQueue<TrackedPayload, 8> q;
        std::vector<TrackedPayload> in;
        for (std::uint64_t i = 0; i < 6; ++i) in.emplace_back(i);
        std::vector<TrackedPayload> out(6);
        CHECK(q.try_push_batch(in.data(), 5) == 5);
        CHECK(q.try_pop_batch(out.data(), 5) == 5);
        // Leave queue wrapped & partially occupied (slots 5,6,7,0,1 live)
        CHECK(q.try_push_batch(in.data(), 5) == 5);
        CHECK(q.size_approx() == 5);
    }
    CHECK(TrackedPayload::alive.load(std::memory_order_relaxed) == 0);
    CHECK(TrackedPayload::constructed.load(std::memory_order_relaxed) ==
          TrackedPayload::destroyed.load(std::memory_order_relaxed));
}

template <std::size_t Bytes>
void test_split_and_stress(std::size_t bs, std::size_t total) {
    using T = phase3::Payload<Bytes>;
    phase5::MatchedLifetimeBatchedSPSCQueue<T, 1024> q;
    std::atomic<bool> failed{false};

    std::thread prod([&] {
        std::vector<T> buf(bs);
        std::size_t sent = 0;
        while (sent < total) {
            const std::size_t want = std::min(bs, total - sent);
            for (std::size_t i = 0; i < want; ++i) buf[i] = T(sent + i);
            std::size_t pushed = 0;
            while (pushed < want) {
                const std::size_t n = q.try_push_batch(buf.data() + pushed, want - pushed);
                pushed += n;
                if (n == 0) std::this_thread::yield();
            }
            sent += want;
        }
    });
    std::thread cons([&] {
        std::vector<T> buf(bs);
        std::size_t recvd = 0;
        while (recvd < total) {
            const std::size_t got = q.try_pop_batch(buf.data(), bs);
            if (got == 0) { std::this_thread::yield(); continue; }
            for (std::size_t i = 0; i < got; ++i) {
                if (buf[i].sequence() != recvd + i) failed.store(true, std::memory_order_relaxed);
            }
            recvd += got;
        }
    });
    prod.join();
    cons.join();
    CHECK(!failed.load(std::memory_order_relaxed));
    CHECK(q.size_approx() == 0);
}

int main() {
    test_min_cap_and_wrappers();
    std::puts("[PASS] MatchedLifetimeBatchedSPSCQueue min-cap & single-item wrappers");
    test_occupied_wrapped_destruction();
    std::puts("[PASS] MatchedLifetimeBatchedSPSCQueue occupied/wrapped teardown lifetime");
    for (std::size_t bs : {std::size_t{1}, std::size_t{4}, std::size_t{16}, std::size_t{64}}) {
        test_split_and_stress<8>(bs, 500'000);
        test_split_and_stress<64>(bs, 150'000);
        test_split_and_stress<256>(bs, 50'000);
    }
    std::puts("[PASS] MatchedLifetimeBatchedSPSCQueue concurrent stress (8/64/256B, B=1/4/16/64)");
    std::puts("All MatchedLifetimeBatchedSPSCQueue tests passed.");
    return 0;
}
