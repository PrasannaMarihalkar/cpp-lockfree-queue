# Phase 5 Methodology

## Research Question
Can batching amortize SPSC atomic publication and reclamation sufficiently to improve application-level throughput, and what latency and batch-formation costs does that introduce?

## Implementations Compared (same capacity: 65,536 physical / 65,535 usable)
- `spsc`: unmodified `lfq::SPSCQueue<T, 65536>` (single-item acquire/release).
- `batched_spsc`: experimental `phase5::BatchedSPSCQueue<T, 65536>` (`B = 1, 4, 16, 64`, one `memory_order_release` store per non-empty batch).
- `mutex`: unmodified `lfq::MutexRingQueue<T, 65536>` (single-item mutex).
- `direct_mutex`: Phase 4 `phase4::DirectBatchMutexRingQueue<T, 65536>` (`B = 1, 4, 16, 64`, one `std::mutex` lock per batch).

## Latency Categories (kept strictly separate)
- **Category A (`batch_service_median_ns`)**: Uncontended single-threaded `try_push_batch` + `try_pop_batch` elapsed time (excludes contention & batch-formation wait).
- **Category B (`item_residence_{median,p99,p999}_ns`)**: Concurrent enqueue-ready timestamp to dequeue timestamp using preallocated `std::vector<steady_clock::time_point>` (first 10% excluded as warm-up).
- **Phase 5G (batch-formation arrival model)**: Deterministic paced arrival schedule (`2 M items/s`, 500 ns inter-arrival, busy-wait, no `sleep`), comparing `B=1` immediate, `B=16` no deadline, and `B=16` with 2,000 ns max wait flush.

## Statistical Conventions
- `5,000,000` items × `5` reps × `3` independent invocations = **15 measured repetitions** per config (after validated warm-up).
- Nearest-rank percentiles (`ceil(p * N) - 1`, no linear interpolation).
- Sample SD (`n - 1`) explicitly labelled.
- `sync_ops_per_item` = `(prod_syncs + cons_syncs) / items_transferred` — release stores for SPSC variants, mutex lock acquisitions for mutex variants.
