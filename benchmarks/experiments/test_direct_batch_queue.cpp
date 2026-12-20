#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

#include "direct_batch_mutex_queue.hpp"
#include "phase3_benchmark_support.hpp"

#define CHECK(cond)                                                             \
    do {                                                                        \
        if (!(cond)) {                                                          \
            std::fprintf(stderr, "CHECK FAILED (%s:%d): %s\n", __FILE__,        \
                         __LINE__, #cond);                                      \
            std::abort();                                                       \
        }                                                                       \
    } while (false)

template <std::size_t Bytes>
void test_basic_and_wraparound() {
    using T = phase3::Payload<Bytes>;
    phase4::DirectBatchMutexRingQueue<T, 8> q;
    CHECK(q.physical_capacity() == 8);
    CHECK(q.capacity() == 7);
    CHECK(q.size_approx() == 0);

    // Empty pop & zero-count calls
    T out[16]{};
    T in[16]{};
    for (std::size_t i = 0; i < 16; ++i) in[i] = T(100 + i);
    CHECK(q.try_pop_batch(out, 4) == 0);
    CHECK(q.try_push_batch(in, 0) == 0);
    CHECK(q.try_pop_batch(out, 0) == 0);
    CHECK(q.try_push_batch(nullptr, 4) == 0);
    CHECK(q.try_pop_batch(nullptr, 4) == 0);

    // Contiguous region 1: push 5, pop 5
    CHECK(q.try_push_batch(in, 5) == 5);
    CHECK(q.size_approx() == 5);
    CHECK(q.try_pop_batch(out, 5) == 5);
    for (std::size_t i = 0; i < 5; ++i) CHECK(out[i].sequence() == 100 + i);
    CHECK(q.size_approx() == 0);

    // Now head_ == 5, tail_ == 5. Push 6 -> MUST SPLIT across end (slots 5,6,7 then 0,1,2)!
    for (std::size_t i = 0; i < 8; ++i) in[i] = T(200 + i);
    CHECK(q.try_push_batch(in, 6) == 6);
    CHECK(q.size_approx() == 6);
    // Partial push: only 1 slot free!
    CHECK(q.try_push_batch(in + 6, 4) == 1);
    CHECK(q.size_approx() == 7);
    // Full queue
    CHECK(q.try_push_batch(in + 7, 1) == 0);

    // Pop 7 -> MUST SPLIT across end (slots 5,6,7 then 0,1,2,3)!
    CHECK(q.try_pop_batch(out, 10) == 7);  // partial pop (requested 10, got 7)
    for (std::size_t i = 0; i < 7; ++i) CHECK(out[i].sequence() == 200 + i);
    CHECK(q.size_approx() == 0);

    // Now head_ == 4, tail_ == 4. Wrap completely in region 2 (slots 4,5,6 -> pop 3; then 7 -> 0,1,2)
    CHECK(q.try_push_batch(in, 3) == 3);
    CHECK(q.try_pop_batch(out, 3) == 3);
    CHECK(q.try_push_batch(in, 4) == 4);
    CHECK(q.try_pop_batch(out, 4) == 4);
    for (std::size_t i = 0; i < 4; ++i) CHECK(out[i].sequence() == 200 + i);
    CHECK(q.size_approx() == 0);
}

template <std::size_t Bytes>
void test_concurrent_stress(std::size_t batch_size, std::size_t total_items) {
    using T = phase3::Payload<Bytes>;
    phase4::DirectBatchMutexRingQueue<T, 1024> q;
    std::atomic<bool> failed{false};

    std::thread prod([&] {
        std::vector<T> src(batch_size);
        std::size_t seq = 0;
        while (seq < total_items) {
            const std::size_t want = std::min(batch_size, total_items - seq);
            for (std::size_t i = 0; i < want; ++i) src[i] = T(seq + i);
            std::size_t pushed = 0;
            while (pushed < want) {
                const std::size_t n = q.try_push_batch(src.data() + pushed, want - pushed);
                pushed += n;
                if (n == 0) std::this_thread::yield();
            }
            seq += want;
        }
    });

    std::thread cons([&] {
        std::vector<T> dst(batch_size);
        std::size_t expected = 0;
        while (expected < total_items) {
            const std::size_t got = q.try_pop_batch(dst.data(), batch_size);
            if (got == 0) {
                std::this_thread::yield();
                continue;
            }
            for (std::size_t i = 0; i < got; ++i) {
                if (dst[i].sequence() != expected) {
                    failed.store(true, std::memory_order_relaxed);
                }
                ++expected;
            }
        }
    });

    prod.join();
    cons.join();
    CHECK(!failed.load(std::memory_order_relaxed));
    CHECK(q.size_approx() == 0);
}

int main() {
    test_basic_and_wraparound<8>();
    test_basic_and_wraparound<64>();
    test_basic_and_wraparound<256>();
    std::puts("[PASS] DirectBatchMutexRingQueue wraparound/split/partial (8/64/256B)");

    for (std::size_t bs : {std::size_t{1}, std::size_t{4}, std::size_t{16}, std::size_t{64}}) {
        test_concurrent_stress<8>(bs, 250'000);
        test_concurrent_stress<64>(bs, 100'000);
        test_concurrent_stress<256>(bs, 50'000);
    }
    std::puts("[PASS] DirectBatchMutexRingQueue concurrent stress (8/64/256B, B=1/4/16/64)");
    std::puts("All Phase 4 DirectBatchMutexRingQueue tests passed.");
    return 0;
}
