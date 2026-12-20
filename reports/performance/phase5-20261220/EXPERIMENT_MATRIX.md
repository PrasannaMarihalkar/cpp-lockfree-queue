# Phase 5 Experiment Matrix

| Configuration | Environment | Status |
|---|---|---|
| `BatchedSPSCQueue` Release tests (min-cap, wraparound, split, stress) | WSL2 | **COMPLETED (PASS)** |
| `BatchedSPSCQueue` ASan + UBSan | WSL2 | **COMPLETED (PASS)** |
| `BatchedSPSCQueue` TSan (default ASLR) | WSL2 | **FAILED (WSL2 kernel 6.6 ASLR mapping exit 66, preserved)** |
| `BatchedSPSCQueue` TSan (`setarch x86_64 -R`) | WSL2 | **COMPLETED (PASS, 0 races)** |
| `spsc` / `batched_spsc` / `mutex` / `direct_mutex` (8/64/256 B, B=1/4/16/64, 5M × 5 × 3 inv) | WSL2 (`per-thread 0,2`) | **COMPLETED (450/450 rows PASS)** |
| Phase 5G deterministic batch-formation arrival study (2 M/s, 8 B) | WSL2 | **COMPLETED (PASS)** |
| `scripts/run_phase5_benchmarks.sh --mode=per-thread` smoke test | WSL2 | **COMPLETED (PASS)** |
| Hardware counters (`perf stat`) | WSL2 | **UNAVAILABLE** |
| Relacy / CDSChecker formal model check | — | **NOT EXECUTED** |
| Native bare-metal Linux (x86-64 / ARM64) | Native Linux | **PENDING** |
