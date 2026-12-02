#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>

#include "spsc_queue.hpp"

#define CHECK(cond)                                                               \
    do {                                                                          \
        if (!(cond)) {                                                            \
            std::fprintf(stderr, "CHECK FAILED (%s:%d): %s\n", __FILE__, __LINE__, \
                         #cond);                                                  \
            std::abort();                                                         \
        }                                                                         \
    } while (0)

void test_basic_fifo() {
    lfq::SPSCQueue<int, 8> q;
    CHECK(q.try_push(1));
    CHECK(q.try_push(2));
    CHECK(q.try_push(3));

    int out = 0;
    CHECK(q.try_pop(out) && out == 1);
    CHECK(q.try_pop(out) && out == 2);
    CHECK(q.try_pop(out) && out == 3);
    CHECK(!q.try_pop(out));

    std::printf("[PASS] test_basic_fifo\n");
}

void test_full_empty_boundaries() {
    lfq::SPSCQueue<int, 4> q;
    CHECK(q.capacity() == 3);

    CHECK(q.try_push(1));
    CHECK(q.try_push(2));
    CHECK(q.try_push(3));
    CHECK(!q.try_push(4));

    int out = 0;
    CHECK(q.try_pop(out) && out == 1);
    CHECK(q.try_push(4));
    CHECK(q.try_pop(out) && out == 2);
    CHECK(q.try_pop(out) && out == 3);
    CHECK(q.try_pop(out) && out == 4);
    CHECK(!q.try_pop(out));

    std::printf("[PASS] test_full_empty_boundaries\n");
}

void test_concurrent_stress() {
    constexpr std::size_t N = 10'000'000;
    lfq::SPSCQueue<std::size_t, 1 << 12> q;

    std::thread producer([&] {
        for (std::size_t i = 0; i < N; ++i) {
            while (!q.try_push(i)) {
                std::this_thread::yield();
            }
        }
    });

    std::thread consumer([&] {
        std::size_t expected = 0;
        std::size_t val = 0;
        while (expected < N) {
            if (q.try_pop(val)) {
                CHECK(val == expected);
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
    CHECK(q.try_push(std::make_unique<int>(42)));

    std::unique_ptr<int> out;
    CHECK(q.try_pop(out));
    CHECK(out && *out == 42);

    std::printf("[PASS] test_move_only_type\n");
}

struct NonDefaultTracked {
    int id;
    static inline int alive = 0;

    explicit NonDefaultTracked(int v) noexcept : id(v) { ++alive; }
    NonDefaultTracked(const NonDefaultTracked& o) noexcept : id(o.id) { ++alive; }
    NonDefaultTracked(NonDefaultTracked&& o) noexcept : id(o.id) { ++alive; }
    NonDefaultTracked& operator=(const NonDefaultTracked& o) noexcept = default;
    NonDefaultTracked& operator=(NonDefaultTracked&& o) noexcept = default;
    ~NonDefaultTracked() { --alive; }
};

void test_destructor_drains_non_default_items() {
    NonDefaultTracked::alive = 0;
    {
        lfq::SPSCQueue<NonDefaultTracked, 8> q;
        CHECK(q.try_push(NonDefaultTracked(10)));
        CHECK(q.try_push(NonDefaultTracked(20)));
        CHECK(q.try_push(NonDefaultTracked(30)));
        NonDefaultTracked popped(0);
        CHECK(q.try_pop(popped) && popped.id == 10);
        CHECK(NonDefaultTracked::alive == 3);  // 2 in queue + 1 local
    }
    CHECK(NonDefaultTracked::alive == 0);
    std::printf("[PASS] test_destructor_drains_non_default_items\n");
}

int main() {
    test_basic_fifo();
    test_full_empty_boundaries();
    test_concurrent_stress();
    test_move_only_type();
    test_destructor_drains_non_default_items();
    std::printf("\nAll tests passed.\n");
    return 0;
}
