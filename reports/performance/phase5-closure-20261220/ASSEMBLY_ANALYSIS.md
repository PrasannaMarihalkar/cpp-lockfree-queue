# x86-64 Assembly Analysis (and ARM64 Status)

- **Compiler**: `g++ (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0`
- **Flags**: `-std=c++17 -O3 -DNDEBUG -S -fverbose-asm` (disassembly via `objdump -drwC`)
- **Files**: [`assembly/x86_64/asm_probe.s`](assembly/x86_64/asm_probe.s), [`assembly/x86_64/asm_probe_objdump.txt`](assembly/x86_64/asm_probe_objdump.txt)
- **AArch64 / ARM64**: **NOT AVAILABLE** (`aarch64-linux-gnu-g++: NOT FOUND`; no ARM64 hardware connected). Do not claim AArch64 lowering was verified.

## Key Verified x86-64 Observations
1. **Zero hardware fences / locked ops**: Across all 6 probed functions (`probe_prod_spsc_{push,pop}_8`, `probe_matched_{push,pop}_batch_{8,64}`), there are **no** `mfence`, `lfence`, `sfence`, or `lock`-prefixed instructions. Under x86-64 TSO, `memory_order_acquire` loads and `memory_order_release` stores lower to ordinary `mov` instructions (e.g. `mov %rax, 0x40(%rdi)` at offset `0x22` in `probe_prod_spsc_push_8`, and `mov %r10, 0x40(%rdi)` at offset `0x394` in `probe_matched_push_batch_64`).
   - *Important*: Lowering to `mov` does **not** mean "free" — cross-core cache-line ownership transfers and MESI invalidations still occur when the peer reads the updated line.
2. **Why `matched_spsc B=1` trails `prod spsc` on 8 B (`127.76 vs. 438.13 M/s`)**:
   - `probe_prod_spsc_push_8` fast path is 10 instructions straight-line (no null check, no loop, no split-segment computation).
   - `probe_matched_push_batch_8` executes null/zero guards (`test %rsi,%rsi`, `test %rdx,%rdx`), `cmovbe`/`cmova` clamping, two-segment wraparound setup, and an indexed copy loop (`0x100..0x10f`) — paying substantial per-call overhead when `n == 1`.
3. **Automatic SSE vectorization at 64 B**: In `probe_matched_push_batch_64` (`0x300..0x335`) and `probe_matched_pop_batch_64` (`0x450..0x484`), GCC lowered `AllocatorTraits::construct` / move-assign into 4 pairs of 128-bit `movdqu`/`movups` instructions per 64-byte element, followed by a single `mov %r10, 0x40(%rdi)` release store at the end of the entire batch.
4. **Control-state layout confirmed in offsets**:
   - `0x08(%rdi)` = `storage_` pointer
   - `0x40(%rdi)` = `producer_.head` (`alignas(64)`)
   - `0x48(%rdi)` = `producer_.cached_tail`
   - `0x80(%rdi)` = `consumer_.tail` (`alignas(64)`)
   - `0x88(%rdi)` = `consumer_.cached_head`
