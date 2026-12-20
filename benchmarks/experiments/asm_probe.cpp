#include <cstddef>
#include <cstdint>

#include "batched_spsc_matched_queue.hpp"
#include "phase3_benchmark_support.hpp"
#include "spsc_queue.hpp"

// Isolated non-inlined probes for assembly inspection (x86-64 / AArch64).
using P8 = phase3::Payload<8>;
using P64 = phase3::Payload<64>;

extern "C" bool probe_prod_spsc_push_8(lfq::SPSCQueue<P8, 1024>& q, const P8& v) {
    return q.try_push(v);
}

extern "C" bool probe_prod_spsc_pop_8(lfq::SPSCQueue<P8, 1024>& q, P8& out) {
    return q.try_pop(out);
}

extern "C" std::size_t probe_matched_push_batch_8(
    phase5::MatchedLifetimeBatchedSPSCQueue<P8, 1024>& q, const P8* src, std::size_t n) {
    return q.try_push_batch(src, n);
}

extern "C" std::size_t probe_matched_pop_batch_8(
    phase5::MatchedLifetimeBatchedSPSCQueue<P8, 1024>& q, P8* dst, std::size_t n) {
    return q.try_pop_batch(dst, n);
}

extern "C" std::size_t probe_matched_push_batch_64(
    phase5::MatchedLifetimeBatchedSPSCQueue<P64, 1024>& q, const P64* src, std::size_t n) {
    return q.try_push_batch(src, n);
}

extern "C" std::size_t probe_matched_pop_batch_64(
    phase5::MatchedLifetimeBatchedSPSCQueue<P64, 1024>& q, P64* dst, std::size_t n) {
    return q.try_pop_batch(dst, n);
}
