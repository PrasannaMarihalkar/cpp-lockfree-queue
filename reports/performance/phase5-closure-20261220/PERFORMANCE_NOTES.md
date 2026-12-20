# Phase 5 Closure Performance Notes

- **The clean batching effect**: Once payload generation, validation, and object lifetime are held identical, batching (`B=1 → B=64`) monotonically improves `MatchedLifetimeBatchedSPSCQueue` throughput by **`3.79×` (8 B)**, **`2.25×` (64 B)**, and **`1.58×` (256 B)** — beating production single-item `SPSCQueue` by **`+10.5%` (8 B)**, **`+82.9%` (64 B)**, and **`+47.3%` (256 B)**.
- **Why `matched_spsc B=1` trails `prod spsc` (`-70.8%` at 8 B, `-18.7%` at 64 B)**: Verified directly in x86-64 disassembly — `probe_matched_push_batch_8` executes null/zero guards, clamping, and two-segment wraparound loop setup even when `n == 1`.
- **Cross-core acquire-refresh collapse**: Batching slashes `cons_refreshes` by **85× at 8 B** (`72,599 → 848`), **4.2× at 64 B**, and **4.5× at 256 B**, drastically reducing cross-core cache-line traffic.
- **Instrumentation changes numbers dramatically**: Adding `steady_clock::now()` per batch reduced `matched_spsc B=16` (8 B) throughput by **`-48.3%`** (`408.20 → 210.90 M/s`). Always keep throughput and latency runs strictly separate.
