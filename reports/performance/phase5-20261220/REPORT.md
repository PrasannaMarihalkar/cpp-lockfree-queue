# Phase 5 Performance Report — Batched SPSC & Atomic Amortization

> [!WARNING]
> **Superseded by Phase 5 Closure ([`../phase5-closure-20261220/REPORT.md`](../phase5-closure-20261220/REPORT.md)).**
> This initial Phase 5 report is preserved as historical evidence only. Subsequent review identified four confounders (documented in [`PHASE5_CLOSURE_AUDIT.md`](PHASE5_CLOSURE_AUDIT.md) and [`docs/RELEASE_AUDIT.md`](../../../docs/RELEASE_AUDIT.md)):
> 1. Storage-lifetime mismatch (`std::unique_ptr<T[]>` vs `std::allocator<T>` + `construct`/`launder`/`destroy`).
> 2. Asymmetric input preparation (pre-populated cyclic buffer vs fresh `T(i)` construction).
> 3. Runtime `% bs` modulo inside the `DirectPrebuilt` consumer loop (confounding 8 B throughput).
> 4. `sync_ops_per_item` counting only successful mutex calls (omitting failed full/empty lock acquisitions).

- **Date**: 2026-12-20
- **Repository**: `https://github.com/PrasannaMarihalkar/cpp-lockfree-queue`
- **Base commit**: `bc5b12a6e79288c128ac56f2548b4346c894fae8` (PR #3 merged)
- **Branch**: `experiment/phase5-batched-spsc`
- **Environment**: **WSL2** — Ubuntu 24.04.4 LTS (`6.6.87.2-microsoft-standard-WSL2`, Microsoft Hypervisor, host Intel Core Ultra 5 125H, `g++ 13.3.0 -O3 -DNDEBUG -std=c++17`). **Not native bare-metal Linux.**
- **Production source changes**: **None**.

---

## 1. Executive Summary

- **Correctness & sanitizers**: `BatchedSPSCQueue` passed Release unit/wraparound/split/stress tests (**0 warnings**), **ASan + UBSan** (**0 errors**), and **ThreadSanitizer** under `setarch x86_64 -R` (**0 data races**). Default-ASLR TSan hit WSL2 kernel 6.6's known high-entropy mapping error (`exit=66`, preserved in `raw/test_batched_spsc_queue_tsan_default_aslr.log`).
- **CSV integrity**: **450 / 450** rows verified (`sequence_verified=true`, `exit_code=0`).
- **Direct answer to the research question**:
  1. **On 8 B payloads (`per-thread 0,2`)**: Batching did **not** beat single-item `SPSCQueue` (`480.15 M/s`). `BatchedSPSCQueue` reached `118.01 / 148.91 / 202.04 / 203.03 M/s` (`0.25×–0.42×`) — consistent with x86-64 acquire/release compiling to ordinary `MOV`s while `std::copy_n` dispatch + batch-loop overhead dominates at 8 B. It still beat `DirectBatchMutexRingQueue` B=64 (`80.99 M/s`) by **2.51×**.
  2. **On 64 B payloads (`per-thread 0,2`)**: `BatchedSPSCQueue` jumped **2.83×–3.10×** over single-item `SPSCQueue` (`53.68` → **151.92–166.43 M/s**) and beat `DirectBatchMutexRingQueue` B=64 (`48.87 M/s`) by **3.29×–3.41×**. Crucially, **B=1 alone** already hit **151.92 M/s (`2.83×`)** at `2.0000` release stores/item — isolating that most of the 64 B jump came from `std::copy_n`/prebuilt-buffer transfer, while amortizing release stores from `2.0000 → 0.1309`/item (B=16) added **+9.6%**.
  3. **On 256 B payloads (`per-thread 0,2`)**: `BatchedSPSCQueue` hit **29.46–40.98 M/s** (**1.41×–1.96×** over single-item `SPSCQueue` at `20.89 M/s`, and up to **2.53×** over `DirectBatchMutexRingQueue` B=64 at `16.22 M/s`).
  4. **Batch-formation latency penalty (Phase 5G, 2 M/s paced 8 B arrival)**: Waiting for B=16 raised median end-to-end latency from **315 ns** (`B=1`) to **4,858 ns** (**15.4×**, p99 = `343 µs`, p99.9 = `424 µs`). A 2 µs flush deadline cut p50 back to **1,329 ns** (`occ=5.18`), but tail latency remained **350 µs / 430 µs**.
- **Pending / Unavailable**: Native bare-metal Linux (**PENDING**); `perf` hardware counters (**UNAVAILABLE**, `perf_event_paranoid = 2`); formal model checking via Relacy/CDSChecker (**NOT EXECUTED**).

---

## 2. Phase 4 Review Summary

See [`PHASE4_REVIEW.md`](PHASE4_REVIEW.md). All **450 / 450** Phase 4 CSV rows were verified and match `reports/performance/phase4-20261220/REPORT.md` verbatim.

---

## 3. Full Phase 5 Results (WSL2 `per-thread` `0,2`, 15 reps/config)

*(5,000,000 items × 5 reps × 3 invocations, usable capacity `65,535`. `Ops/i` = measured release stores/item for SPSC variants, mutex locks/item for mutex variants. `Occ` = avg items per consumer batch. `Part` = avg partial batches per rep.)*

| B | Queue | Bs | TP Med (M/s) | TP Mean (M/s) | SD(`n-1`) | Ops/i | Occ | SvcMed (ns) | Res50 (ns) | Res99 (ns) | Res99.9 (ns) |
|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 8 | `spsc` | 1 | **480.15** | 485.25 | 111.03 | 2.0000 | 1.00 | N/A | N/A | N/A | N/A |
| 8 | `batched_spsc` | 1 | 118.01 | 119.57 | 22.59 | 2.0000 | 1.00 | 35 | 1,081,099 | 1,616,453 | 1,627,141 |
| 8 | `batched_spsc` | 4 | 148.91 | 149.04 | 8.39 | 0.5075 | 4.00 | 41 | 556,740 | 656,456 | 659,448 |
| 8 | `batched_spsc` | 16 | 202.04 | 199.37 | 11.01 | 0.1338 | 16.00 | 42 | 396,861 | 667,101 | 669,605 |
| 8 | `batched_spsc` | 64 | 203.03 | 203.69 | 9.22 | 0.0412 | 64.00 | 50 | 373,676 | 525,383 | 528,391 |
| 8 | `mutex` | 1 | 8.70 | 8.72 | 1.54 | 2.0000 | 1.00 | N/A | N/A | N/A | N/A |
| 8 | `direct_mutex` | 64 | 80.99 | 79.88 | 4.52 | 0.0335 | 64.00 | 73 | 369,898 | 477,242 | 483,949 |
| 64 | `spsc` | 1 | 53.68 | 56.99 | 10.77 | 2.0000 | 1.00 | N/A | N/A | N/A | N/A |
| 64 | `batched_spsc` | 1 | 151.92 | 143.55 | 35.34 | 2.0000 | 1.00 | 30 | 216,662 | 1,192,005 | 1,193,903 |
| 64 | `batched_spsc` | 4 | 162.79 | 164.09 | 26.66 | 0.5021 | 4.00 | 42 | 657 | 164,806 | 197,620 |
| 64 | `batched_spsc` | 16 | **166.43** | 167.50 | 18.20 | 0.1309 | 16.00 | 58 | 1,032 | 148,884 | 163,309 |
| 64 | `batched_spsc` | 64 | 160.87 | 159.75 | 11.63 | 0.0376 | 64.00 | 244 | 3,804 | 427,877 | 438,501 |
| 64 | `mutex` | 1 | 7.69 | 8.19 | 1.50 | 2.0000 | 1.00 | N/A | N/A | N/A | N/A |
| 64 | `direct_mutex` | 64 | 48.87 | 49.68 | 4.92 | 0.0321 | 64.00 | 230 | 1,055,329 | 1,511,931 | 1,530,547 |
| 256 | `spsc` | 1 | 20.89 | 20.60 | 0.93 | 2.0000 | 1.00 | N/A | N/A | N/A | N/A |
| 256 | `batched_spsc` | 1 | 34.48 | 34.47 | 2.31 | 2.0000 | 1.00 | 40 | 1,007 | 211,615 | 301,096 |
| 256 | `batched_spsc` | 4 | **40.98** | 42.40 | 4.44 | 0.5040 | 4.00 | 78 | 3,139 | 117,343 | 135,645 |
| 256 | `batched_spsc` | 16 | 29.46 | 29.69 | 2.19 | 0.1262 | 16.00 | 490 | 2,643 | 158,938 | 316,954 |
| 256 | `batched_spsc` | 64 | 38.89 | 39.27 | 4.36 | 0.0323 | 64.00 | 1,276 | 5,720 | 56,223 | 63,901 |
| 256 | `mutex` | 1 | 5.71 | 5.77 | 0.71 | 2.0000 | 1.00 | N/A | N/A | N/A | N/A |
| 256 | `direct_mutex` | 64 | 16.22 | 16.02 | 1.60 | 0.0315 | 64.00 | 1,406 | 342,055 | 2,088,215 | 2,178,230 |

*(Full B=1/4/16/64 rows for `direct_mutex` are preserved in [`summary.csv`](summary.csv).)*

### Phase 5G — Deterministic Paced Arrival Model (2 M items/s, 8 B, `BatchedSPSCQueue`)

| Policy | Avg Occupancy | p50 (ns) | p99 (ns) | p99.9 (ns) |
|---|---:|---:|---:|---:|
| Immediate (`B=1`) | 1.00 | **315** | **15,558** | **48,720** |
| `batch=16` (no deadline) | 16.00 | 4,858 | 343,386 | 423,761 |
| `batch=16` (flush `2,000 ns`) | 5.18 | 1,329 | 349,638 | 429,812 |

*(Application-level arrival model, NOT pure queue-primitive latency.)*

---

## 4. Visualizations

![Batched SPSC vs Mutex 8B](charts/batched_spsc_vs_mutex_8b.svg)
![Batched SPSC vs Mutex 64B](charts/batched_spsc_vs_mutex_64b.svg)
![Batched SPSC vs Mutex 256B](charts/batched_spsc_vs_mutex_256b.svg)
![Batch formation latency](charts/batch_formation_latency.svg)

---

## 5. Limitations & Next Experiment

- WSL2 virtualized topology (physical P-core/E-core identities unverified); `perf` unavailable.
- **ARM64 caveat**: On weakly ordered architectures (ARM64 / Apple Silicon), `memory_order_release` / `acquire` emit hardware barriers (`STLR` / `LDAR`), so release-store amortization at 8 B may behave very differently than on x86-64.
- **Next recommended experiment**: Run `scripts/run_phase5_benchmarks.sh` on (1) **native bare-metal x86-64 Linux** with `perf stat` and (2) an **ARM64 Linux** host to test true barrier amortization under weak memory ordering, plus an **in-place placement/copy** comparison of `spsc` vs `batched_spsc` with identical payload generation work.
