# Phase 4 Forensic Review

- **Date**: 2026-12-20
- **Reviewed directory**: `reports/performance/phase4-20261220/`
- **Historical files modified**: **None**

## 1. Programmatic Verification

- Total Phase 4 CSV rows: **450 / 450** (`sequence_verified=true`, `exit_code=0`).
- Headline recomputed statistics (`per-thread 0,2`, 15 reps/config):

| Payload | `spsc` Med (M/s) | `mutex` Med (M/s) | `staged_mutex` B=64 | `direct_mutex` B=64 | Direct/Staged |
|---:|---:|---:|---:|---:|---:|
| 8 B | 587.93 (`SD(n-1)=98.73`, `SD(n)=95.38`) | 9.08 (`1.18`/`1.14`) | 128.09 (`11.32`/`10.94`) | 84.03 (`2.74`/`2.65`) | **0.66× (-34.4%)** |
| 64 B | 51.73 (`2.20`/`2.12`) | 10.08 (`1.24`/`1.20`) | 24.77 (`1.79`/`1.73`) | 54.86 (`3.09`/`2.98`) | **2.21× (+121.5%)** |
| 256 B | 21.25 (`0.68`/`0.65`) | 6.11 (`0.69`/`0.66`) | 9.14 (`0.62`/`0.60`) | 17.37 (`0.53`/`0.51`) | **1.90× (+90.1%)** |

All numbers match `reports/performance/phase4-20261220/REPORT.md` verbatim.

## 2. Investigation of the 8-Byte Reversal (`direct_mutex < staged_mutex`)

Confirmed control-flow differences between `staged_mutex` and `direct_mutex` in `phase4_benchmark.cpp`:
1. **`std::copy_n` vs. inline scalar loop**: `direct_mutex` calls `std::copy_n` over two contiguous segments; at `8 B`, call/branch/length-check overhead relative to a single scalar assignment loop may matter (unproven without `perf` / assembly inspection).
2. **Producer pacing & lock contention**: In `staged_mutex`, the producer refills `buf[i] = T(sent + i)` between lock acquisitions, slightly spacing out lock attempts. Measured `locks/item` at 8 B B=64 was slightly **lower** for `staged_mutex` (`0.0360`) than `direct_mutex` (`0.0385`).
3. **Asymmetric payload generation work**: `direct_mutex` uses a pre-populated cyclic caller buffer (no per-batch sequence construction inside the timed loop), which isolates pure transfer + locking cost from payload generation, **not** identical producer compute.
4. **Wraparound & occupancy**: Both queues processed identical `items = 5,000,000` with identical `batch_occupancy` (`1.00`, `4.00`, `16.00`, `64.00`), so partial-batch waste was NOT the cause.
