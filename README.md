# cpp-lockfree-queue

A from-scratch, single-producer single-consumer (SPSC) lock-free ring buffer
in C++17, benchmarked against a mutex-protected `std::queue`. Built as
interview prep for low-latency / HFT-style roles — every design decision
below is something that has actually been asked in interviews for this kind
of role, not just trivia.

## What's in here

```
include/spsc_queue.hpp     the lock-free queue itself (the part that matters)
include/mutex_queue.hpp    baseline std::queue + std::mutex wrapper
benchmarks/benchmark.cpp   throughput + ping-pong latency harness
tests/tests.cpp            correctness + 10M-item concurrent stress test
benchmark_output.txt       raw output from a real benchmark run (see below)
CMakeLists.txt
```

Zero external dependencies — no gtest, no boost. `git clone`, build, run,
done.

## Build & run

```bash
mkdir build && cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
make -j        # or: mingw32-make -j4   (Windows/MSYS2)
./tests        # or ./tests.exe on Windows
./benchmark    # or ./benchmark.exe on Windows
```

For best numbers, pin each thread to a separate physical core (Linux):
```bash
taskset -c 2,4 ./benchmark
```

## Test results (verified)

```
[PASS] test_basic_fifo
[PASS] test_full_empty_boundaries
[PASS] test_concurrent_stress (10000000 items, in-order, none lost/duplicated)
[PASS] test_move_only_type

All tests passed.
```

The stress test is the one that matters: 10 million sequential integers
pushed from one thread, popped from another, asserted to arrive in order
with zero loss or duplication. If the acquire/release memory ordering in
`spsc_queue.hpp` were wrong, this test would fail — intermittently, not
every time, which is exactly the kind of bug that makes lock-free code
dangerous and why a large stress test exists at all rather than a small
sanity check.

## Benchmark results (measured)

Tested on a Windows 11 laptop, MSYS2/MinGW-w64, GCC 16.1.0, Release build
(`-O3 -DNDEBUG`):

```
=== Throughput benchmark (20,000,000 items, 65,536 capacity) ===
lock-free SPSC : 304,242,201 items/sec  (0.066 sec for 20M items)
mutex queue    :  19,142,209 items/sec  (1.045 sec for 20M items)

SPSC ping-pong latency, round-trip, 200,000 iterations
  min:       200 ns
  mean:      550 ns
  median:    400 ns
  p99:       600 ns
  p99.9:    1100 ns
  max:    19,228,400 ns   (single OS scheduling outlier, see note below)

Mutex ping-pong latency, round-trip, 200,000 iterations
  min:       400 ns
  mean:     6898 ns
  median:   1800 ns
  p99:     29,900 ns
  p99.9:  274,500 ns
  max:    24,451,300 ns   (single OS scheduling outlier, see note below)
```

Full raw output: [`benchmark_output.txt`](./benchmark_output.txt).

### Summary

| Metric          | Lock-free SPSC | Mutex queue   | Improvement |
|------------------|----------------|---------------|-------------|
| Throughput        | 304M items/sec | 19M items/sec | ~16x |
| Median latency     | 400 ns         | 1,800 ns      | ~4.5x |
| p99 latency         | 600 ns         | 29,900 ns     | ~50x |
| p99.9 latency        | 1,100 ns       | 274,500 ns    | ~250x |

The gap that matters most is **p99.9**, not the median: the mutex queue's
tail latency blows out under contention while the lock-free queue's stays
flat and predictable. In a latency-sensitive system, that predictability —
not the average case — is what determines whether you miss a deadline. Both
queues show a single ~20ms max outlier, which is OS thread-scheduling noise
(a context switch or page fault during the run), not a property of either
queue's design — it's the same order of magnitude on both, so it doesn't
change the comparison.

## Design decisions (the part interviewers actually probe)

**Why no CAS / compare_exchange?** CAS solves races between multiple
writers contending for the same atomic. In SPSC, `head_` only ever has one
writer (the producer) and `tail_` only ever has one writer (the consumer).
There is no race to resolve, so a CAS loop here would be solving a problem
that doesn't exist — and would be slower than the simple load/store pattern
used.

**Why cache-line padding?** `head_` and `tail_` are each written by one
thread and read by the other. If they share a 64-byte cache line, every
producer write invalidates that line in the consumer's cache (and vice
versa) via MESI, even though the consumer doesn't need the *exact* new
value most of the time. This is false sharing, and it's the single most
common reason a "lock-free" queue someone wrote without thinking about
memory layout is barely faster than a mutex. `alignas(64)` plus explicit
pad bytes puts `head_` and `tail_` on separate cache lines.

**Why acquire/release instead of seq_cst (the default)?** `seq_cst` adds a
global total-order guarantee across *all* atomics in the program, which
this queue doesn't need and which costs a full memory fence on most
architectures. Release on the publish side plus acquire on the consume
side gives exactly the happens-before guarantee required: if the consumer
observes the new `head_` value, it is guaranteed to also observe everything
the producer wrote before that store (the actual data in the slot) — no
weaker ordering would be correct, no stronger ordering is needed.

**Why cached indices (`cached_tail_` / `cached_head_`)?** Without them,
every `try_push` would need a fresh acquire-load of `tail_` (a potential
cross-core cache-line fetch) just to check if the queue is full — even
though it almost never actually is. Caching the last-seen value and only
re-checking the real atomic when the cache *suggests* full/empty cuts
cross-core traffic substantially. This is the same trick used in
LMAX-Disruptor-style ring buffers.

**Why power-of-two capacity?** Lets index wraparound use `& mask` instead
of `% capacity` — no integer division on the hot path.

**Why one wasted slot (capacity N usable = N minus 1)?** With only
`head`/`tail` indices, `head == tail` is ambiguous (it means both "empty"
and, if you let it, "full"). Keeping one slot always unused makes
`head == tail` mean *only* empty, and `next_head == tail` mean full — no
separate counter or boolean needed, which would itself need to be
synchronized and would reintroduce contention.

## Interview prep: questions this project should make you bulletproof on

**Conceptual / "explain it" questions**
- Walk me through what happens on a push and a pop, including every memory
  fence and why it's there.
- Why is this safe for one producer plus one consumer but not for two
  producers? (Two producers racing to read-modify-write `head_` need CAS;
  this design doesn't have that.)
- What's false sharing, and how would you detect it if you suspected it in
  production code? (`perf c2c` on Linux, or just reasoning about which
  variables are co-located and cross-thread-accessed.)
- What's the ABA problem, and does this design have it? (No — ABA is a CAS
  problem; this design never CASes, and the use of one wasted slot avoids
  needing a separate generation/version counter.)
- `memory_order_relaxed` vs `acquire` vs `release` vs `acq_rel` vs
  `seq_cst` — give a one-line definition and a concrete use case for each.
- Why fixed-size pre-allocated storage instead of a dynamically resizable
  queue? (malloc/free are not lock-free — they typically take an internal
  lock — so calling them on the hot path silently destroys the "lock-free"
  property and adds unpredictable latency tails.)

**"What would you change" / extension questions** (have an answer ready)
- How would you extend this to MPMC? (Each writer needs CAS on a shared
  index, or shard into per-producer SPSC queues with a fan-in stage —
  discuss the tradeoff: CAS-based MPMC is simpler but has retry storms
  under contention; sharding avoids that but adds fan-in latency and
  complexity.)
- How would you make this wait-free instead of just lock-free? (Lock-free
  guarantees *some* thread makes progress; wait-free guarantees *every*
  thread makes progress in a bounded number of steps. This SPSC queue is
  actually already wait-free per operation — no retry loops, no
  unbounded spinning inside push/pop themselves — worth pointing out if
  asked, since people often conflate the two terms.)
- How would you instrument this for production (queue depth alerting,
  dropped-message detection, latency histograms without adding overhead to
  the hot path)?
- What happens on weakly-ordered architectures like ARM versus x86's
  relatively strong default ordering? (x86 already provides
  acquire/release-like guarantees for normal loads/stores, so people
  sometimes don't notice missing fences when testing only on x86 — this
  code is portable because it explicitly specifies the orderings rather
  than relying on x86's stronger default behavior.)

**Practical follow-ups**
- Show me the assembly for `try_push` (compile with `-S` or use Compiler
  Explorer — be ready to point at the actual fence instruction, e.g. on
  x86 a release store is just a normal `mov` since x86's TSO model already
  provides that guarantee for free, which is itself a good thing to know
  and mention).
- What's your p99.9 latency and why does that matter more than your mean?
  (Tail latency is what determines whether you miss a trading window; a
  great mean with a bad p99.9 means you occasionally get it badly wrong,
  which in HFT is often worse than being consistently mediocre. This
  project's own numbers above are a live example: 4.5x better median but
  250x better p99.9 — the tail is where the real story is.)

## Resume bullet (use this, it's accurate)

> Implemented a lock-free SPSC ring buffer in C++17 with cache-line padding
> to eliminate false sharing and acquire/release memory ordering for
> correctness without seq_cst overhead; validated with a 10M-item
> concurrent ordering stress test; benchmarked against a mutex-protected
> std::queue, achieving 16x higher throughput and up to 250x lower p99.9
> latency under contention.
