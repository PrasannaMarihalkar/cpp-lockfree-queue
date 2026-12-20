# Phase 5 Closure Methodology

- **Environment**: WSL2 Ubuntu 24.04.4 LTS (`6.6.87.2-microsoft-standard-WSL2`, Microsoft Hypervisor), host Intel Core Ultra 5 125H, `g++ 13.3.0 -std=c++17 -O3 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -pthread`.
- **Affinity**: `per-thread` mode calls `pthread_setaffinity_np` inside each worker (`producer=0`, `consumer=2`) and verifies the exact single-CPU mask via `pthread_getaffinity_np` before barrier release.
- **Workload**: `5,000,000` items × `5` reps × `3` independent invocations = **15 measured repetitions** per config (after validated warm-up).
- **Queue variants (all usable capacity `65,535`)**:
  - `spsc`: production `lfq::SPSCQueue<T, 65536>`
  - `matched_spsc`: `MatchedLifetimeBatchedSPSCQueue<T, 65536>` (`B = 1, 4, 16, 64`)
  - `preconstructed_spsc`: original Phase 5 `BatchedSPSCQueue<T, 65536>` (`B = 1, 16, 64`)
  - `mutex`: production `lfq::MutexRingQueue<T, 65536>`
  - `direct_mutex`: Phase 4 `DirectBatchMutexRingQueue<T, 65536>` (`B = 16, 64`)
- **Synchronization counters**: Thread-local exact counts (`prod_syncs`, `cons_syncs`, `prod_refreshes`, `cons_refreshes`, `full_obs`, `empty_obs`, `partial_batches`, `prod_batch_occ`, `cons_batch_occ`).
- **Statistics**: Median, mean, sample SD (`n - 1`), min/max across all 15 reps; nearest-rank percentiles (`ceil(p * N) - 1`, no interpolation).
