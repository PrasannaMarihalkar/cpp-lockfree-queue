// tests.cpp
//
// Correctness tests. No gtest dependency on purpose — keeps the repo
// buildable with zero external deps, which recruiters/interviewers can
// `git clone && build && run` in 30 seconds with no friction.
//
// What we're checking (and why each matters for an interview narrative):
//
//  1. Basic FIFO ordering single-threaded.
//  2. Full/empty boundary conditions (off-by-one bugs are THE classic
//     ring-buffer bug — capacity-1 usable slots vs capacity slots).
//  3. Concurrent stress test: push 10M sequential integers from one
//     thread, pop from another, verify every single value arrives
//     exactly once, in order, with none dropped or duplicated. This is
//     the test that actually proves the memory-ordering is correct —
//     get acquire/release wrong and this test fails intermittently
//     (a classic heisenbug, which is itself worth mentioning in an
//     interview: lock-free bugs are often non-deterministic and only
//     show up under specific timing/contention, which is why stress
//     tests with large N matter more than small sanity checks).
//  4. Move-only type support (e.g. std::unique_ptr<T>) since real HFT
//     queues often move ownership of order/event objects, not copy them.

#include <cassert>
#include <cstdio>
#include <memory>
#include <thread>

#include "spsc_queue.hpp"

void test_basic_fifo() {
    lfq::SPSCQueue<int, 8> q;
    assert(q.try_push(1));
    assert(q.try_push(2));
    assert(q.try_push(3));

    int out;
    assert(q.try_pop(out) && out == 1);
    assert(q.try_pop(out) && out == 2);
    assert(q.try_pop(out) && out == 3);
    assert(!q.try_pop(out));  // empty now

    std::printf("[PASS] test_basic_fifo\n");
}

void test_full_empty_boundaries() {
    // Capacity template param is 4 -> usable slots = 3 (one slot is
    // always kept empty to disambiguate full vs empty with head==tail).
    lfq::SPSCQueue<int, 4> q;
    assert(q.capacity() == 3);

    assert(q.try_push(1));
    assert(q.try_push(2));
    assert(q.try_push(3));
    assert(!q.try_push(4));  // should be full

    int out;
    assert(q.try_pop(out) && out == 1);
    assert(q.try_push(4));  // now there's room again
    assert(q.try_pop(out) && out == 2);
    assert(q.try_pop(out) && out == 3);
    assert(q.try_pop(out) && out == 4);
    assert(!q.try_pop(out));

    std::printf("[PASS] test_full_empty_boundaries\n");
}

void test_concurrent_stress() {
    constexpr std::size_t N = 10'000'000;
    lfq::SPSCQueue<std::size_t, 1 << 12> q;

    std::thread producer([&] {
        for (std::size_t i = 0; i < N; ++i) {
            while (!q.try_push(i)) { std::this_thread::yield(); }
        }
    });

    std::thread consumer([&] {
        std::size_t expected = 0;
        std::size_t val;
        while (expected < N) {
            if (q.try_pop(val)) {
                if (val != expected) {
                    std::fprintf(stderr,
                        "ORDERING/LOSS BUG: expected %zu got %zu\n", expected, val);
                    std::abort();
                }
                ++expected;
            } else {
                std::this_thread::yield();
            }
        }
    });

    producer.join();
    consumer.join();
    std::printf("[PASS] test_concurrent_stress (%zu items, in-order, none lost/duplicated)\n", N);
}

void test_move_only_type() {
    lfq::SPSCQueue<std::unique_ptr<int>, 8> q;
    assert(q.try_push(std::make_unique<int>(42)));

    std::unique_ptr<int> out;
    assert(q.try_pop(out));
    assert(out && *out == 42);

    std::printf("[PASS] test_move_only_type\n");
}

int main() {
    test_basic_fifo();
    test_full_empty_boundaries();
    test_concurrent_stress();
    test_move_only_type();
    std::printf("\nAll tests passed.\n");
    return 0;
}
