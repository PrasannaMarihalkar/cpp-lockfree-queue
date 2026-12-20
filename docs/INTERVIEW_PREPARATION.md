# Interview Preparation — `cpp-lockfree-queue`

*(Reviewer note: consider keeping this file local/private rather than on the public default branch if preferred for portfolio presentation.)*

## Pitches
- **60-second:** "I built a header-only C++17 bounded SPSC ring buffer focused on correctness details—acquire/release memory ordering, `alignas(64)` ownership separation with cached remote indices, C++17 allocator lifetime with `std::launder`, and documented exception guarantees. It's tested across GCC, Clang, MSVC, ASan+UBSan, and TSan, and backed by an audited WSL2 performance study including a matched-lifetime batched SPSC comparison and x86-64 disassembly inspection."
- **3-minute:** Walk through (1) strict SPSC contract vs MPSC/MPMC, (2) two happens-before edges (publication & reclamation), (3) C++17 object lifetime & why `try_pop` only gives the basic guarantee, and (4) how auditing my own Phase 5 benchmark uncovered storage/input/modulo confounders.
- **10-minute deep dive:** Add (5) `std::optional<T>` mutex baseline footprint (`16/72/264 B`), (6) `phase5_fair_benchmark` `B=1 → B=64` scaling & `cons_refreshes` collapse, (7) x86-64 disassembly (no `mfence`/`lock`, SSE 64 B moves), and (8) what remains unverified (bare-metal Linux, `perf`, ARM64 `LDAR`/`STLR`, Relacy/CDSChecker).

## Core Technical Q&A
- **SPSC vs MPSC/MPMC:** One writer per index (`head`, `tail`) removes the need for CAS loops and ABA reclamation.
- **Why acquire/release, not `seq_cst` or `relaxed`?** `relaxed` breaks publication/reclamation ordering on weakly ordered CPUs (and lets the compiler reorder slot writes past `head`); `seq_cst` adds an unnecessary total order (`MFENCE`/full barrier) that SPSC doesn't need.
- **Sentinel slot & power-of-two capacity:** Reserves 1 slot (`usable = Capacity - 1`) to distinguish empty (`head == tail`) from full (`(head + 1) & (Capacity - 1) == tail`) with bitmask wraparound.
- **False sharing & `alignas(64)`:** Separates `ProducerState` and `ConsumerState` onto distinct 64 B lines (noting 128 B lines exist on Apple Silicon/POWER).
- **`is_lock_free()`:** Checks only `producer_.head` and `consumer_.tail` atomics — never user-provided `T` construction, assignment, or destruction.
- **Why WSL2 ≠ bare-metal:** Virtualized topology hides physical P/E-core identities and adds hypervisor scheduling jitter (e.g., 28–404 µs arrival jitter in Phase 5G).
