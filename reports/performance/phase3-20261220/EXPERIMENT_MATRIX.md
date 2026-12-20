# Phase 3 Experiment Matrix

| Experiment | Environment | Mode | Payloads (B) | Queues / Batch | Workload | Status |
|---|---|---|---|---|---|---|
| Build (`-Wall -Wextra -Wpedantic -Werror`) | WSL2 | N/A | 8, 64, 256 | all | compile | **COMPLETED (PASS, 0 warnings)** |
| Smoke (unrestricted) | WSL2 | `unrestricted` | 8 | spsc, mutex, batched 1/4/16/64 | 100k × 2 | **COMPLETED (PASS)** |
| Smoke (`per-thread`, CPU 0, 2) | WSL2 | `per-thread` | 8 | spsc | 100k × 2 | **COMPLETED (PASS)** |
| Negative pin test (CPU 99) | WSL2 | `per-thread` | 8 | spsc | must exit non-zero | **COMPLETED (PASS — failed loudly)** |
| Exp 3B/3C Unrestricted | WSL2 | `unrestricted` | 8, 64, 256 | spsc, mutex, batched 1/4/16/64 | 5M × 5 × 3 inv + 50k RT | **COMPLETED (270/270 rows PASS)** |
| Exp 3A/3B/3C Per-thread (`0,2`) | WSL2 | `per-thread` | 8, 64, 256 | spsc, mutex, batched 1/4/16/64 | 5M × 5 × 3 inv + 50k RT | **COMPLETED (270/270 rows PASS)** |
| Exp 3D Hardware counters (`perf`) | WSL2 | all | — | — | `cycles`, `instructions`, `cache-misses`, etc. | **UNAVAILABLE** (`perf` not installed, `perf_event_paranoid=2`) |
| Native bare-metal Linux matrix | Native Linux | `unrestricted`, `per-thread` | 8, 64, 256 | spsc, mutex, batched 1/4/16/64 | 20M × 7 × 3 inv + 100k RT | **PENDING** (no native Linux host in session) |
| Script smoke test (`run_phase3_benchmarks.sh`) | WSL2 | `per-thread` | 8 | spsc, mutex, batched 16 | smoke | **COMPLETED (see final handover)** |
