# Benchmark methodology

## What is measured

### Throughput

A single producer submits a sequence `0..N-1`; a single consumer receives the sequence and validates order and value. The elapsed interval starts after both worker threads have been created and reached the start gate. It ends when the consumer validates the final item. Thread-join overhead is excluded from the reported interval.

Each implementation gets one discarded warm-up run, followed by configurable measured repetitions. The program reports median and arithmetic mean throughput across those measured runs. Every repetition reports whether the complete sequence was verified.

The two throughput implementations have the same physical capacity, usable capacity, fixed storage model, and push/pop interface. One uses SPSC atomics; the other uses a mutex around a bounded ring. This comparison is more controlled than comparing a fixed ring against an unbounded `std::queue`, although mutex implementation details and payload-type costs still matter.

### Round-trip latency

The initiating thread pushes a token to the responder, waits for the echoed token, and measures the elapsed time. Reported median, p99, p99.9, and mean values are round-trip measurements. They are not one-way queue latency and should not be compared directly to network latency or application end-to-end latency.

## Running a useful experiment

1. Build in Release mode with the compiler and flags recorded.
2. Run several repetitions with enough items to make the measurement stable.
3. Record CPU model, microarchitecture, OS/kernel, compiler, standard library, CMake configuration, power mode, and whether virtualization is involved.
4. Record whether the threads were pinned, and which logical CPUs were selected.
5. Repeat on the actual deployment hardware before using results to make a design decision.
6. Preserve raw output; do not publish a single best run as if it were representative.

Linux example (choose CPU IDs appropriate to the machine):

```bash
lscpu
taskset -c 2,4 ./build/queue_benchmark --items 20000000 --runs 7
perf stat -e cycles,instructions,cache-misses,context-switches,cpu-migrations \
  taskset -c 2,4 ./build/queue_benchmark --items 20000000 --runs 7
```

Pinning can reduce scheduler migration noise but can also make a benchmark less representative if the chosen CPUs share a physical core, are interrupted heavily, or have different frequency behavior. `perf stat` may require Linux perf permissions and reports counters for the whole benchmark process; use it to compare controlled runs, not as a substitute for interpreting the workload.

## Known limitations

- The benchmark is a small standalone harness, not a complete benchmarking framework.
- `std::chrono::steady_clock` measurement overhead affects very short round trips.
- Busy waiting, `yield`, OS scheduling, interrupts, frequency scaling, and virtualization affect tail latency.
- The benchmark does not automatically set CPU affinity or isolate cores.
- The bounded mutex ring is a controlled baseline, not a universal representative of all mutex queues.
- Compare distributions and repeated-run variation, not only a mean or a peak throughput number.
