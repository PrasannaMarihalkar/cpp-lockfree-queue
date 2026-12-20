# Phase 2 Performance Characterization Report — `cpp-lockfree-queue`

- **Date**: 2026-12-20
- **Repository**: `https://github.com/PrasannaMarihalkar/cpp-lockfree-queue`
- **Base commit**: `bc5b12a6e79288c128ac56f2548b4346c894fae8` (PR #3 merged)
- **Branch**: `experiment/phase2-performance-characterization`
- **Source modifications**: None (read-only benchmark study of unmodified source)

> **Environment notice:** All measurements were collected inside **WSL2 (Ubuntu 24.04.4 LTS, kernel `6.6.87.2-microsoft-standard-WSL2`)** running under the Microsoft hypervisor on Windows 11. They are **not** native bare-metal Linux results.

---

## 1. Executive Summary

- All **15** correctness, lifetime, exception-safety, and concurrent stress tests passed cleanly with `g++ 13.3.0 -std=c++17 -O3 -DNDEBUG -Wall -Wextra -Wpedantic -Werror`.
- Across **6 independent benchmark invocations** (3 unrestricted, 3 CPU-set-constrained with `taskset -c 0,2`; each executing `20,000,000` items × `7` measured repetitions after warm-up, capacity `65,535`), every single invocation reported **`data verified`** and exit code `0`.
- **Throughput (mean of 3 invocation medians)**:
  - Unrestricted: SPSC **536.40 M items/s** (SD 82.68) vs. Mutex **8.44 M items/s** (SD 1.82) → **63.55×** (+527.96 M items/s).
  - Constrained (`taskset -c 0,2`): SPSC **540.57 M items/s** (SD 39.44) vs. Mutex **8.73 M items/s** (SD 1.25) → **61.90×** (+531.83 M items/s).
- **Round-trip latency (NOT one-way queue latency; 100,000 ping-pong iterations after 10,000 warm-up, capacity `1,023`)**:
  - Unrestricted median: SPSC **297–302 ns** vs. Mutex **1,476–1,536 ns** (**5.00×** higher for mutex).
  - Constrained median: SPSC **288–295 ns** vs. Mutex **1,424–1,536 ns** (**5.06×** higher for mutex).
  - **Tail latency (p99.9)**: SPSC remained **706–931 ns** across all 6 invocations, whereas the mutex ring reached **38,975–69,007 ns** (roughly 50–98× higher).
- **Hardware performance counters (`perf`)**: **Unavailable** — `perf` is not installed in this WSL2 image and no packages were installed or `sudo`/`sysctl` changes made per experiment rules.

---

## 2. Machine and Environment Specifications

Full raw output is stored in [`environment.txt`](environment.txt).

| Category | Observed Value |
|---|---|
| CPU | Intel(R) Core(TM) Ultra 5 125H (`x86_64`) |
| Topology (WSL2 view) | 1 socket, 9 cores/socket, 2 threads/core, 18 logical CPUs (`0-17`) |
| Caches (WSL2 `lscpu`) | L1d 432 KiB (9×), L1i 576 KiB (9×), L2 18 MiB (9×), L3 18 MiB (1×) |
| Host OS | Microsoft Windows 11 Home Single Language (`10.0.26300`, 64-bit) |
| Guest OS | Ubuntu 24.04.4 LTS (Noble Numbat) |
| Kernel | `6.6.87.2-microsoft-standard-WSL2 #1 SMP PREEMPT_DYNAMIC` |
| Virtualization | Microsoft Hypervisor (WSL2, full virtualization) |
| Compiler | `g++ (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0` (`clang++` not installed) |
| Build system | Direct `g++` Release flags (`cmake` / `ctest` not installed in WSL2) |
| Permitted CPUs | `Cpus_allowed_list: 0-17` |
| CPU governor | Not exposed (`/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor` missing) |
| `perf` / `perf_event_paranoid` | `perf` NOT FOUND / `2` |

---

## 3. Build and Validation Procedure

Built directly into `/tmp/cpp-lockfree-phase2-build` (outside the source tree):

```bash
g++ -std=c++17 -O3 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -pthread \
  -Iinclude tests/tests.cpp -o /tmp/cpp-lockfree-phase2-build/queue_tests

g++ -std=c++17 -O3 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -pthread \
  -Iinclude benchmarks/benchmark.cpp -o /tmp/cpp-lockfree-phase2-build/queue_benchmark
```

- **Warnings**: 0 (clean under `-Wall -Wextra -Wpedantic -Werror`).
- **Tests**: 15/15 passed (`raw/queue_tests.log`).
- **Smoke test**: `--items 100000 --runs 2` passed with `data verified` (`raw/smoke_benchmark.log`).

---

## 4. Benchmark Methodology

- **Throughput**: `lfq::SPSCQueue<std::size_t, 65536>` vs. `lfq::MutexRingQueue<std::size_t, 65536>` (usable capacity `65,535`). Two worker threads rendezvous at a start gate; timing runs from gate release until the consumer validates the final sequence value (`0..N-1`), excluding thread creation and join overhead. Each invocation runs 1 discarded (but validated) warm-up followed by 7 measured runs.
- **Round-trip latency**: Two queues (`outbound`, `inbound`, physical capacity `1,024`, usable `1,023`) ping-pong a `std::uint64_t` token between initiator and responder. 10,000 warm-up iterations precede 100,000 timed round trips using `std::chrono::steady_clock`. **This is round-trip latency, NOT one-way queue latency.**
- **CPU-set-constrained mode**: `taskset -c 0,2` restricts both threads to virtualized logical CPUs `0` (`Core 0`, `Socket 0`) and `2` (`Core 1`, `Socket 0`) as exposed by the WSL2 hypervisor (physical P-core/E-core identity unverified; see [`PHASE2_AUDIT.md`](PHASE2_AUDIT.md)). This is **CPU-set-constrained execution**, not strict per-thread pinning.

---

## 5. Measured Results

All raw logs are preserved in [`raw/`](raw/) and structured in [`summary.csv`](summary.csv).

### 5.1 Throughput (20,000,000 items × 7 runs per invocation, capacity 65,535)

| Mode | Inv | SPSC Median (M/s) | SPSC Mean (M/s) | Mutex Median (M/s) | Mutex Mean (M/s) | Ratio (SPSC/Mutex) | Data |
|---|---:|---:|---:|---:|---:|---:|---|
| Unrestricted | 1 | 442.76 | 448.99 | 7.17 | 7.20 | 61.75× | verified |
| Unrestricted | 2 | 567.12 | 573.43 | 7.62 | 7.61 | 74.43× | verified |
| Unrestricted | 3 | 599.32 | 601.71 | 10.53 | 10.60 | 56.92× | verified |
| Constrained (`0,2`) | 1 | 577.45 | 571.63 | 9.17 | 9.15 | 62.97× | verified |
| Constrained (`0,2`) | 2 | 498.99 | 483.64 | 9.71 | 9.70 | 51.39× | verified |
| Constrained (`0,2`) | 3 | 545.26 | 536.21 | 7.32 | 7.32 | 74.49× | verified |

- **Derived aggregate (unrestricted)**: SPSC mean of medians **536.40 M items/s** (SD 82.68, range 156.56); Mutex **8.44 M items/s** (SD 1.82); ratio **63.55×**.
- **Derived aggregate (`taskset -c 0,2`)**: SPSC mean of medians **540.57 M items/s** (SD 39.44, range 78.46); Mutex **8.73 M items/s** (SD 1.25); ratio **61.90×**.

![Throughput comparison](charts/throughput_comparison.svg)

### 5.2 Round-Trip Latency (NOT one-way; 100,000 ping-pong iterations, capacity 1,023)

| Mode | Inv | Impl | Median (ns) | p99 (ns) | p99.9 (ns) | Mean (ns) | Data |
|---|---:|---|---:|---:|---:|---:|---|
| Unrestricted | 1 | SPSC | 302 | 427 | 842 | 402.2 | verified |
| Unrestricted | 2 | SPSC | 302 | 449 | 815 | 364.5 | verified |
| Unrestricted | 3 | SPSC | 297 | 502 | 862 | 374.2 | verified |
| Unrestricted | 1 | Mutex | 1,476 | 4,274 | 46,686 | 1,735.5 | verified |
| Unrestricted | 2 | Mutex | 1,493 | 3,128 | 38,975 | 1,736.7 | verified |
| Unrestricted | 3 | Mutex | 1,536 | 7,835 | 64,737 | 1,844.2 | verified |
| Constrained (`0,2`) | 1 | SPSC | 288 | 466 | 931 | 336.3 | verified |
| Constrained (`0,2`) | 2 | SPSC | 288 | 443 | 744 | 343.0 | verified |
| Constrained (`0,2`) | 3 | SPSC | 295 | 372 | 706 | 322.8 | verified |
| Constrained (`0,2`) | 1 | Mutex | 1,449 | 7,442 | 41,494 | 1,776.7 | verified |
| Constrained (`0,2`) | 2 | Mutex | 1,424 | 8,817 | 52,028 | 1,744.0 | verified |
| Constrained (`0,2`) | 3 | Mutex | 1,536 | 5,008 | 69,007 | 1,902.6 | verified |

![Round-trip latency](charts/round_trip_latency.svg)

---

## 6. Hardware Performance Counters

Status: **Unavailable** (`raw/perf_status.log`). `perf` is not installed in this WSL2 Ubuntu 24.04.4 LTS environment, and `kernel.perf_event_paranoid` is `2`. Per the non-negotiable rules, no packages were installed and no kernel settings were modified.

---

## 7. Technical Interpretation & Limitations

1. **Throughput gap (~62–64×)**: Under this single-producer/single-consumer workload with `std::size_t` payloads, the SPSC ring avoids mutex lock/unlock overhead and uses cached remote indices so most pushes/pops avoid cross-core atomic loads. However, without `perf` counters or native bare-metal isolation, the exact breakdown between lock contention, futex slow-paths, cache coherence, and branch behavior is inferred from the algorithm rather than directly attributed by hardware counters.
2. **Effect of `taskset -c 0,2`**: Constraining the process to two distinct cores on Socket 0 cut SPSC invocation-to-invocation standard deviation roughly in half (**82.68 → 39.44 M items/s**) and slightly lowered median round-trip latency (**300.3 → 290.3 ns**). Because `taskset` does not strictly pin producer vs. consumer to separate cores, OS migration between CPU 0 and CPU 2 remains possible.
3. **Tail latency**: The mutex ring exhibits severe p99.9 spikes (**39–69 µs**) consistent with lock contention and kernel scheduling/futex wakeups under tight ping-pong loops, while SPSC stayed **< 1 µs (706–931 ns)** on every invocation.
4. **Threats to validity**:
   - WSL2 virtualization and hybrid Intel Core Ultra 5 125H topology (host has 14 physical cores / 18 threads, exposed as 9 virtualized cores × 2 threads in WSL2 — P-core vs. E-core scheduling differences are invisible to the guest).
   - No `perf` counters collected.
   - `std::chrono::steady_clock` measurement overhead contributes to very short round-trip timings (~300 ns).
   - The bounded mutex ring is a single baseline design, not representative of all mutex-based queues (e.g., batched queues).

## 8. Next Recommended Experiment

Run the same benchmark on **native bare-metal Linux** with:
1. Strict per-thread `pthread_setaffinity_np` pinning onto two isolated physical P-cores,
2. `perf stat` hardware counters (`cycles`, `instructions`, `cache-misses`, `context-switches`, `cpu-migrations`) scoped to a dedicated measurement harness, and
3. A **batching** comparison (push/pop N items per mutex acquisition) plus larger payload sizes (e.g., 64 B and 256 B) to separate synchronization overhead from memory-bandwidth limits.
