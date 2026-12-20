# Phase 5 Final Closure Report — Fair Matched-Lifetime Benchmarking

- **Date**: 2026-12-20
- **Repository**: `https://github.com/PrasannaMarihalkar/cpp-lockfree-queue`
- **Base commit**: `bc5b12a6e79288c128ac56f2548b4346c894fae8` (PR #3 merged)
- **Branch**: `experiment/phase5-batched-spsc`
- **Environment**: **WSL2** — Ubuntu 24.04.4 LTS (`6.6.87.2-microsoft-standard-WSL2`, Microsoft Hypervisor, host Intel Core Ultra 5 125H, `g++ 13.3.0 -std=c++17 -O3 -DNDEBUG`). **Not native bare-metal Linux; ARM64 not available.**
- **Production source changes**: **None**.

---

## 1. Executive Summary — Answer to the Central Research Question

> **Does batching itself improve SPSC performance when payload construction, movement, object lifetime, capacity, input preparation, output validation, and measurement boundaries are controlled?**

**YES — monotonically on every tested payload size (8 B, 64 B, 256 B) once the storage-lifetime and payload-preparation confounders are removed.**

| Payload | `prod spsc` | `matched B=1` (control) | `matched B=4` | `matched B=16` | `matched B=64` | **`B=64` vs. `B=1`** | **`B=64` vs. `prod spsc`** | **`rel/item` (B=64)** |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **8 B** | 438.13 M/s | 127.76 M/s (-70.8%) | 260.93 M/s | 376.74 M/s | **483.93 M/s** | **`3.79×` (+278.8%)** | **`1.10×` (+10.5%)** | `0.0337` |
| **64 B** | 19.42 M/s | 15.79 M/s (-18.7%) | 21.94 M/s | 29.41 M/s | **35.51 M/s** | **`2.25×` (+124.9%)** | **`1.83×` (+82.9%)** | `0.0312` |
| **256 B** | 15.08 M/s | 14.09 M/s (-6.5%) | 17.27 M/s | 21.99 M/s | **22.22 M/s** | **`1.58×` (+57.7%)** | **`1.47×` (+47.3%)** | `0.0313` |

*(WSL2 `per-thread 0,2`, 5M items × 5 reps × 3 invocations = 15 reps/config, usable capacity `65,535`, **495/495 CSV rows verified**.)*

### Key Closure Discoveries
1. **Confounder eliminated**: Original Phase 5's headline (`64 B batched_spsc B=1 = 151.92 M/s` vs `spsc = 53.68 M/s`) was caused by asymmetric payload preparation (cyclic pre-populated buffer vs. fresh `T(i)` construction). Under matched payload generation and validation, `matched B=1` (`15.79 M/s`) slightly trails `prod spsc` (`19.42 M/s`) — as expected from batch-API dispatch overhead!
2. **Genuine batching & acquire-refresh amortization**: Moving from `B=1` to `B=64` cut release stores/item from `2.0000` to `0.0312–0.0337` AND slashed cross-core `cons_refreshes` by **85× at 8 B** (`72,599 → 848`), **4.2× at 64 B** (`1,541,645 → 364,077`), and **4.5× at 256 B** (`1,208,394 → 269,140`).
3. **Timestamp instrumentation overhead is huge (`-48.3%`)**: Uninstrumented `matched_spsc B=16` (8 B, 2M items) achieved `408.20 M/s`; adding `steady_clock::now()` per batch dropped it to `210.90 M/s` (`raw/overhead_study.log`).
4. **Audited Phase 5G explains the high tail latencies**: `arrival_jitter` in WSL2 reached `p99 = 28–404 µs` and `p99.9 = 99–468 µs`, dominating `e2e_residence` even when `batch_form` stayed tight (`p50 = 2,122 ns / p99 = 2,920 ns` for the 2 µs flush policy, `3,848/3,885` deadline flushes, `raw/phase5g_fair_audit.log`).
5. **x86-64 assembly verified**: Zero `mfence`/`lfence`/`lock` instructions; `acquire`/`release` lower to plain `mov`; 64 B copies auto-vectorize to 4× `movdqu`/`movups` per element ([ASSEMBLY_ANALYSIS.md](ASSEMBLY_ANALYSIS.md)).

---

## 2. Complete Fair Comparison Table (WSL2 `per-thread 0,2`, 15 reps/config)

| B | Queue | Bs | TP Med (M/s) | TP Mean (M/s) | SD(`n-1`) | Sync/i | PRef | CRef | POcc | COcc |
|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 8 | `spsc` | 1 | 438.13 | 432.95 | 87.62 | 2.0000 | — | — | 1.00 | 1.00 |
| 8 | `matched_spsc` | 1 | 127.76 | 133.49 | 22.61 | 2.0000 | 23,344 | 72,599 | 1.00 | 1.00 |
| 8 | `matched_spsc` | 4 | 260.93 | 265.07 | 17.93 | 0.5022 | 78,417 | 6,630 | 3.97 | 4.00 |
| 8 | `matched_spsc` | 16 | 376.74 | 372.39 | 39.18 | 0.1270 | 54,719 | 6,947 | 15.50 | 16.00 |
| 8 | `matched_spsc` | 64 | **483.93** | 476.49 | 38.92 | 0.0337 | 55,691 | 848 | 55.43 | 64.00 |
| 8 | `preconstructed_spsc` | 64 | **641.95** | 631.42 | 82.02 | 0.0328 | — | — | 58.44 | 64.00 |
| 8 | `mutex` | 1 | 7.36 | 7.57 | 0.72 | 2.0000 | — | — | 1.00 | 1.00 |
| 8 | `direct_mutex` | 64 | 156.22 | 155.01 | 16.17 | 0.0316 | — | — | 62.44 | 64.00 |
| 64 | `spsc` | 1 | 19.42 | 19.49 | 0.86 | 2.0000 | — | — | 1.00 | 1.00 |
| 64 | `matched_spsc` | 1 | 15.79 | 15.99 | 0.64 | 2.0000 | 76 | 1,541,645 | 1.00 | 1.00 |
| 64 | `matched_spsc` | 4 | 21.94 | 21.98 | 0.62 | 0.5000 | 76 | 936,333 | 4.00 | 4.00 |
| 64 | `matched_spsc` | 16 | 29.41 | 29.39 | 0.63 | 0.1250 | 286 | 564,995 | 16.00 | 16.00 |
| 64 | `matched_spsc` | 64 | **35.51** | 35.12 | 1.19 | 0.0312 | 76 | 364,077 | 64.00 | 64.00 |
| 64 | `preconstructed_spsc` | 64 | 33.95 | 33.77 | 0.76 | 0.0313 | — | — | 64.00 | 64.00 |
| 64 | `mutex` | 1 | 4.35 | 4.18 | 0.61 | 2.0000 | — | — | 1.00 | 1.00 |
| 64 | `direct_mutex` | 64 | 17.50 | 17.03 | 1.52 | 0.0313 | — | — | 64.00 | 64.00 |
| 256 | `spsc` | 1 | 15.08 | 15.00 | 0.80 | 2.0000 | — | — | 1.00 | 1.00 |
| 256 | `matched_spsc` | 1 | 14.09 | 14.73 | 2.03 | 2.0000 | 2,282 | 1,208,394 | 1.00 | 1.00 |
| 256 | `matched_spsc` | 4 | 17.27 | 17.55 | 1.67 | 0.5001 | 3,356 | 787,055 | 4.00 | 4.00 |
| 256 | `matched_spsc` | 16 | 21.99 | 21.85 | 0.84 | 0.1251 | 2,664 | 442,657 | 15.98 | 16.00 |
| 256 | `matched_spsc` | 64 | **22.22** | 21.78 | 1.22 | 0.0313 | 2,196 | 269,140 | 63.79 | 64.00 |
| 256 | `preconstructed_spsc` | 64 | **22.61** | 22.59 | 0.70 | 0.0313 | — | — | 63.87 | 64.00 |
| 256 | `mutex` | 1 | 4.01 | 3.96 | 0.34 | 2.0000 | — | — | 1.00 | 1.00 |
| 256 | `direct_mutex` | 64 | 7.66 | 7.67 | 0.37 | 0.0313 | — | — | 64.00 | 64.00 |

*(All 495 rows, including `preconstructed_spsc` B=1/16 and `direct_mutex` B=16, are in [`summary.csv`](summary.csv).)*

---

## 5. Post-Review Methodological Qualifications (`docs/RELEASE_AUDIT.md`)

An independent four-reviewer release audit verified all **1,959 / 1,959** CSV rows across Phases 2–5-closure (0 raw-to-CSV mismatches) and documented the following exact qualifications:
- **Mutex failed-lock undercount**: In `summary.csv`, `direct_mutex` `sync_ops_per_item` counted only successful batch calls (correct for SPSC release stores, **not** for mutex locks, which also lock on empty/full returns). Including `full_obs + empty_obs`, actual lock acquisitions/item are `0.0340` (8 B B=64), `0.0743` (64 B B=64), and `0.0566` (256 B B=64); single-item `mutex` is `2.0268` / `2.0853` / `2.0665`.
- **8 B overlap & 256 B saturation**: At 8 B, `matched B=64` (`mean 476.49 ± SD 38.92`) overlaps `prod spsc` (`mean 432.95 ± SD 87.62`); at 256 B, `matched B=16` (`mean 21.85`) and `B=64` (`mean 21.78`) plateau. At 8 B, `cons_refreshes` fell 85× (`72,599 → 848`) while `prod_refreshes` rose 2.4× (`23,344 → 55,691`).
- **64 B / 256 B workload regime**: Using `std::vector<T> buf(1)` + full-padding zero-fill reduced `prod spsc` 64 B from `~50–54 M/s` (Phases 3–5) to `19.42 M/s`, placing 64 B in a producer-init-bound regime (`full_obs = 0`, `prod_refreshes = 76`).
- **Phase 5G & overhead study caveats**: Both auxiliary functions ran unpinned without a `ready`/`start` gate; `immediate (B=1)` suffered a `722,859 ns` median preemption artifact in `phase5g_fair_audit.log`, and the `-48.3%` overhead run included pre-join timing and 32 MB of timestamp-vector writes (not pure `steady_clock::now()` cost).
- **Phase 4/5 `% bs` confound**: Independent review discovered a runtime `% bs` modulo inside the `DirectPrebuilt` loop of `phase4_benchmark.cpp` and `phase5_benchmark.cpp` (fixed in this release with a wrap counter; historical Phase 4/5 CSVs reflect the original binaries).

## 6. Visualizations

![Fair comparison 8B](charts/fair_comparison_8b.svg)
![Fair comparison 64B](charts/fair_comparison_64b.svg)
![Fair comparison 256B](charts/fair_comparison_256b.svg)
![Release stores per item](charts/matched_releases_per_item.svg)

---

## 4. Phase 5 Acceptance Gates

| Gate | Status | Evidence |
|---|---|---|
| Gate 1 — Result audit | **PASS** | `../phase5-20261220/PHASE5_CLOSURE_AUDIT.md` |
| Gate 2 — Fair benchmark | **PASS** | `phase5_fair_benchmark.cpp`, `FAIRNESS_AUDIT.md`, 495/495 CSV rows |
| Gate 3 — Correctness & sanitizers | **PASS** | Release, ASan+UBSan, TSan (`setarch x86_64 -R`); default-ASLR exit 66 preserved |
| Gate 4 — Latency & overhead | **PASS** | Overhead `-48.3%`, audited Phase 5G arrival jitter |
| Gate 5 — Assembly | **PASS (x86-64) / PENDING (AArch64)** | `assembly/x86_64/asm_probe_objdump.txt`; no AArch64 cross-compiler |
| Gate 6 — Hardware | **PENDING** | WSL2 only; native x86-64, ARM64, and `perf` counters unavailable |
| Gate 7 — Reproducibility | **PASS** | `scripts/run_phase5_fair_benchmarks.sh` smoke test passed |
| Gate 8 — Final reporting | **PASS** | All docs, CSV, charts, raw logs, zero production edits |
