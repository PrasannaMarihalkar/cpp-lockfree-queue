# Phase 5 Closure Experiment Matrix

| Configuration | Environment | Status |
|---|---|---|
| `MatchedLifetimeBatchedSPSCQueue` Release tests | WSL2 | **COMPLETED (PASS)** |
| `MatchedLifetimeBatchedSPSCQueue` ASan + UBSan | WSL2 | **COMPLETED (PASS)** |
| `MatchedLifetimeBatchedSPSCQueue` TSan (default ASLR) | WSL2 | **FAILED (exit 66, preserved)** |
| `MatchedLifetimeBatchedSPSCQueue` TSan (`setarch x86_64 -R`) | WSL2 | **COMPLETED (PASS, 0 races)** |
| x86-64 assembly probe (`-S -fverbose-asm` + `objdump -drwC`) | WSL2 | **COMPLETED (PASS)** |
| Fair matched-lifetime matrix (5 queues, 8/64/256 B, 5M × 5 × 3 inv) | WSL2 (`per-thread 0,2`) | **COMPLETED (495/495 rows PASS)** |
| Timestamp instrumentation overhead study | WSL2 (`per-thread 0,2`) | **COMPLETED (PASS, `-48.3%`)** |
| Audited Phase 5G arrival model (with arrival jitter) | WSL2 | **COMPLETED (PASS)** |
| `scripts/run_phase5_fair_benchmarks.sh` smoke test | WSL2 | **COMPLETED (PASS)** |
| AArch64 cross-compilation / ARM64 hardware | — | **UNAVAILABLE / PENDING** |
| Native bare-metal Linux + `perf stat` | Native Linux | **PENDING / UNAVAILABLE** |
| Relacy / CDSChecker model check | — | **PENDING** |
