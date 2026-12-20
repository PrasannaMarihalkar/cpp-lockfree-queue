# Phase 5 Validation Record

- **Date**: 2026-12-20
- **Environment**: WSL2 Ubuntu 24.04.4 LTS (`6.6.87.2-microsoft-standard-WSL2`), `g++ 13.3.0 -std=c++17`
- **`BatchedSPSCQueue` Release unit/min-cap/wraparound/split/stress**: **PASS** (0 warnings, `raw/test_batched_spsc_queue.log`)
- **`BatchedSPSCQueue` ASan + UBSan (`-fsanitize=address,undefined`)**: **PASS** (0 errors, `raw/test_batched_spsc_queue_asan.log`)
- **`BatchedSPSCQueue` ThreadSanitizer (default ASLR)**: **FAIL (exit 66)** — WSL2 kernel 6.6 high-entropy ASLR runtime error `FATAL: ThreadSanitizer: unexpected memory mapping` (preserved in `raw/test_batched_spsc_queue_tsan_default_aslr.log`)
- **`BatchedSPSCQueue` ThreadSanitizer (`setarch x86_64 -R`)**: **PASS** (0 data races, `raw/test_batched_spsc_queue_tsan.log`)
- **`phase5_benchmark` Release build (`-Wall -Wextra -Wpedantic -Werror`)**: **PASS** (0 warnings, `raw/build_phase5.log`)
- **CSV integrity**: **450 / 450** rows verified (`sequence_verified=true`, `exit_code=0`)
- **Phase 5G batch-formation study**: **PASS** (`raw/phase5g_batch_formation.log`)
- **`scripts/run_phase5_benchmarks.sh --mode=per-thread` smoke test**: **PASS** (`raw/script_smoke.log`)
- **`perf` hardware counters**: **UNAVAILABLE** (`raw/perf_status.log`)
- **Relacy / CDSChecker model checking**: **NOT EXECUTED**
- **Native bare-metal Linux**: **PENDING**
