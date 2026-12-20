# Phase 4 Performance Notes

1. **Removing staging refill is NOT universally faster — payload size flips the winner**:
   - At **8 B**, `direct_mutex` lost to `staged_mutex` by **10–34%** for B=4/16/64 (`84.03 vs. 128.09 M/s` at B=64). Possible causes (unproven without `perf`): tighter producer lock contention (notice `locks/item` rose slightly from `0.0360` to `0.0385`), and/or `std::copy_n` call overhead on tiny spans vs. an inline scalar loop.
   - At **64 B**, eliminating the staging refill delivered **+116% to +250%** throughput gains (`2.16×–3.50×`), pushing `direct_mutex` B=64 (**54.86 M/s**) slightly above single-element `SPSCQueue` (**51.73 M/s**)!
   - At **256 B**, `direct_mutex` delivered **+33% to +96%** gains and eliminated Phase 3's B=64 regression (`17.37 vs. 9.14 M/s`).
2. **Lock amortization closely follows `2/B`**: Measured `lock_acquisitions_per_item` converged tightly on the theoretical floor across saturated runs (`batch_occupancy` = exact `1.00`, `4.00`, `16.00`, `64.00`).
3. **Why saturated residence latency is orders of magnitude higher than uncontended service time**: Category 1 uncontended batch service time is only **57–241 ns** (8–64 B) and **62–1,605 ns** (256 B). Category 2 concurrent residence time hits **hundreds of µs to milliseconds** because a saturated producer keeps the 65,535-slot ring largely full, turning queueing delay into the dominant term!
