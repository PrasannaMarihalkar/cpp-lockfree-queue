# Phase 3 Performance Characterization Report — `cpp-lockfree-queue`

> **Post-review audit note:** See [`../phase4-20261220/REPORT.md`](../phase4-20261220/REPORT.md) for the follow-up direct-batching comparison and [`../../../docs/RELEASE_AUDIT.md`](../../../docs/RELEASE_AUDIT.md) (Finding R2-M4: `B=16/64` latency runs collected `3,125` samples rather than `50,000`).

- **Date**: 2026-12-20
- **Repository**: `https://github.com/PrasannaMarihalkar/cpp-lockfree-queue`
- **Base commit**: `bc5b12a6e79288c128ac56f2548b4346c894fae8` (PR #3 merged)
- **Branch**: `experiment/phase3-native-performance-lab`
- **Environment**: **WSL2** — Ubuntu 24.04.4 LTS (`6.6.87.2-microsoft-standard-WSL2`, Microsoft hypervisor, host Intel Core Ultra 5 125H, `g++ 13.3.0 -O3 -DNDEBUG -std=c++17`). **Not native bare-metal Linux.**
- **Production source changes**: **None** (isolated harness in `benchmarks/experiments/`).

---

## 1. Executive Summary

- **540 / 540** measured CSV rows completed with `sequence_verified=true` and `exit_code=0` (`0` warnings under `-Wall -Wextra -Wpedantic -Werror`).
- **Negative affinity test passed**: requesting invalid CPU `99` via `pthread_setaffinity_np` failed loudly with `Invalid argument` and non-zero exit (no silent fallback).
- **Three core empirical findings (WSL2)**:
  1. **Payload-size cliff (synchronization → memory bandwidth)**: With `per-thread` pinning (`0,2`), SPSC median throughput drops **26.7×** from **532.48 M/s (8 B)** to **49.82 M/s (64 B)** to **19.93 M/s (256 B)**, collapsing the SPSC-over-mutex advantage from **71.2×** (8 B) to **6.76×** (64 B) to **3.69×** (256 B).
  2. **Batching amortizes lock overhead, not tail latency**: On 8 B payloads (`per-thread 0,2`), `batched_mutex` increases median throughput from **7.22 M/s** (B=1, `2.01` locks/item) to **114.46 M/s** (B=64, `0.035` locks/item) — still **4.65× slower** than single-item SPSC (**532.48 M/s**). On 256 B payloads, B=64 actually regresses vs. B=16 (**8.21 vs. 9.13 M/s**) while inflating full-batch p99/p99.9 round-trip latency to **137 µs / 384 µs**.
  3. **Strict per-thread pinning reduces SPSC variance**: `pthread_setaffinity_np` (`producer=0, consumer=2`) reduced 8 B SPSC sample SD across 15 reps from **135.56 M/s** (unrestricted) to **83.43 M/s**, and 256 B SD from **1.75 M/s** to **1.03 M/s**.
- **Pending / Unavailable**:
  - **Native bare-metal Linux execution**: **PENDING** (no bare-metal Linux host available in this session).
  - **Hardware performance counters (`perf`)**: **UNAVAILABLE** (`perf` not installed, `kernel.perf_event_paranoid = 2`).

---

## 2. Phase 2 Forensic Audit Summary

See [`../phase2-20261220/PHASE2_AUDIT.md`](../phase2-20261220/PHASE2_AUDIT.md). All raw Phase 2 numbers were verified against logs; discrepancies identified and corrected include distinguishing *mean of medians* (`536.40 M/s`) from *median of medians* (`567.12 M/s`), specifying sample SD (`n - 1`), and clarifying that WSL2's `9 cores × 2 threads` topology is virtualized (P-core/E-core identity unverified).

---

## 3. Experimental Configuration

- **Compiler**: `g++ (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0`, `-std=c++17 -O3 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -pthread`
- **Payloads**: `Payload<8>`, `Payload<64>`, `Payload<256>` (exact sizes enforced via `static_assert`, trivially copyable, zero heap allocations).
- **Queue capacity**: Throughput `65,536` physical (`65,535` usable); latency `1,024` physical (`1,023` usable).
- **Workload**: `5,000,000` items × `5` reps × `3` independent invocations = **`15` measured throughput repetitions** per configuration (after validated warm-up), plus `50,000` ping-pong round-trip latency iterations per invocation (after `10,000` warm-up).
- **Execution modes**:
  - `unrestricted`: OS-scheduled across permitted CPUs `0-17`.
  - `per-thread`: `pthread_setaffinity_np` inside each worker (`producer=0`, `consumer=2`), verified via `pthread_getaffinity_np` before barrier release.

---

## 4. Measured Results (WSL2, `summary.csv`)

### 4.1 Per-Thread Pinned (`producer=0, consumer=2`)

| Payload (B) | Queue | Batch | TP Median (M/s) | TP Mean (M/s) | Sample SD (`n-1`) | Locks/item | RT Med (ns) | RT p99 (ns) | RT p99.9 (ns) |
|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 8 | `spsc` | 1 | **532.48** | 503.80 | 83.43 | 0.0000 | 430 | 607 | 9,887 |
| 8 | `mutex` | 1 | 7.48 | 7.47 | 0.29 | 2.0000 | 2,163 | 11,470 | 97,954 |
| 8 | `batched_mutex` | 1 | 7.22 | 7.11 | 0.46 | 2.0099 | 1,913 | 9,958 | 124,054 |
| 8 | `batched_mutex` | 4 | 25.12 | 24.88 | 1.58 | 0.5070 | 1,905 | 9,255 | 84,547 |
| 8 | `batched_mutex` | 16 | 67.41 | 63.37 | 9.14 | 0.1313 | 1,931 | 8,517 | 70,411 |
| 8 | `batched_mutex` | 64 | 114.46 | 113.99 | 17.37 | 0.0349 | 2,336 | 46,908 | 167,209 |
| 64 | `spsc` | 1 | **49.82** | 51.46 | 4.28 | 0.0000 | 367 | 494 | 5,759 |
| 64 | `mutex` | 1 | 7.37 | 7.30 | 0.21 | 2.0000 | 1,836 | 10,396 | 115,914 |
| 64 | `batched_mutex` | 1 | 3.93 | 3.95 | 0.10 | 2.0810 | 1,897 | 9,917 | 93,451 |
| 64 | `batched_mutex` | 4 | 7.01 | 7.02 | 0.18 | 0.5713 | 1,981 | 10,398 | 102,441 |
| 64 | `batched_mutex` | 16 | 14.55 | 14.94 | 1.12 | 0.1681 | 2,508 | 24,921 | 268,380 |
| 64 | `batched_mutex` | 64 | 26.57 | 23.59 | 4.91 | 0.0769 | 11,072 | 43,120 | 298,045 |
| 256 | `spsc` | 1 | **19.93** | 19.86 | 1.03 | 0.0000 | 395 | 573 | 27,450 |
| 256 | `mutex` | 1 | 5.40 | 5.41 | 0.31 | 2.0000 | 1,792 | 10,107 | 100,318 |
| 256 | `batched_mutex` | 1 | 5.01 | 5.02 | 0.17 | 2.0216 | 1,927 | 10,590 | 101,738 |
| 256 | `batched_mutex` | 4 | 6.22 | 6.26 | 0.45 | 0.5797 | 2,453 | 30,907 | 199,490 |
| 256 | `batched_mutex` | 16 | 9.13 | 9.03 | 0.58 | 0.1516 | 10,386 | 45,004 | 241,464 |
| 256 | `batched_mutex` | 64 | 8.21 | 8.24 | 0.49 | 0.0588 | 17,398 | 137,404 | 383,596 |

*(RT latency for `spsc`/`mutex` is single-element round-trip; for `batched_mutex` it is full-batch-of-B round-trip. Neither is one-way queue latency.)*

### 4.2 Unrestricted Execution

| Payload (B) | Queue | Batch | TP Median (M/s) | TP Mean (M/s) | Sample SD (`n-1`) | Locks/item | RT Med (ns) | RT p99 (ns) | RT p99.9 (ns) |
|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 8 | `spsc` | 1 | **525.07** | 535.22 | 135.56 | 0.0000 | 410 | 552 | 10,471 |
| 8 | `mutex` | 1 | 6.58 | 6.71 | 0.33 | 2.0000 | 2,164 | 12,323 | 167,231 |
| 8 | `batched_mutex` | 1 | 6.60 | 6.54 | 0.28 | 2.0107 | 1,845 | 9,015 | 100,133 |
| 8 | `batched_mutex` | 4 | 23.10 | 23.23 | 1.80 | 0.5060 | 1,868 | 9,185 | 126,833 |
| 8 | `batched_mutex` | 16 | 68.74 | 67.10 | 6.03 | 0.1300 | 1,885 | 14,838 | 117,247 |
| 8 | `batched_mutex` | 64 | 122.20 | 121.00 | 16.60 | 0.0341 | 2,348 | 39,523 | 205,905 |
| 64 | `spsc` | 1 | **50.95** | 52.74 | 5.54 | 0.0000 | 360 | 531 | 11,863 |
| 64 | `mutex` | 1 | 6.61 | 6.70 | 0.35 | 2.0000 | 1,884 | 10,362 | 97,745 |
| 64 | `batched_mutex` | 1 | 3.99 | 4.02 | 0.36 | 2.0683 | 1,895 | 10,231 | 99,898 |
| 64 | `batched_mutex` | 4 | 6.97 | 7.02 | 0.32 | 0.5668 | 2,075 | 10,214 | 104,736 |
| 64 | `batched_mutex` | 16 | 15.56 | 15.69 | 1.14 | 0.1682 | 2,461 | 16,503 | 81,160 |
| 64 | `batched_mutex` | 64 | 25.89 | 25.49 | 2.74 | 0.0775 | 10,988 | 92,739 | 351,354 |
| 256 | `spsc` | 1 | **21.25** | 21.41 | 1.75 | 0.0000 | 393 | 569 | 11,793 |
| 256 | `mutex` | 1 | 4.95 | 4.70 | 0.56 | 2.0000 | 1,837 | 10,084 | 80,457 |
| 256 | `batched_mutex` | 1 | 4.71 | 4.70 | 0.23 | 2.0350 | 1,946 | 10,172 | 95,568 |
| 256 | `batched_mutex` | 4 | 6.78 | 6.84 | 0.53 | 0.5765 | 2,475 | 16,430 | 152,178 |
| 256 | `batched_mutex` | 16 | 9.50 | 9.66 | 0.71 | 0.1470 | 10,236 | 78,446 | 380,788 |
| 256 | `batched_mutex` | 64 | 7.59 | 7.83 | 0.92 | 0.0578 | 16,024 | 149,727 | 327,370 |

---

## 5. Visualizations

![Throughput by payload size](charts/throughput_by_payload.svg)
![Batched mutex throughput (8B)](charts/batching_throughput_8b.svg)
![Latency by payload size (per-thread pinned)](charts/latency_by_payload_pinned.svg)

---

## 6. Hardware Counters & Limitations

- `perf` is unavailable in this WSL2 image (`perf_event_paranoid = 2`). See `raw/perf_status.log`.
- WSL2 virtualizes CPU topology; physical P-core vs. E-core mapping for logical CPUs `0` and `2` cannot be independently verified.
- `BatchedMutexRingQueue` uses an extra staging `std::vector<T>` buffer in the worker harness, which adds one extra copy per item compared to in-place `SPSCQueue` / `MutexRingQueue` (clearly reflected in `batched_mutex` B=1 64 B scoring `3.93 M/s` vs. `mutex` `7.37 M/s`).
- These results do **not** establish production suitability for a trading system; that requires native bare-metal Linux with isolated cores, hardware counters, and real workload integration testing.

## 7. Next Recommended Experiment

Run `scripts/run_phase3_benchmarks.sh` on a **native bare-metal Linux** machine with two verified physical P-cores, `perf stat` enabled, and an **in-place span/view** batched queue (no staging buffer copy) to isolate pure lock amortization from staging-copy overhead.
