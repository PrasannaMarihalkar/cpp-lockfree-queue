# Phase 5 Performance Notes

- **x86-64 release amortization vs. dispatch cost (8 B)**: Single-item `SPSCQueue` (`480.15 M/s`) beat `BatchedSPSCQueue` (`118–203 M/s`) at every batch size on 8 B payloads because x86-64 TSO compiles acquire/release to plain `MOV`s while `std::copy_n` + batch-loop checks dominate tiny payloads.
- **Transfer-mechanism effect dominates at 64 B**: `BatchedSPSCQueue` B=1 (`151.92 M/s`, `2.00` rel/item) already achieved **2.83×** over single-item `SPSCQueue` (`53.68 M/s`), showing most of the 64 B gain came from `std::copy_n` + prebuilt caller buffer rather than release amortization alone. Going B=1 → B=16 added another **+9.6%** (`166.43 M/s`) at `0.1309` rel/item.
- **Tail-latency & batch-formation cost**: Under a 2 M/s paced arrival stream (Phase 5G), waiting for B=16 inflated median latency **15.4×** (`315 → 4,858 ns`) and p99 **22×** (`15.6 → 343 µs`). A 2 µs flush deadline brought median down to `1,329 ns` (`occ=5.18`) without eliminating p99/p99.9 spikes.
- **Weak-memory caveat**: On ARM64 (not tested), `LDAR`/`STLR` barrier amortization may yield a substantially larger win for batched SPSC at 8 B than observed on x86-64.
