# Phase 2 Performance Notes

Concise engineering takeaways from the WSL2 Ubuntu 24.04.4 LTS (`g++ 13.3.0 -O3`, Intel Core Ultra 5 125H) experiment on `bc5b12a`.

## Key observations

- **Cache-line separation & cached remote indices**: Separating `ProducerState` and `ConsumerState` into distinct `alignas(64)` blocks and caching the peer index keeps the fast path free of cross-core atomic loads on most operations. That aligns with SPSC sustaining ~536–541 M items/s median throughput versus ~8.4–8.7 M items/s for the bounded mutex ring (with `std::size_t` payloads and 65,535 usable slots).
- **Atomic synchronization vs. mutex contention**: In the 100,000-iteration ping-pong round-trip test, the mutex ring pays lock/unlock and contention costs on every transfer (~1.42–1.54 µs median) and exhibits heavy tail latency (39–69 µs at p99.9). SPSC keeps median round-trip latency at 288–302 ns and p99.9 under 1 µs (706–931 ns).
- **Run-to-run variability**: Constraining execution with `taskset -c 0,2` reduced SPSC throughput standard deviation across the 3 invocations from **82.68 M/s** (unrestricted) to **39.44 M/s** (~52% lower variance). Unrestricted scheduling on a hybrid P/E-core CPU inside WSL2 is a likely contributor to the larger unrestricted variance.
- **What is NOT proven**: Hardware performance counters (`perf`) were unavailable, WSL2 virtualizes the CPU topology, and `taskset` is CPU-set-constrained rather than strict per-thread pinning. Do not generalize these exact figures to bare-metal servers or larger payload sizes.
