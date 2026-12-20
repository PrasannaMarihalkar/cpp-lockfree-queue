# Phase 2 Forensic Audit Report

- **Audited directory**: `reports/performance/phase2-20261220/`
- **Audit date**: 2026-12-20
- **Repository checkpoint**: `bc5b12a6e79288c128ac56f2548b4346c894fae8` (PR #3 merged)
- **Original Phase 2 artifacts modified**: **None** (this audit file is additive only)

## 1. Files Inspected

- `reports/performance/phase2-20261220/REPORT.md`
- `reports/performance/phase2-20261220/PERFORMANCE_NOTES.md`
- `reports/performance/phase2-20261220/environment.txt`
- `reports/performance/phase2-20261220/summary.csv`
- `reports/performance/phase2-20261220/raw/{unrestricted_run1..3,constrained_0_2_run1..3,build_tests,build_benchmark,queue_tests,smoke_benchmark,perf_status}.log`
- `reports/performance/phase2-20261220/charts/{throughput_comparison,round_trip_latency}.svg`
- `scripts/run_phase2_benchmarks.sh`
- `benchmarks/benchmark.cpp`, `include/spsc_queue.hpp`, `include/mutex_queue.hpp`, `tests/tests.cpp`

## 2. Raw Run Verification

| Log File | Exit Code | Data Status | Notes |
|---|---:|---|---|
| `queue_tests.log` | 0 | 15/15 PASS | Zero warnings in `build_tests.log` |
| `smoke_benchmark.log` | 0 | verified | `--items 100000 --runs 2` |
| `unrestricted_run1.log` | 0 | verified | 20M × 7 throughput + 100k RT latency |
| `unrestricted_run2.log` | 0 | verified | 20M × 7 throughput + 100k RT latency |
| `unrestricted_run3.log` | 0 | verified | 20M × 7 throughput + 100k RT latency |
| `constrained_0_2_run1.log` | 0 | verified | `taskset -c 0,2`, 20M × 7 + 100k RT |
| `constrained_0_2_run2.log` | 0 | verified | `taskset -c 0,2`, 20M × 7 + 100k RT |
| `constrained_0_2_run3.log` | 0 | verified | `taskset -c 0,2`, 20M × 7 + 100k RT |
| `perf_status.log` | N/A | unavailable | `perf` not installed; `perf_event_paranoid = 2` |

Every single number in `summary.csv` matches the corresponding raw log line verbatim.

## 3. Independently Recomputed Statistics

*(All SD values explicitly separated into **sample SD** (`n - 1`) and **population SD** (`n`).)*

### Throughput (invocation medians, 20,000,000 items × 7 internal runs each, capacity 65,535, `std::size_t`)

| Mode | Implementation | Inv Medians (M items/s) | Mean of Medians | Median of Medians | Sample SD (`n-1`) | Pop SD (`n`) | Min–Max |
|---|---|---|---:|---:|---:|---:|---|
| Unrestricted | atomic SPSC ring | 442.76, 567.12, 599.32 | **536.40** | **567.12** | 82.68 | 67.51 | 442.76–599.32 |
| Unrestricted | bounded mutex ring | 7.17, 7.62, 10.53 | **8.44** | **7.62** | 1.82 | 1.49 | 7.17–10.53 |
| Constrained (`0,2`) | atomic SPSC ring | 577.45, 498.99, 545.26 | **540.57** | **545.26** | 39.44 | 32.20 | 498.99–577.45 |
| Constrained (`0,2`) | bounded mutex ring | 9.17, 9.71, 7.32 | **8.73** | **9.17** | 1.25 | 1.02 | 7.32–9.71 |

Throughput comparison ratios (distinct definitions kept separate):

| Mode | Ratio of Mean-of-Medians | Ratio of Median-of-Medians | Mean of Per-Invocation Ratios | Diff (Mean-of-Medians) |
|---|---:|---:|---:|---:|
| Unrestricted | **63.55×** (+6,255.5%) | 74.43× | 64.36× | +527.96 M items/s |
| Constrained (`0,2`) | **61.90×** (+6,089.7%) | 59.46× | 62.95× | +531.83 M items/s |

### Round-Trip Latency (100,000 samples after 10,000 warm-up, capacity 1,023, NOT one-way)

| Mode | Implementation | Medians (ns) | Mean of Meds | Sample SD (med) | p99 Values (ns) | p99.9 Values (ns) |
|---|---|---|---:|---:|---|---|
| Unrestricted | atomic SPSC ring | 302, 302, 297 | 300.33 | 2.89 | 427, 449, 502 | 842, 815, 862 |
| Unrestricted | bounded mutex ring | 1,476, 1,493, 1,536 | 1,501.67 | 30.92 | 4,274, 3,128, 7,835 | 46,686, 38,975, 64,737 |
| Constrained (`0,2`) | atomic SPSC ring | 288, 288, 295 | 290.33 | 4.04 | 466, 443, 372 | 931, 744, 706 |
| Constrained (`0,2`) | bounded mutex ring | 1,449, 1,424, 1,536 | 1,469.67 | 58.79 | 7,442, 8,817, 5,008 | 41,494, 52,028, 69,007 |

## 4. Discrepancies & Audit Corrections Found

1. **Terminology discrepancy in handover summary (NOT in `REPORT.md`)**: The Phase 2 prompt summary referred to `536.40`, `8.44`, `540.57`, and `8.73 M/s` as "median-of-medians". `REPORT.md` correctly labelled them **"mean of 3 invocation medians"**. The true **median-of-medians** values are `567.12` (unrestricted SPSC), `7.62` (unrestricted mutex), `545.26` (constrained SPSC), and `9.17` (constrained mutex).
2. **Unspecified SD convention**: `REPORT.md` printed `SD 82.68`, `1.82`, `39.44`, `1.25` without stating whether it used sample (`n-1`) or population (`n`) SD. Re-computation confirms these are **sample SD (`n-1`)**.
3. **Internal repetition granularity missing**: `benchmarks/benchmark.cpp` prints only the median and mean across its 7 internal runs; raw per-repetition samples are not logged.
4. **Ratio ambiguity**: `63.55×` and `61.90×` are ratios of **mean-of-medians**, whereas `74.43×` / `59.46×` are ratios of **median-of-medians**. Both are now explicitly recorded above.
5. **Percentile methodology**: `percentile()` in `benchmarks/benchmark.cpp` uses nearest-rank (`ceil(p * N) - 1`, no linear interpolation) on `N = 100,000` sorted `duration_cast<nanoseconds>` samples (warm-up of `10,000` excluded). At p99.9, index `99,899` leaves 100 tail samples above the cutoff — adequate for rough order-of-magnitude comparison, though still sensitive to WSL2 preemption.
6. **CPU topology wording qualification**: Phase 2 `REPORT.md` described CPUs `0` and `2` as `Core 0` and `Core 1` on `Socket 0`. That mapping is **strictly the virtualized topology exposed by the Microsoft WSL2 hypervisor** (9 virtualized cores × 2 threads = 18 logical CPUs). The physical Intel Core Ultra 5 125H has a hybrid 14-core / 18-thread architecture (P-cores, E-cores, LP E-cores); physical P-core vs. E-core identity of guest CPUs `0` and `2` is **not independently verified**.
7. **Unverified causal wording**: Phase 2 `PERFORMANCE_NOTES.md` attributed mutex p99.9 spikes to contention/futex wakeups and unrestricted variance to hybrid P/E scheduling. Without `perf` counters or native bare-metal core telemetry, those remain **plausible hypotheses, not demonstrated causes**.

## 5. Overall Audit Verdict

**PASS WITH QUALIFICATIONS.** All raw numbers in `summary.csv` and `REPORT.md` are authentic, complete, traceable to raw logs with exit code `0`, and verified FIFO output. Statistical methodology and environment wording require the explicit qualifications recorded in Section 4 above.
