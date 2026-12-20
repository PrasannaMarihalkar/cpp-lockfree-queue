#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

#include "batched_spsc_queue.hpp"
#include "phase3_benchmark_support.hpp"

#define CHECK(cond)                                                             \
    do {                                                                        \
        if (!(cond)) {                                                          \
            std::fprintf(stderr, "CHECK FAILED (%s:%d): %s\n", __FILE__,        \
                         __LINE__, #cond);                                      \
            std::abort();                                                       \
        }                                                                       \
    } while (false)

void test_min_capacity() {
    phase5::BatchedSPSCQueue<phase3::Payload<8>, 2> q;
    CHECK(q.capacity() == 1);
    CHECK(q.physical_capacity() == 2);
    phase3::Payload<8> in[2] = {phase3::Payload<8>(11), phase3::Payload<8>(22)};
    phase3::Payload<8> out[2]{};
    CHECK(q.try_pop_batch(out, 1) == 0);
    CHECK(q.try_push_batch(in, 2) == 1);
    CHECK(q.try_push_batch(in + 1, 1) == 0);
    CHECK(q.try_pop_batch(out, 2) == 1);
    CHECK(out[0].sequence() == 11);
    CHECK(q.try_pop_batch(out, 1) == 0);
}

template <std::size_t Bytes>
void test_wraparound_and_split() {
    using T = phase3::Payload<Bytes>;
    phase5::BatchedSPSCQueue<T, 8> q;
    T in[12]{};
    T out[12]{};
    for (std::size_t i = 0; i < 12; ++i) in[i] = T(500 + i);

    // Null / zero-count boundaries
    CHECK(q.try_push_batch(nullptr, 3) == 0);
    CHECK(q.try_pop_batch(nullptr, 3) == 0);
    CHECK(q.try_push_batch(in, 0) == 0);
    CHECK(q.try_pop_batch(out, 0) == 0);

    // Advance head=5, tail=5
    CHECK(q.try_push_batch(in, 5) == 5);
    CHECK(q.try_pop_batch(out, 5) == 5);
    for (std::size_t i = 0; i < 5; ++i) CHECK(out[i].sequence() == 500 + i);

    // Split push (slots 5,6,7 then 0,1,2) + partial push (slot 3) + full
    for (std::size_t i = 0; i < 8; ++i) in[i] = T(700 + i);
    CHECK(q.try_push_batch(in, 6) == 6);
    CHECK(q.try_push_batch(in + 6, 4) == 1);
    CHECK(q.try_push_batch(in + 7, 1) == 0);

    // Split partial pop (requested 10, got 7)
    CHECK(q.try_pop_batch(out, 10) == 7);
    for (std::size_t i = 0; i < 7; ++i) CHECK(out[i].sequence() == 700 + i);
    CHECK(q.size_approx() == 0);
    CHECK(q.try_pop_batch(out, 1) == 0);

    // Repeated wraparound
    for (std::uint64_t iter = 0; iter < 1000; ++iter) {
        T a[3] = {T(iter * 3), T(iter * 3 + 1), T(iter * 3 + 2)};
        T b[3]{};
        CHECK(q.try_push_batch(a, 3) == 3);
        CHECK(q.try_pop_batch(b, 3) == 3);
        CHECK(b[0].sequence() == iter * 3 && b[1].sequence() == iter * 3 + 1 &&
              b[2].sequence() == iter * 3 + 2);
    }
}

template <std::size_t Bytes>
void test_concurrent_stress(std::size_t bs, std::size_t total) {
    using T = phase3::Payload<Bytes>;
    phase5::BatchedSPSCQueue<T, 1024> q;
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
            if (got == 0) {
                std::this_thread::yield();
                continue;
            }
            for (std::size_t i = 0; i < got; ++i) {
                if (buf[i].sequence() != recvd + i) {
                    failed.store(true, std::memory_order_relaxed);
                }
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
    test_min_capacity();
    std::puts("[PASS] BatchedSPSCQueue minimum capacity (Capacity=2)");

    test_wraparound_and_split<8>();
    test_wraparound_and_split<64>();
    test_wraparound_and_split<256>();
    std::puts("[PASS] BatchedSPSCQueue wraparound/split/partial (8/64/256B)");

    for (std::size_t bs : {std::size_t{1}, std::size_t{4}, std::size_t{16}, std::size_t{64}}) {
        test_concurrent_stress<8>(bs, 500'000);
        test_concurrent_stress<64>(bs, 150'000);
        test_concurrent_stress<256>(bs, 50'000);
    }
    std::puts("[PASS] BatchedSPSCQueue concurrent stress (8/64/256B, B=1/4/16/64)");
    std::puts("All Phase 5 BatchedSPSCQueue tests passed.");
    return 0;
}
