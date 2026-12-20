# Phase 4 Experiment Matrix

| Configuration | Environment | Status |
|---|---|---|
| `DirectBatchMutexRingQueue` Release unit + split-wraparound + stress (8/64/256 B, B=1/4/16/64) | WSL2 | **COMPLETED (PASS)** |
| `DirectBatchMutexRingQueue` ThreadSanitizer (`-fsanitize=thread`) | WSL2 | **COMPLETED (PASS, 0 races)** |
| `phase4_benchmark` Release build (`-Wall -Wextra -Wpedantic -Werror`) | WSL2 | **COMPLETED (PASS, 0 warnings)** |
| Staged vs. direct + SPSC + mutex (`per-thread 0,2`, 8/64/256 B, B=1/4/16/64, 5M × 5 × 3 inv) | WSL2 | **COMPLETED (450/450 rows PASS)** |
| `scripts/run_phase4_benchmarks.sh --mode=per-thread` smoke test | WSL2 | **COMPLETED (PASS)** |
| Hardware performance counters (`perf stat`) | WSL2 | **UNAVAILABLE** (`perf` not installed, `perf_event_paranoid=2`) |
| Native bare-metal Linux matrix | Native Linux | **PENDING** |
