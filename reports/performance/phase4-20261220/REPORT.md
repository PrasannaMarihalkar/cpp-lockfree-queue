# Phase 4 Performance Report — Direct vs. Staged Batching (`cpp-lockfree-queue`)

> **Post-review audit note:** See [`../../../docs/RELEASE_AUDIT.md`](../../../docs/RELEASE_AUDIT.md) (Finding R2-H1): the original Phase 4 binary used a runtime `% bs` modulo inside the `direct_mutex` loop (replaced with a wrap counter in current source). Re-run Phase 4 8 B comparisons before attributing the 8 B `direct < staged` difference solely to `std::copy_n` or lock pacing.

- **Date**: 2026-12-20
- **Repository**: `https://github.com/PrasannaMarihalkar/cpp-lockfree-queue`
- **Base commit**: `bc5b12a6e79288c128ac56f2548b4346c894fae8` (PR #3 merged)
- **Branch**: `experiment/phase4-direct-batching`
- **Environment**: **WSL2** — Ubuntu 24.04.4 LTS (`6.6.87.2-microsoft-standard-WSL2`, Microsoft Hypervisor, host Intel Core Ultra 5 125H, `g++ 13.3.0 -O3 -DNDEBUG -std=c++17`). **Not native bare-metal Linux.**
- **Production source changes**: **None**.

---

## 1. Executive Summary

- **Correctness & ThreadSanitizer**: `DirectBatchMutexRingQueue` passed all unit, wraparound, split-batch, partial-batch, and concurrent stress tests (`8/64/256` B, `B=1/4/16/64`) in both **Release** and **ThreadSanitizer (`-fsanitize=thread`)** with **0 warnings** and **0 data races**.
- **Matrix integrity**: **450 / 450** CSV rows completed with `sequence_verified=true` and `exit_code=0`.
- **Headline finding — payload-dependent reversal (NOT a uniform win!)**:
  1. **8 B payload**: `direct_mutex` was **slower** than `staged_mutex` for `B >= 4`: **-10.5%** (B=4), **-22.5%** (B=16), and **-34.4%** (B=64, `84.03 vs. 128.09 M/s`). Hypothesis (unverified without `perf`): tighter producer lock pressure and/or `std::copy_n` dispatch overhead vs. GCC's scalar loop.
  2. **64 B payload**: `direct_mutex` **dramatically outperformed** `staged_mutex` by **+115.9% to +249.6%** (`2.16×–3.50×`), and at **B=64** reached **54.86 M/s** — **+6.1% higher throughput than single-element `SPSCQueue` (51.73 M/s)**!
  3. **256 B payload**: `direct_mutex` outperformed `staged_mutex` by **+33.4% to +96.4%** (`1.33×–1.96×`), **eliminating** the Phase 3 B=64 regression (`17.37 vs. 9.14 M/s` — reaching **81.7%** of single-element `SPSCQueue`'s `21.25 M/s`).
  4. **Throughput ≠ latency**: Under saturated concurrent load, `direct_mutex` Category 2 per-item residence latency reached **8.0 µs median / 156 µs p99 / 162 µs p99.9** (64 B B=64) and **416 µs median / 1.47 ms p99 / 1.52 ms p99.9** (256 B B=64) because items wait inside a heavily occupied ring.
- **Terminology reminder**: `DirectBatchMutexRingQueue` eliminates the **intermediate staging refill**, but is **not zero-copy** (payloads are still copied into and out of ring storage). Effective `items/s × sizeof(T)` is **not** measured DRAM bandwidth.
- **Pending / Unavailable**: Native bare-metal Linux (**PENDING**); `perf` hardware counters (**UNAVAILABLE**, `perf_event_paranoid = 2`).

---

## 2. Phase 3 Review Summary

See [`PHASE3_REVIEW.md`](PHASE3_REVIEW.md). All **540 / 540** Phase 3 CSV rows were verified. Phase 3's `BatchedMutexRingQueue` allocated `std::vector<T>` before timing began, but refilled it with `buf[i] = T(sent + i)` on every batch inside the timed loop and used element-by-element modulo copies.

---

## 3. Staged vs. Direct Batching Results (WSL2 `per-thread` `0,2`, 15 reps/config)

*(5,000,000 items × 5 reps × 3 invocations, usable capacity `65,535`. `Lks/i` = measured `(prod_locks + cons_locks) / items`; theoretical floor = `2/B`. `Occ` = items per successful consumer batch. `SvcMed` = Category 1 uncontended push+pop batch service median ns. `Res{50,99,999}` = Category 2 concurrent enqueue-to-dequeue per-item residence ns.)*

| B | Queue | Bs | TP Med (M/s) | TP Mean (M/s) | SD(`n-1`) | Lks/i | Occ | SvcMed (ns) | Res50 (ns) | Res99 (ns) | Res99.9 (ns) |
|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 8 | `spsc` | 1 | **587.93** | 589.67 | 98.73 | 0.0000 | 1.00 | N/A | N/A | N/A | N/A |
| 8 | `mutex` | 1 | 9.08 | 9.46 | 1.18 | 2.0000 | 1.00 | N/A | N/A | N/A | N/A |
| 8 | `staged_mutex` | 1 | 9.93 | 9.94 | 1.01 | 2.0095 | 1.00 | 57 | 3,173,654 | 4,579,058 | 4,615,608 |
| 8 | `staged_mutex` | 4 | 38.66 | 37.35 | 6.24 | 0.5086 | 4.00 | 58 | 1,889,180 | 3,099,905 | 3,115,302 |
| 8 | `staged_mutex` | 16 | 67.63 | 67.40 | 6.02 | 0.1347 | 16.00 | 62 | 657,060 | 832,631 | 838,354 |
| 8 | `staged_mutex` | 64 | **128.09** | 128.55 | 11.32 | 0.0360 | 64.00 | 108 | 330,132 | 470,924 | 474,312 |
| 8 | `direct_mutex` | 1 | 9.94 | 9.95 | 0.69 | 2.0090 | 1.00 | 58 | 2,543,491 | 5,764,257 | 5,767,654 |
| 8 | `direct_mutex` | 4 | 34.60 | 34.45 | 2.40 | 0.5086 | 4.00 | 60 | 1,549,853 | 2,357,986 | 2,379,588 |
| 8 | `direct_mutex` | 16 | 52.38 | 52.98 | 2.37 | 0.1393 | 16.00 | 63 | 460,238 | 668,583 | 672,057 |
| 8 | `direct_mutex` | 64 | 84.03 | 84.31 | 2.74 | 0.0385 | 64.00 | 82 | 297,273 | 430,068 | 431,878 |
| 64 | `spsc` | 1 | 51.73 | 52.54 | 2.20 | 0.0000 | 1.00 | N/A | N/A | N/A | N/A |
| 64 | `mutex` | 1 | 10.08 | 9.49 | 1.24 | 2.0000 | 1.00 | N/A | N/A | N/A | N/A |
| 64 | `staged_mutex` | 1 | 4.57 | 4.56 | 0.23 | 2.1009 | 1.00 | 58 | 498,878 | 2,296,027 | 2,671,818 |
| 64 | `staged_mutex` | 4 | 7.62 | 7.70 | 0.38 | 0.5774 | 4.00 | 63 | 118,298 | 534,497 | 560,814 |
| 64 | `staged_mutex` | 16 | 16.54 | 16.24 | 0.86 | 0.1657 | 16.00 | 94 | 1,433 | 54,030 | 57,081 |
| 64 | `staged_mutex` | 64 | 24.77 | 24.66 | 1.79 | 0.0799 | 64.00 | 224 | 19,754 | 343,238 | 415,024 |
| 64 | `direct_mutex` | 1 | 9.86 | 9.29 | 1.03 | 2.0136 | 1.00 | 60 | 47,179 | 2,000,605 | 2,073,769 |
| 64 | `direct_mutex` | 4 | 26.64 | 27.34 | 2.26 | 0.5075 | 4.00 | 63 | 2,009 | 457,159 | 481,172 |
| 64 | `direct_mutex` | 16 | 42.58 | 43.00 | 2.16 | 0.1374 | 16.00 | 95 | 5,190 | 362,133 | 369,718 |
| 64 | `direct_mutex` | 64 | **54.86** | 54.70 | 3.09 | 0.0424 | 64.00 | 241 | 8,024 | 155,781 | 161,940 |
| 256 | `spsc` | 1 | **21.25** | 21.27 | 0.68 | 0.0000 | 1.00 | N/A | N/A | N/A | N/A |
| 256 | `mutex` | 1 | 6.11 | 6.36 | 0.69 | 2.0000 | 1.00 | N/A | N/A | N/A | N/A |
| 256 | `staged_mutex` | 1 | 4.64 | 4.59 | 0.21 | 2.0927 | 1.00 | 62 | 1,127,793 | 2,363,102 | 2,447,724 |
| 256 | `staged_mutex` | 4 | 6.44 | 6.54 | 0.39 | 0.6054 | 4.00 | 94 | 597,373 | 2,048,080 | 2,079,771 |
| 256 | `staged_mutex` | 16 | 10.35 | 10.35 | 0.77 | 0.1420 | 16.00 | 443 | 2,895,060 | 3,317,541 | 3,350,956 |
| 256 | `staged_mutex` | 64 | 9.14 | 9.00 | 0.62 | 0.0600 | 64.00 | 1,605 | 367,782 | 1,748,762 | 1,775,213 |
| 256 | `direct_mutex` | 1 | 6.32 | 6.36 | 0.48 | 2.0262 | 1.00 | 65 | 2,822,397 | 5,041,026 | 5,248,894 |
| 256 | `direct_mutex` | 4 | 12.65 | 12.49 | 1.19 | 0.5068 | 4.00 | 114 | 890,517 | 2,030,255 | 2,039,284 |
| 256 | `direct_mutex` | 16 | 13.81 | 13.96 | 0.77 | 0.1342 | 16.00 | 473 | 839,857 | 2,452,368 | 2,563,770 |
| 256 | `direct_mutex` | 64 | **17.37** | 17.44 | 0.53 | 0.0382 | 64.00 | 1,456 | 416,341 | 1,469,598 | 1,519,064 |

### Direct vs. Staged Delta Table

| Payload | B=1 | B=4 | B=16 | B=64 |
|---:|---:|---:|---:|---:|
| **8 B** | +0.1% (`1.00×`) | **-10.5%** (`0.90×`) | **-22.5%** (`0.77×`) | **-34.4%** (`0.66×`) |
| **64 B** | **+115.9%** (`2.16×`) | **+249.6%** (`3.50×`) | **+157.5%** (`2.58×`) | **+121.5%** (`2.21×`) |
| **256 B** | **+36.1%** (`1.36×`) | **+96.4%** (`1.96×`) | **+33.4%** (`1.33×`) | **+90.1%** (`1.90×`) |

---

## 4. Visualizations

![Staged vs Direct 8B](charts/staged_vs_direct_8b.svg)
![Staged vs Direct 64B](charts/staged_vs_direct_64b.svg)
![Staged vs Direct 256B](charts/staged_vs_direct_256b.svg)
![Locks per item vs batch size](charts/locks_per_item_vs_batch.svg)
![Residence latency 64B direct](charts/residence_latency_64b_direct.svg)

---

## 5. Limitations & Threats to Validity

- **WSL2 virtualization**: Physical P-core vs. E-core mapping is not exposed; host preemption affects tail latency.
- **No `perf` hardware counters**: Cannot attribute the 8 B `direct < staged` reversal to branch mispredictions, `memcpy` call overhead, or L1 cache-line contention without hardware counters.
- **Prebuilt caller buffer asymmetry**: `direct_mutex` intentionally avoids per-batch `buf[i] = T(sent + i)` sequence generation inside the timed loop to isolate staging refill cost; real producers that construct fresh payloads each batch will still pay that payload-generation cost.
- **Saturated residence latency**: Category 2 residence timestamps include full-ring queuing delay when the producer outruns the consumer (explaining millisecond-scale readings on 8 B/256 B saturated queues).

## 6. Next Recommended Experiment

Run `scripts/run_phase4_benchmarks.sh` on **native bare-metal Linux** with two verified isolated P-cores and `perf stat` (`cycles`, `instructions`, `cache-misses`, `branch-misses`, `context-switches`) to pinpoint the exact microarchitectural cause of the 8 B `staged > direct` result, and add a **batched SPSC** comparison (amortizing `head`/`tail` release stores across B items) to test whether batched SPSC pulls further ahead at 64–256 B.
