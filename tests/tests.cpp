#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <limits>
#include <random>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>

#include "mutex_queue.hpp"
#include "spsc_queue.hpp"

static_assert(!std::is_copy_constructible_v<lfq::SPSCQueue<int, 8>>);
static_assert(!std::is_move_constructible_v<lfq::SPSCQueue<int, 8>>);

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            std::fprintf(stderr, "CHECK FAILED (%s:%d): %s\n", __FILE__,      \
                         __LINE__, #condition);                                 \
            std::abort();                                                       \
        }                                                                       \
    } while (false)

void test_basic_fifo() {
    lfq::SPSCQueue<int, 8> queue;
    CHECK(queue.capacity() == 7);
    CHECK(queue.physical_capacity() == 8);
    CHECK(queue.try_push(1));
    CHECK(queue.try_push(2));
    CHECK(queue.try_push(3));

    int value = 0;
    CHECK(queue.try_pop(value) && value == 1);
    CHECK(queue.try_pop(value) && value == 2);
    CHECK(queue.try_pop(value) && value == 3);
    CHECK(!queue.try_pop(value));
}

void test_full_empty_and_wraparound() {
    lfq::SPSCQueue<int, 4> queue;
    CHECK(queue.capacity() == 3);
    int initial_value = 0;
    CHECK(!queue.try_pop(initial_value)); // empty at construction

    CHECK(queue.try_push(1));
    CHECK(queue.try_push(2));
    CHECK(queue.try_push(3));
    CHECK(!queue.try_push(4));

    int value = 0;
    CHECK(queue.try_pop(value) && value == 1);
    CHECK(queue.try_push(4));
    CHECK(queue.try_pop(value) && value == 2);
    CHECK(queue.try_pop(value) && value == 3);
    CHECK(queue.try_pop(value) && value == 4);
    CHECK(!queue.try_pop(value));

    for (int i = 0; i < 10000; ++i) {
        CHECK(queue.try_push(i));
        CHECK(queue.try_pop(value));
        CHECK(value == i);
    }
}

void test_minimum_capacity() {
    lfq::SPSCQueue<int, 2> queue;
    int value = -1;
    CHECK(queue.capacity() == 1);
    CHECK(!queue.try_pop(value));
    CHECK(queue.try_push(42));
    CHECK(!queue.try_push(43));
    CHECK(queue.try_pop(value) && value == 42);
    CHECK(!queue.try_pop(value));
}

void test_concurrent_stress() {
    constexpr std::size_t item_count = 10'000'000;
    lfq::SPSCQueue<std::size_t, 1 << 12> queue;
    std::atomic<bool> failed{false};

    std::thread producer([&] {
        for (std::size_t i = 0; i < item_count; ++i) {
            while (!queue.try_push(i)) {
                std::this_thread::yield();
            }
        }
    });

    std::thread consumer([&] {
        std::size_t expected = 0;
        std::size_t value = 0;
        while (expected < item_count) {
            if (queue.try_pop(value)) {
                if (value != expected) {
                    failed.store(true, std::memory_order_relaxed);
                }
                ++expected;
            } else {
                std::this_thread::yield();
            }
        }
    });

    producer.join();
    consumer.join();
    CHECK(!failed.load(std::memory_order_relaxed));
    CHECK(queue.size_approx() == 0);
}

void test_concurrent_minimum_capacity() {
    constexpr std::size_t item_count = 250'000;
    lfq::SPSCQueue<std::size_t, 2> queue; // one usable slot maximizes wraparound
    std::atomic<bool> failed{false};

    std::thread producer([&] {
        for (std::size_t i = 0; i < item_count; ++i) {
            while (!queue.try_push(i)) {
                std::this_thread::yield();
            }
        }
    });

    std::thread consumer([&] {
        std::size_t expected = 0;
        std::size_t value = 0;
        while (expected < item_count) {
            if (queue.try_pop(value)) {
                if (value != expected) {
                    failed.store(true, std::memory_order_relaxed);
                }
                ++expected;
            } else {
                std::this_thread::yield();
            }
        }
    });

    producer.join();
    consumer.join();
    CHECK(!failed.load(std::memory_order_relaxed));
}

void test_move_only_and_non_default_constructible() {
    lfq::SPSCQueue<std::unique_ptr<int>, 8> queue;
    CHECK(queue.try_push(std::make_unique<int>(42)));
    std::unique_ptr<int> output;
    CHECK(queue.try_pop(output));
    CHECK(output && *output == 42);

    struct NonDefault {
        explicit NonDefault(int v) noexcept : value(v) {}
        NonDefault(NonDefault&&) noexcept = default;
        NonDefault& operator=(NonDefault&&) noexcept = default;
        NonDefault(const NonDefault&) = delete;
        NonDefault& operator=(const NonDefault&) = delete;
        int value;
    };

    lfq::SPSCQueue<NonDefault, 4> non_default_queue;
    CHECK(non_default_queue.try_emplace(17));
    NonDefault result(0);
    CHECK(non_default_queue.try_pop(result));
    CHECK(result.value == 17);
}

struct Tracked {
    static inline int alive = 0;
    int value;

    explicit Tracked(int v) noexcept : value(v) { ++alive; }
    Tracked(const Tracked& other) noexcept : value(other.value) { ++alive; }
    Tracked(Tracked&& other) noexcept : value(other.value) { ++alive; }
    Tracked& operator=(const Tracked&) noexcept = default;
    Tracked& operator=(Tracked&&) noexcept = default;
    ~Tracked() noexcept { --alive; }
};

void test_destructor_destroys_remaining_elements() {
    Tracked::alive = 0;
    {
        lfq::SPSCQueue<Tracked, 8> queue;
        CHECK(queue.try_emplace(10));
        CHECK(queue.try_emplace(20));
        CHECK(queue.try_emplace(30));
        Tracked output(0);
        CHECK(queue.try_pop(output) && output.value == 10);
        CHECK(Tracked::alive == 3); // two queued + output
    }
    CHECK(Tracked::alive == 0);
}

struct MayThrowConstruction {
    static inline bool should_throw = true;
    int value{};
    explicit MayThrowConstruction(int v) {
        if (should_throw) {
            throw std::runtime_error("construction failed");
        }
        value = v;
    }
    MayThrowConstruction(MayThrowConstruction&& other) noexcept : value(other.value) {}
    MayThrowConstruction& operator=(MayThrowConstruction&&) noexcept = default;
};

void test_throwing_constructor_does_not_publish_slot() {

    lfq::SPSCQueue<MayThrowConstruction, 4> queue;
    bool threw = false;
    try {
        queue.try_emplace(7);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
    CHECK(queue.size_approx() == 0);
    MayThrowConstruction::should_throw = false;
    CHECK(queue.try_emplace(9));
    MayThrowConstruction output(0);
    CHECK(queue.try_pop(output));
    CHECK(output.value == 9);
}

struct MaybeThrowAssignment {
    static inline bool should_throw = false;
    int value{0};
    explicit MaybeThrowAssignment(int v = 0) noexcept : value(v) {}
    MaybeThrowAssignment(MaybeThrowAssignment&& other) noexcept : value(other.value) {}
    MaybeThrowAssignment& operator=(MaybeThrowAssignment&& other) {
        if (should_throw) {
            throw std::runtime_error("assignment failed before mutation");
        }
        value = other.value;
        return *this;
    }
};

void test_throwing_output_assignment_keeps_slot_published() {
    lfq::SPSCQueue<MaybeThrowAssignment, 4> queue;
    CHECK(queue.try_emplace(123));
    MaybeThrowAssignment output;
    MaybeThrowAssignment::should_throw = true;
    bool threw = false;
    try {
        (void)queue.try_pop(output);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
    CHECK(queue.size_approx() == 1);
    MaybeThrowAssignment::should_throw = false;
    CHECK(queue.try_pop(output));
    CHECK(output.value == 123);
}

struct MutatingThenThrowAssignment {
    static inline bool should_throw = false;
    static inline int alive = 0;
    int value{0};
    bool moved_from{false};

    explicit MutatingThenThrowAssignment(int v = 0) noexcept : value(v) { ++alive; }
    MutatingThenThrowAssignment(const MutatingThenThrowAssignment& other) noexcept
        : value(other.value), moved_from(other.moved_from) {
        ++alive;
    }
    MutatingThenThrowAssignment(MutatingThenThrowAssignment&& other) noexcept
        : value(other.value), moved_from(other.moved_from) {
        other.moved_from = true;
        ++alive;
    }
    MutatingThenThrowAssignment& operator=(MutatingThenThrowAssignment&& other) {
        other.value = -999;
        other.moved_from = true;
        if (should_throw) {
            throw std::runtime_error("assignment failed after source mutation");
        }
        value = other.value;
        return *this;
    }
    ~MutatingThenThrowAssignment() noexcept { --alive; }
};

void test_throwing_move_assignment_after_source_mutation() {
    MutatingThenThrowAssignment::alive = 0;
    MutatingThenThrowAssignment::should_throw = false;
    {
        lfq::SPSCQueue<MutatingThenThrowAssignment, 4> queue;
        CHECK(queue.try_emplace(123));
        MutatingThenThrowAssignment output(0);
        MutatingThenThrowAssignment::should_throw = true;
        bool threw = false;
        try {
            (void)queue.try_pop(output);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        CHECK(threw);
        // Basic guarantee: slot remains published and valid to destroy/retry.
        CHECK(queue.size_approx() == 1);
        MutatingThenThrowAssignment::should_throw = false;
        CHECK(queue.try_pop(output));
        CHECK(queue.size_approx() == 0);
        // Source was mutated prior to throwing.
        CHECK(output.value == -999);
    }
    CHECK(MutatingThenThrowAssignment::alive == 0);
}

void test_randomized_scheduling_stress() {
    constexpr std::size_t item_count = 200'000;
    constexpr std::uint64_t seed = 0xC0FFEE123456789ULL;
    lfq::SPSCQueue<std::size_t, 8> queue;
    std::atomic<bool> failed{false};

    std::thread producer([&] {
        std::mt19937_64 rng(seed);
        for (std::size_t i = 0; i < item_count; ++i) {
            if ((rng() & 0x7U) == 0U) {
                std::this_thread::yield();
            }
            while (!queue.try_push(i)) {
                std::this_thread::yield();
            }
        }
    });

    std::thread consumer([&] {
        std::mt19937_64 rng(seed ^ 0x9E3779B97F4A7C15ULL);
        std::size_t expected = 0;
        std::size_t value = 0;
        while (expected < item_count) {
            if ((rng() & 0x7U) == 0U) {
                std::this_thread::yield();
            }
            if (queue.try_pop(value)) {
                if (value != expected) {
                    failed.store(true, std::memory_order_relaxed);
                }
                ++expected;
            } else {
                std::this_thread::yield();
            }
        }
    });

    producer.join();
    consumer.join();
    CHECK(!failed.load(std::memory_order_relaxed));
    CHECK(queue.size_approx() == 0);
}

struct ConcurrentTracked {
    static inline std::atomic<std::int64_t> alive{0};
    static inline std::atomic<std::int64_t> constructed{0};
    static inline std::atomic<std::int64_t> destroyed{0};
    std::size_t value;

    explicit ConcurrentTracked(std::size_t v = 0) noexcept : value(v) {
        alive.fetch_add(1, std::memory_order_relaxed);
        constructed.fetch_add(1, std::memory_order_relaxed);
    }
    ConcurrentTracked(const ConcurrentTracked& other) noexcept : value(other.value) {
        alive.fetch_add(1, std::memory_order_relaxed);
        constructed.fetch_add(1, std::memory_order_relaxed);
    }
    ConcurrentTracked(ConcurrentTracked&& other) noexcept : value(other.value) {
        alive.fetch_add(1, std::memory_order_relaxed);
        constructed.fetch_add(1, std::memory_order_relaxed);
    }
    ConcurrentTracked& operator=(const ConcurrentTracked&) noexcept = default;
    ConcurrentTracked& operator=(ConcurrentTracked&&) noexcept = default;
    ~ConcurrentTracked() noexcept {
        alive.fetch_sub(1, std::memory_order_relaxed);
        destroyed.fetch_add(1, std::memory_order_relaxed);
    }
};

void test_concurrent_nontrivial_lifetime() {
    ConcurrentTracked::alive.store(0, std::memory_order_relaxed);
    ConcurrentTracked::constructed.store(0, std::memory_order_relaxed);
    ConcurrentTracked::destroyed.store(0, std::memory_order_relaxed);
    constexpr std::size_t item_count = 100'000;
    std::atomic<bool> failed{false};

    {
        lfq::SPSCQueue<ConcurrentTracked, 16> queue;
        std::thread producer([&] {
            for (std::size_t i = 0; i < item_count; ++i) {
                while (!queue.try_emplace(i)) {
                    std::this_thread::yield();
                }
            }
        });

        std::thread consumer([&] {
            std::size_t expected = 0;
            ConcurrentTracked out(0);
            while (expected < item_count) {
                if (queue.try_pop(out)) {
                    if (out.value != expected) {
                        failed.store(true, std::memory_order_relaxed);
                    }
                    ++expected;
                } else {
                    std::this_thread::yield();
                }
            }
        });

        producer.join();
        consumer.join();
    }

    CHECK(!failed.load(std::memory_order_relaxed));
    CHECK(ConcurrentTracked::alive.load(std::memory_order_relaxed) == 0);
    CHECK(ConcurrentTracked::constructed.load(std::memory_order_relaxed) ==
          ConcurrentTracked::destroyed.load(std::memory_order_relaxed));
}

struct CountedConstruction {
    static inline int constructions = 0;
    int value;
    explicit CountedConstruction(int v) noexcept : value(v) { ++constructions; }
    CountedConstruction(CountedConstruction&& other) noexcept : value(other.value) {
        ++constructions;
    }
    CountedConstruction& operator=(CountedConstruction&&) noexcept = default;
};

void test_full_queue_does_not_construct_rejected_item() {
    CountedConstruction::constructions = 0;
    lfq::SPSCQueue<CountedConstruction, 4> queue;
    CHECK(queue.try_emplace(1));
    CHECK(queue.try_emplace(2));
    CHECK(queue.try_emplace(3));
    const int before = CountedConstruction::constructions;
    CHECK(!queue.try_emplace(4));
    CHECK(CountedConstruction::constructions == before);
    CHECK(queue.size_approx() == 3);
}

void test_allocation_size_is_checked() {
    struct LargeSlot {
        char bytes[1024];
    };
    constexpr std::size_t huge_capacity =
        std::size_t{1} << (std::numeric_limits<std::size_t>::digits - 1);
    bool threw = false;
    try {
        lfq::SPSCQueue<LargeSlot, huge_capacity> impossible;
        (void)impossible;
    } catch (const std::bad_array_new_length&) {
        threw = true;
    }
    CHECK(threw);
}

void test_over_aligned_type() {
    struct alignas(128) OverAligned {
        explicit OverAligned(int v) noexcept : value(v) {}
        OverAligned(OverAligned&&) noexcept = default;
        OverAligned& operator=(OverAligned&&) noexcept = default;
        int value;
    };

    lfq::SPSCQueue<OverAligned, 4> queue;
    CHECK(queue.try_emplace(55));
    OverAligned output(0);
    CHECK(queue.try_pop(output));
    CHECK(output.value == 55);
}

void test_mutex_ring_queue_basics_and_concurrent() {
    // Minimum capacity, full/empty, wraparound
    lfq::MutexRingQueue<int, 2> small;
    int v = -1;
    CHECK(small.capacity() == 1);
    CHECK(!small.try_pop(v));
    CHECK(small.try_push(10));
    CHECK(!small.try_push(20));
    CHECK(small.try_pop(v) && v == 10);
    CHECK(!small.try_pop(v));

    lfq::MutexRingQueue<int, 4> wrap;
    for (int i = 0; i < 1000; ++i) {
        CHECK(wrap.try_push(i));
        CHECK(wrap.try_pop(v) && v == i);
    }

    // Move-only & non-default-constructible
    lfq::MutexRingQueue<std::unique_ptr<int>, 4> ptr_q;
    CHECK(ptr_q.try_push(std::make_unique<int>(77)));
    std::unique_ptr<int> ptr_out;
    CHECK(ptr_q.try_pop(ptr_out) && ptr_out && *ptr_out == 77);

    // Throwing constructor leaves queue unchanged
    MayThrowConstruction::should_throw = true;
    lfq::MutexRingQueue<MayThrowConstruction, 4> throw_q;
    bool threw = false;
    try {
        (void)throw_q.try_emplace(1);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
    MayThrowConstruction::should_throw = false;
    CHECK(throw_q.try_emplace(42));
    MayThrowConstruction mout(0);
    CHECK(throw_q.try_pop(mout) && mout.value == 42);

    // Destructor drains live elements
    Tracked::alive = 0;
    {
        lfq::MutexRingQueue<Tracked, 8> dq;
        CHECK(dq.try_emplace(1));
        CHECK(dq.try_emplace(2));
        CHECK(Tracked::alive == 2);
    }
    CHECK(Tracked::alive == 0);

    // Concurrent FIFO stress
    constexpr std::size_t item_count = 100'000;
    lfq::MutexRingQueue<std::size_t, 128> cq;
    std::atomic<bool> failed{false};
    std::thread producer([&] {
        for (std::size_t i = 0; i < item_count; ++i) {
            while (!cq.try_push(i)) {
                std::this_thread::yield();
            }
        }
    });
    std::thread consumer([&] {
        std::size_t out = 0;
        for (std::size_t expected = 0; expected < item_count; ++expected) {
            while (!cq.try_pop(out)) {
                std::this_thread::yield();
            }
            if (out != expected) {
                failed.store(true, std::memory_order_relaxed);
            }
        }
    });
    producer.join();
    consumer.join();
    CHECK(!failed.load(std::memory_order_relaxed));
}

int main() {
    test_basic_fifo();
    std::puts("[PASS] basic FIFO");
    test_full_empty_and_wraparound();
    std::puts("[PASS] full/empty and wraparound");
    test_minimum_capacity();
    std::puts("[PASS] minimum capacity");
    test_concurrent_stress();
    std::puts("[PASS] concurrent 10M-item stress");
    test_concurrent_minimum_capacity();
    std::puts("[PASS] concurrent capacity-2 stress");
    test_move_only_and_non_default_constructible();
    std::puts("[PASS] move-only and non-default-constructible types");
    test_destructor_destroys_remaining_elements();
    CHECK(Tracked::alive == 0);
    std::puts("[PASS] destructor drains remaining elements");
    test_throwing_constructor_does_not_publish_slot();
    std::puts("[PASS] throwing construction");
    test_throwing_output_assignment_keeps_slot_published();
    std::puts("[PASS] throwing output assignment");
    test_throwing_move_assignment_after_source_mutation();
    std::puts("[PASS] throwing move assignment after source mutation");
    test_randomized_scheduling_stress();
    std::puts("[PASS] randomized scheduling stress");
    test_concurrent_nontrivial_lifetime();
    std::puts("[PASS] concurrent non-trivial lifetime tracking");
    test_full_queue_does_not_construct_rejected_item();
    std::puts("[PASS] full queue does not construct rejected item");
    test_allocation_size_is_checked();
    std::puts("[PASS] oversized allocation rejected");
    test_over_aligned_type();
    std::puts("[PASS] over-aligned type");
    test_mutex_ring_queue_basics_and_concurrent();
    std::puts("[PASS] MutexRingQueue basics, lifetime, exception, and concurrent FIFO");
    std::puts("All tests passed.");
}
