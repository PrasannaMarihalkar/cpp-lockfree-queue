# Phase 3 Validation Record

- **Date**: 2026-12-20
- **Environment**: WSL2 Ubuntu 24.04.4 LTS (`6.6.87.2-microsoft-standard-WSL2`), `g++ 13.3.0 -std=c++17 -O3 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -pthread`
- **Build**: PASS (0 warnings, `raw/build_phase3.log`)
- **Smoke (unrestricted)**: PASS (`raw/smoke_unrestricted.log`)
- **Smoke (`per-thread` CPU 0, 2)**: PASS (`raw/smoke_per_thread.log`)
- **Negative pin test (CPU 99)**: PASS — failed loudly with `Invalid argument` and non-zero exit (`raw/negative_pin_test.log`)
- **CSV integrity**: **540 / 540** rows verified (`sequence_verified=true`, `exit_code=0`)
- **Hardware counters (`perf`)**: UNAVAILABLE (`raw/perf_status.log`)
- **Native bare-metal Linux**: PENDING (not available in this session)
