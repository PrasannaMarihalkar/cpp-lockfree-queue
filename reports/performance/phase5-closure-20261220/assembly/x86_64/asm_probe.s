	.file	"asm_probe.cpp"
# GNU C++17 (Ubuntu 13.3.0-6ubuntu2~24.04.1) version 13.3.0 (x86_64-linux-gnu)
#	compiled by GNU C version 13.3.0, GMP version 6.3.0, MPFR version 4.2.1, MPC version 1.3.1, isl version isl-0.26-GMP

# GGC heuristics: --param ggc-min-expand=100 --param ggc-min-heapsize=131072
# options passed: -mtune=generic -march=x86-64 -O3 -std=c++17 -fasynchronous-unwind-tables -fstack-protector-strong -fstack-clash-protection -fcf-protection
	.text
	.p2align 4
	.globl	probe_prod_spsc_push_8
	.type	probe_prod_spsc_push_8, @function
probe_prod_spsc_push_8:
.LFB4521:
	.cfi_startproc
	endbr64	
# /usr/include/c++/13/bits/atomic_base.h:505: 	return __atomic_load_n(&_M_i, int(__m));
	movq	64(%rdi), %rdx	#, _7
# <repo>/include/spsc_queue.hpp:166:         return (index + 1) & kMask;
	leaq	1(%rdx), %rax	#, tmp95
# <repo>/include/spsc_queue.hpp:166:         return (index + 1) & kMask;
	andl	$1023, %eax	#, _9
# <repo>/include/spsc_queue.hpp:92:         if (next_head == producer_.cached_tail) {
	cmpq	72(%rdi), %rax	# q_2(D)->producer_.cached_tail, _9
	je	.L2	#,
.L4:
# /usr/include/c++/13/bits/new_allocator.h:191: 	{ ::new((void *)__p) _Up(std::forward<_Args>(__args)...); }
	movq	8(%rdi), %rcx	# q_2(D)->storage_, q_2(D)->storage_
	movq	(%rsi), %rsi	# MEM[(const struct Payload &)v_3(D)], MEM[(const struct Payload &)v_3(D)]
	movq	%rsi, (%rcx,%rdx,8)	# MEM[(const struct Payload &)v_3(D)], *_15
# /usr/include/c++/13/bits/atomic_base.h:481: 	__atomic_store_n(&_M_i, __i, int(__m));
	movq	%rax, 64(%rdi)	#, _9,
# <repo>/include/spsc_queue.hpp:103:         return true;
	movl	$1, %eax	#, <retval>
	ret	
	.p2align 4,,10
	.p2align 3
.L2:
# /usr/include/c++/13/bits/atomic_base.h:505: 	return __atomic_load_n(&_M_i, int(__m));
	movq	128(%rdi), %rcx	#, _12
# <repo>/include/spsc_queue.hpp:93:             producer_.cached_tail = consumer_.tail.load(std::memory_order_acquire);
	movq	%rcx, 72(%rdi)	# _12, q_2(D)->producer_.cached_tail
# <repo>/include/spsc_queue.hpp:94:             if (next_head == producer_.cached_tail) {
	cmpq	%rcx, %rax	# _12, _9
	jne	.L4	#,
# <repo>/include/spsc_queue.hpp:95:                 return false;
	xorl	%eax, %eax	# <retval>
# <repo>/benchmarks/experiments/asm_probe.cpp:14: }
	ret	
	.cfi_endproc
.LFE4521:
	.size	probe_prod_spsc_push_8, .-probe_prod_spsc_push_8
	.p2align 4
	.globl	probe_prod_spsc_pop_8
	.type	probe_prod_spsc_pop_8, @function
probe_prod_spsc_pop_8:
.LFB4523:
	.cfi_startproc
	endbr64	
# /usr/include/c++/13/bits/atomic_base.h:505: 	return __atomic_load_n(&_M_i, int(__m));
	movq	128(%rdi), %rax	#, _7
# <repo>/include/spsc_queue.hpp:124:         if (tail == consumer_.cached_head) {
	cmpq	136(%rdi), %rax	# q_2(D)->consumer_.cached_head, _7
	je	.L7	#,
.L9:
# <repo>/include/spsc_queue.hpp:131:         T* const slot = std::launder(storage_ + tail);
	movq	8(%rdi), %rdx	# q_2(D)->storage_, q_2(D)->storage_
# <repo>/include/spsc_queue.hpp:132:         out = std::move(*slot);
	movq	(%rdx,%rax,8), %rdx	# *_14, *_14
# <repo>/include/spsc_queue.hpp:166:         return (index + 1) & kMask;
	addq	$1, %rax	#, tmp99
# <repo>/include/spsc_queue.hpp:166:         return (index + 1) & kMask;
	andl	$1023, %eax	#, tmp100
# <repo>/include/spsc_queue.hpp:132:         out = std::move(*slot);
	movq	%rdx, (%rsi)	# *_14, MEM[(struct Payload *)out_3(D)]
# /usr/include/c++/13/bits/atomic_base.h:481: 	__atomic_store_n(&_M_i, __i, int(__m));
	movq	%rax, 128(%rdi)	#, tmp100,
# <repo>/include/spsc_queue.hpp:137:         return true;
	movl	$1, %eax	#, <retval>
	ret	
	.p2align 4,,10
	.p2align 3
.L7:
# /usr/include/c++/13/bits/atomic_base.h:505: 	return __atomic_load_n(&_M_i, int(__m));
	movq	64(%rdi), %rdx	#, _10
# <repo>/include/spsc_queue.hpp:125:             consumer_.cached_head = producer_.head.load(std::memory_order_acquire);
	movq	%rdx, 136(%rdi)	# _10, q_2(D)->consumer_.cached_head
# <repo>/include/spsc_queue.hpp:126:             if (tail == consumer_.cached_head) {
	cmpq	%rdx, %rax	# _10, _7
	jne	.L9	#,
# <repo>/include/spsc_queue.hpp:127:                 return false;
	xorl	%eax, %eax	# <retval>
# <repo>/benchmarks/experiments/asm_probe.cpp:18: }
	ret	
	.cfi_endproc
.LFE4523:
	.size	probe_prod_spsc_pop_8, .-probe_prod_spsc_pop_8
	.p2align 4
	.globl	probe_matched_push_batch_8
	.type	probe_matched_push_batch_8, @function
probe_matched_push_batch_8:
.LFB4524:
	.cfi_startproc
	endbr64	
# <repo>/benchmarks/experiments/asm_probe.cpp:21:     phase5::MatchedLifetimeBatchedSPSCQueue<P8, 1024>& q, const P8* src, std::size_t n) {
	movq	%rsi, %rcx	# tmp132, src
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:90:         if (source == nullptr || requested_count == 0) {
	testq	%rsi, %rsi	# src
	je	.L15	#,
	testq	%rdx, %rdx	# n
	je	.L15	#,
# /usr/include/c++/13/bits/atomic_base.h:505: 	return __atomic_load_n(&_M_i, int(__m));
	movq	64(%rdi), %r9	#, _9
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:94:         std::size_t free_slots = (Capacity - 1) - ((head - producer_.cached_tail) & kMask);
	movq	%r9, %rax	# _9, tmp116
	notq	%rax	# tmp116
	addq	72(%rdi), %rax	# q_2(D)->producer_.cached_tail, tmp118
	andl	$1023, %eax	#, _13
# /usr/include/c++/13/bits/stl_algobase.h:238:       if (__b < __a)
	cmpq	%rax, %rdx	# _13, n
	movq	%rax, %rsi	# _13, <retval>
	cmovbe	%rdx, %rsi	# n,, <retval>
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:95:         if (free_slots < requested_count) {
	cmpq	%rdx, %rax	# n, _13
	jb	.L27	#,
.L20:
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:105:         const std::size_t first = std::min(n, Capacity - head);
	movl	$1024, %edx	#, tmp123
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:111:             AllocatorTraits::construct(allocator_, storage_ + i, source[first + i]);
	movq	8(%rdi), %r10	# q_2(D)->storage_, pretmp_84
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:105:         const std::size_t first = std::min(n, Capacity - head);
	subq	%r9, %rdx	# _9, tmp122
# /usr/include/c++/13/bits/stl_algobase.h:238:       if (__b < __a)
	cmpq	%rsi, %rdx	# <retval>, tmp122
	cmova	%rsi, %rdx	# tmp122,, <retval>, _66
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:106:         for (std::size_t i = 0; i < first; ++i) {
	testq	%rdx, %rdx	# _66
	je	.L21	#,
	leaq	(%r10,%r9,8), %r11	#, _80
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:106:         for (std::size_t i = 0; i < first; ++i) {
	xorl	%eax, %eax	# i
	.p2align 4,,10
	.p2align 3
.L17:
# /usr/include/c++/13/bits/new_allocator.h:191: 	{ ::new((void *)__p) _Up(std::forward<_Args>(__args)...); }
	movq	(%rcx,%rax,8), %r8	# MEM[(const struct Payload &)src_3(D) + i_6 * 8], MEM[(const struct Payload &)src_3(D) + i_6 * 8]
	movq	%r8, (%r11,%rax,8)	# MEM[(const struct Payload &)src_3(D) + i_6 * 8], MEM[(struct Payload *)_80 + i_6 * 8]
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:106:         for (std::size_t i = 0; i < first; ++i) {
	addq	$1, %rax	#, i
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:106:         for (std::size_t i = 0; i < first; ++i) {
	cmpq	%rdx, %rax	# _66, i
	jne	.L17	#,
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:110:         for (std::size_t i = 0; i < second; ++i) {
	movq	%rsi, %r8	# <retval>, second
	subq	%rdx, %r8	# _66, second
	je	.L19	#,
.L16:
	leaq	(%rcx,%rdx,8), %rcx	#, _82
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:110:         for (std::size_t i = 0; i < second; ++i) {
	xorl	%eax, %eax	# i
	.p2align 4,,10
	.p2align 3
.L18:
# /usr/include/c++/13/bits/new_allocator.h:191: 	{ ::new((void *)__p) _Up(std::forward<_Args>(__args)...); }
	movq	(%rcx,%rax,8), %rdx	# MEM[(const struct Payload &)_82 + i_5 * 8], MEM[(const struct Payload &)_82 + i_5 * 8]
	movq	%rdx, (%r10,%rax,8)	# MEM[(const struct Payload &)_82 + i_5 * 8], MEM[(struct Payload *)pretmp_84 + i_5 * 8]
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:110:         for (std::size_t i = 0; i < second; ++i) {
	addq	$1, %rax	#, i
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:110:         for (std::size_t i = 0; i < second; ++i) {
	cmpq	%r8, %rax	# second, i
	jne	.L18	#,
.L19:
# /usr/include/c++/13/bits/atomic_base.h:481: 	__atomic_store_n(&_M_i, __i, int(__m));
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:114:         producer_.head.store((head + n) & kMask, std::memory_order_release);
	addq	%rsi, %r9	# <retval>, tmp126
# <repo>/benchmarks/experiments/asm_probe.cpp:23: }
	movq	%rsi, %rax	# <retval>,
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:114:         producer_.head.store((head + n) & kMask, std::memory_order_release);
	andl	$1023, %r9d	#, tmp127
# /usr/include/c++/13/bits/atomic_base.h:481: 	__atomic_store_n(&_M_i, __i, int(__m));
	movq	%r9, 64(%rdi)	#, tmp127,
# <repo>/benchmarks/experiments/asm_probe.cpp:23: }
	ret	
	.p2align 4,,10
	.p2align 3
.L27:
# /usr/include/c++/13/bits/atomic_base.h:505: 	return __atomic_load_n(&_M_i, int(__m));
	movq	128(%rdi), %rsi	#, _16
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:96:             producer_.cached_tail = consumer_.tail.load(std::memory_order_acquire);
	movq	%rsi, 72(%rdi)	# _16, q_2(D)->producer_.cached_tail
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:98:             free_slots = (Capacity - 1) - ((head - producer_.cached_tail) & kMask);
	subq	%r9, %rsi	# _9, tmp119
	subq	$1, %rsi	#, tmp120
	andl	$1023, %esi	#, tmp121
# /usr/include/c++/13/bits/stl_algobase.h:238:       if (__b < __a)
	cmpq	%rdx, %rsi	# n, tmp121
	cmova	%rdx, %rsi	# tmp121,, n, <retval>
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:101:         if (n == 0) {
	testq	%rsi, %rsi	# <retval>
	jne	.L20	#,
.L15:
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:91:             return 0;
	xorl	%esi, %esi	# <retval>
# <repo>/benchmarks/experiments/asm_probe.cpp:23: }
	movq	%rsi, %rax	# <retval>,
	ret	
	.p2align 4,,10
	.p2align 3
.L21:
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:109:         const std::size_t second = n - first;
	movq	%rsi, %r8	# <retval>, second
	jmp	.L16	#
	.cfi_endproc
.LFE4524:
	.size	probe_matched_push_batch_8, .-probe_matched_push_batch_8
	.p2align 4
	.globl	probe_matched_pop_batch_8
	.type	probe_matched_pop_batch_8, @function
probe_matched_pop_batch_8:
.LFB4525:
	.cfi_startproc
	endbr64	
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:125:         if (destination == nullptr || maximum_count == 0) {
	testq	%rsi, %rsi	# dst
	je	.L33	#,
	testq	%rdx, %rdx	# n
	je	.L33	#,
# /usr/include/c++/13/bits/atomic_base.h:505: 	return __atomic_load_n(&_M_i, int(__m));
	movq	128(%rdi), %r10	#, _9
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:129:         std::size_t available = (consumer_.cached_head - tail) & kMask;
	movq	136(%rdi), %rax	# q_2(D)->consumer_.cached_head, tmp125
	movq	%rsi, %r8	# tmp141, dst
	subq	%r10, %rax	# _9, tmp125
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:129:         std::size_t available = (consumer_.cached_head - tail) & kMask;
	andl	$1023, %eax	#, _12
# /usr/include/c++/13/bits/stl_algobase.h:238:       if (__b < __a)
	cmpq	%rax, %rdx	# _12, n
	movq	%rax, %rsi	# _12, <retval>
	cmovbe	%rdx, %rsi	# n,, <retval>
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:130:         if (available < maximum_count) {
	cmpq	%rdx, %rax	# n, _12
	jb	.L48	#,
.L38:
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:140:         const std::size_t first = std::min(n, Capacity - tail);
	movl	$1024, %r11d	#, tmp130
# <repo>/benchmarks/experiments/asm_probe.cpp:26:     phase5::MatchedLifetimeBatchedSPSCQueue<P8, 1024>& q, P8* dst, std::size_t n) {
	pushq	%rbx	#
	.cfi_def_cfa_offset 16
	.cfi_offset 3, -16
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:148:             T* const slot = std::launder(storage_ + i);
	movq	8(%rdi), %rdx	# q_2(D)->storage_, pretmp_85
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:140:         const std::size_t first = std::min(n, Capacity - tail);
	subq	%r10, %r11	# _9, tmp129
# /usr/include/c++/13/bits/stl_algobase.h:238:       if (__b < __a)
	cmpq	%rsi, %r11	# <retval>, tmp129
	cmova	%rsi, %r11	# tmp129,, <retval>, _68
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:141:         for (std::size_t i = 0; i < first; ++i) {
	testq	%r11, %r11	# _68
	je	.L39	#,
	leaq	(%r10,%r11), %r9	#, tmp132
	leaq	(%rdx,%r10,8), %rax	#, ivtmp.94
	movq	%r8, %rcx	# dst, ivtmp.95
	leaq	(%rdx,%r9,8), %rbx	#, _19
	.p2align 4,,10
	.p2align 3
.L35:
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:143:             destination[i] = std::move(*slot);
	movq	(%rax), %r9	# *_30, *_30
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:141:         for (std::size_t i = 0; i < first; ++i) {
	addq	$8, %rax	#, ivtmp.94
	addq	$8, %rcx	#, ivtmp.95
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:143:             destination[i] = std::move(*slot);
	movq	%r9, -8(%rcx)	# *_30, MEM[(struct Payload *)_24]
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:141:         for (std::size_t i = 0; i < first; ++i) {
	cmpq	%rax, %rbx	# ivtmp.94, _19
	jne	.L35	#,
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:147:         for (std::size_t i = 0; i < second; ++i) {
	movq	%rsi, %r9	# <retval>, second
	subq	%r11, %r9	# _68, second
	je	.L37	#,
.L34:
	leaq	(%r8,%r11,8), %r8	#, _75
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:147:         for (std::size_t i = 0; i < second; ++i) {
	xorl	%eax, %eax	# i
	.p2align 4,,10
	.p2align 3
.L36:
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:149:             destination[first + i] = std::move(*slot);
	movq	(%rdx), %rcx	# *_39, *_39
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:147:         for (std::size_t i = 0; i < second; ++i) {
	addq	$8, %rdx	#, ivtmp.88
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:149:             destination[first + i] = std::move(*slot);
	movq	%rcx, (%r8,%rax,8)	# *_39, MEM[(struct Payload *)_75 + i_5 * 8]
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:147:         for (std::size_t i = 0; i < second; ++i) {
	addq	$1, %rax	#, i
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:147:         for (std::size_t i = 0; i < second; ++i) {
	cmpq	%r9, %rax	# second, i
	jne	.L36	#,
.L37:
# /usr/include/c++/13/bits/atomic_base.h:481: 	__atomic_store_n(&_M_i, __i, int(__m));
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:153:         consumer_.tail.store((tail + n) & kMask, std::memory_order_release);
	addq	%rsi, %r10	# <retval>, tmp135
# <repo>/benchmarks/experiments/asm_probe.cpp:28: }
	movq	%rsi, %rax	# <retval>,
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:153:         consumer_.tail.store((tail + n) & kMask, std::memory_order_release);
	andl	$1023, %r10d	#, tmp136
# /usr/include/c++/13/bits/atomic_base.h:481: 	__atomic_store_n(&_M_i, __i, int(__m));
	movq	%r10, 128(%rdi)	#, tmp136,
# <repo>/benchmarks/experiments/asm_probe.cpp:28: }
	popq	%rbx	#
	.cfi_def_cfa_offset 8
	ret	
	.p2align 4,,10
	.p2align 3
.L48:
	.cfi_restore 3
# /usr/include/c++/13/bits/atomic_base.h:505: 	return __atomic_load_n(&_M_i, int(__m));
	movq	64(%rdi), %rsi	#, _15
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:131:             consumer_.cached_head = producer_.head.load(std::memory_order_acquire);
	movq	%rsi, 136(%rdi)	# _15, q_2(D)->consumer_.cached_head
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:133:             available = (consumer_.cached_head - tail) & kMask;
	subq	%r10, %rsi	# _9, tmp127
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:133:             available = (consumer_.cached_head - tail) & kMask;
	andl	$1023, %esi	#, tmp128
# /usr/include/c++/13/bits/stl_algobase.h:238:       if (__b < __a)
	cmpq	%rdx, %rsi	# n, tmp128
	cmova	%rdx, %rsi	# tmp128,, n, <retval>
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:136:         if (n == 0) {
	testq	%rsi, %rsi	# <retval>
	jne	.L38	#,
.L33:
# <repo>/benchmarks/experiments/asm_probe.cpp:28: }
	xorl	%eax, %eax	#
	ret	
	.p2align 4,,10
	.p2align 3
.L39:
	.cfi_def_cfa_offset 16
	.cfi_offset 3, -16
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:146:         const std::size_t second = n - first;
	movq	%rsi, %r9	# <retval>, second
	jmp	.L34	#
	.cfi_endproc
.LFE4525:
	.size	probe_matched_pop_batch_8, .-probe_matched_pop_batch_8
	.p2align 4
	.globl	probe_matched_push_batch_64
	.type	probe_matched_push_batch_64, @function
probe_matched_push_batch_64:
.LFB4526:
	.cfi_startproc
	endbr64	
# <repo>/benchmarks/experiments/asm_probe.cpp:31:     phase5::MatchedLifetimeBatchedSPSCQueue<P64, 1024>& q, const P64* src, std::size_t n) {
	movq	%rsi, %rcx	# tmp146, src
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:90:         if (source == nullptr || requested_count == 0) {
	testq	%rsi, %rsi	# src
	je	.L54	#,
	testq	%rdx, %rdx	# n
	je	.L54	#,
# /usr/include/c++/13/bits/atomic_base.h:505: 	return __atomic_load_n(&_M_i, int(__m));
	movq	64(%rdi), %r10	#, _9
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:94:         std::size_t free_slots = (Capacity - 1) - ((head - producer_.cached_tail) & kMask);
	movq	%r10, %rax	# _9, tmp122
	notq	%rax	# tmp122
	addq	72(%rdi), %rax	# q_2(D)->producer_.cached_tail, tmp124
	andl	$1023, %eax	#, _13
# /usr/include/c++/13/bits/stl_algobase.h:238:       if (__b < __a)
	cmpq	%rax, %rdx	# _13, n
	movq	%rax, %r8	# _13, <retval>
	cmovbe	%rdx, %r8	# n,, <retval>
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:95:         if (free_slots < requested_count) {
	cmpq	%rdx, %rax	# n, _13
	jb	.L69	#,
.L59:
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:105:         const std::size_t first = std::min(n, Capacity - head);
	movl	$1024, %r9d	#, tmp129
	subq	%r10, %r9	# _9, tmp128
# /usr/include/c++/13/bits/stl_algobase.h:238:       if (__b < __a)
	cmpq	%r8, %r9	# <retval>, tmp128
	cmova	%r8, %r9	# tmp128,, <retval>, _66
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:106:         for (std::size_t i = 0; i < first; ++i) {
	testq	%r9, %r9	# _66
	je	.L60	#,
	movq	%r10, %rax	# _9, ivtmp.110
	leaq	(%r10,%r9), %r11	#, tmp130
	movq	%rcx, %rsi	# src, _67
	salq	$6, %rax	#, ivtmp.110
	salq	$6, %r11	#, _59
	subq	%rax, %rsi	# ivtmp.110, _67
	.p2align 4,,10
	.p2align 3
.L56:
# /usr/include/c++/13/bits/new_allocator.h:191: 	{ ::new((void *)__p) _Up(std::forward<_Args>(__args)...); }
	movdqu	(%rsi,%rax), %xmm0	# MEM[(const struct Payload &)_67 + ivtmp.110_78 * 1], tmp153
	movq	8(%rdi), %rdx	# q_2(D)->storage_, q_2(D)->storage_
	movups	%xmm0, (%rdx,%rax)	# tmp153, *_33
	movdqu	16(%rsi,%rax), %xmm1	# MEM[(const struct Payload &)_67 + ivtmp.110_78 * 1], tmp154
	movups	%xmm1, 16(%rdx,%rax)	# tmp154, *_33
	movdqu	32(%rsi,%rax), %xmm2	# MEM[(const struct Payload &)_67 + ivtmp.110_78 * 1], tmp155
	movups	%xmm2, 32(%rdx,%rax)	# tmp155, *_33
	movdqu	48(%rsi,%rax), %xmm3	# MEM[(const struct Payload &)_67 + ivtmp.110_78 * 1], tmp156
	movups	%xmm3, 48(%rdx,%rax)	# tmp156, *_33
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:106:         for (std::size_t i = 0; i < first; ++i) {
	addq	$64, %rax	#, ivtmp.110
	cmpq	%rax, %r11	# ivtmp.110, _59
	jne	.L56	#,
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:110:         for (std::size_t i = 0; i < second; ++i) {
	movq	%r8, %rsi	# <retval>, second
	subq	%r9, %rsi	# _66, second
	je	.L57	#,
.L55:
	salq	$6, %r9	#, tmp136
	salq	$6, %rsi	#, _79
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:109:         const std::size_t second = n - first;
	xorl	%eax, %eax	# ivtmp.105
	leaq	(%rcx,%r9), %rdx	#, _80
	.p2align 4,,10
	.p2align 3
.L58:
# /usr/include/c++/13/bits/new_allocator.h:191: 	{ ::new((void *)__p) _Up(std::forward<_Args>(__args)...); }
	movdqu	(%rdx,%rax), %xmm4	# MEM[(const struct Payload &)_80 + ivtmp.105_83 * 1], tmp158
	movq	8(%rdi), %rcx	# q_2(D)->storage_, q_2(D)->storage_
	movups	%xmm4, (%rcx,%rax)	# tmp158, *_42
	movdqu	16(%rdx,%rax), %xmm5	# MEM[(const struct Payload &)_80 + ivtmp.105_83 * 1], tmp159
	movups	%xmm5, 16(%rcx,%rax)	# tmp159, *_42
	movdqu	32(%rdx,%rax), %xmm6	# MEM[(const struct Payload &)_80 + ivtmp.105_83 * 1], tmp160
	movups	%xmm6, 32(%rcx,%rax)	# tmp160, *_42
	movdqu	48(%rdx,%rax), %xmm7	# MEM[(const struct Payload &)_80 + ivtmp.105_83 * 1], tmp161
	movups	%xmm7, 48(%rcx,%rax)	# tmp161, *_42
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:110:         for (std::size_t i = 0; i < second; ++i) {
	addq	$64, %rax	#, ivtmp.105
	cmpq	%rax, %rsi	# ivtmp.105, _79
	jne	.L58	#,
.L57:
# /usr/include/c++/13/bits/atomic_base.h:481: 	__atomic_store_n(&_M_i, __i, int(__m));
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:114:         producer_.head.store((head + n) & kMask, std::memory_order_release);
	addq	%r8, %r10	# <retval>, tmp142
# <repo>/benchmarks/experiments/asm_probe.cpp:33: }
	movq	%r8, %rax	# <retval>,
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:114:         producer_.head.store((head + n) & kMask, std::memory_order_release);
	andl	$1023, %r10d	#, tmp143
# /usr/include/c++/13/bits/atomic_base.h:481: 	__atomic_store_n(&_M_i, __i, int(__m));
	movq	%r10, 64(%rdi)	#, tmp143,
# <repo>/benchmarks/experiments/asm_probe.cpp:33: }
	ret	
	.p2align 4,,10
	.p2align 3
.L69:
# /usr/include/c++/13/bits/atomic_base.h:505: 	return __atomic_load_n(&_M_i, int(__m));
	movq	128(%rdi), %r8	#, _16
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:96:             producer_.cached_tail = consumer_.tail.load(std::memory_order_acquire);
	movq	%r8, 72(%rdi)	# _16, q_2(D)->producer_.cached_tail
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:98:             free_slots = (Capacity - 1) - ((head - producer_.cached_tail) & kMask);
	subq	%r10, %r8	# _9, tmp125
	subq	$1, %r8	#, tmp126
	andl	$1023, %r8d	#, tmp127
# /usr/include/c++/13/bits/stl_algobase.h:238:       if (__b < __a)
	cmpq	%rdx, %r8	# n, tmp127
	cmova	%rdx, %r8	# tmp127,, n, <retval>
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:101:         if (n == 0) {
	testq	%r8, %r8	# <retval>
	jne	.L59	#,
.L54:
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:91:             return 0;
	xorl	%r8d, %r8d	# <retval>
# <repo>/benchmarks/experiments/asm_probe.cpp:33: }
	movq	%r8, %rax	# <retval>,
	ret	
	.p2align 4,,10
	.p2align 3
.L60:
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:109:         const std::size_t second = n - first;
	movq	%r8, %rsi	# <retval>, second
	jmp	.L55	#
	.cfi_endproc
.LFE4526:
	.size	probe_matched_push_batch_64, .-probe_matched_push_batch_64
	.p2align 4
	.globl	probe_matched_pop_batch_64
	.type	probe_matched_pop_batch_64, @function
probe_matched_pop_batch_64:
.LFB4528:
	.cfi_startproc
	endbr64	
# <repo>/benchmarks/experiments/asm_probe.cpp:36:     phase5::MatchedLifetimeBatchedSPSCQueue<P64, 1024>& q, P64* dst, std::size_t n) {
	movq	%rsi, %rcx	# tmp144, dst
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:125:         if (destination == nullptr || maximum_count == 0) {
	testq	%rsi, %rsi	# dst
	je	.L75	#,
	testq	%rdx, %rdx	# n
	je	.L75	#,
# /usr/include/c++/13/bits/atomic_base.h:505: 	return __atomic_load_n(&_M_i, int(__m));
	movq	128(%rdi), %r10	#, _9
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:129:         std::size_t available = (consumer_.cached_head - tail) & kMask;
	movq	136(%rdi), %rax	# q_2(D)->consumer_.cached_head, tmp122
	subq	%r10, %rax	# _9, tmp122
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:129:         std::size_t available = (consumer_.cached_head - tail) & kMask;
	andl	$1023, %eax	#, _12
# /usr/include/c++/13/bits/stl_algobase.h:238:       if (__b < __a)
	cmpq	%rax, %rdx	# _12, n
	movq	%rax, %r8	# _12, <retval>
	cmovbe	%rdx, %r8	# n,, <retval>
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:130:         if (available < maximum_count) {
	cmpq	%rdx, %rax	# n, _12
	jb	.L90	#,
.L80:
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:140:         const std::size_t first = std::min(n, Capacity - tail);
	movl	$1024, %r9d	#, tmp127
	subq	%r10, %r9	# _9, tmp126
# /usr/include/c++/13/bits/stl_algobase.h:238:       if (__b < __a)
	cmpq	%r8, %r9	# <retval>, tmp126
	cmova	%r8, %r9	# tmp126,, <retval>, _68
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:141:         for (std::size_t i = 0; i < first; ++i) {
	testq	%r9, %r9	# _68
	je	.L81	#,
	movq	%r10, %rax	# _9, ivtmp.126
	leaq	(%r10,%r9), %r11	#, tmp128
	movq	%rcx, %rsi	# dst, _67
	salq	$6, %rax	#, ivtmp.126
	salq	$6, %r11	#, _53
	subq	%rax, %rsi	# ivtmp.126, _67
	.p2align 4,,10
	.p2align 3
.L77:
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:142:             T* const slot = std::launder(storage_ + tail + i);
	movq	8(%rdi), %rdx	# q_2(D)->storage_, _30
	addq	%rax, %rdx	# ivtmp.126, _30
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:143:             destination[i] = std::move(*slot);
	movdqu	(%rdx), %xmm0	# *_30, tmp152
	movups	%xmm0, (%rsi,%rax)	# tmp152, MEM[(struct Payload *)_67 + ivtmp.126_77 * 1]
	movdqu	16(%rdx), %xmm1	# *_30, tmp153
	movups	%xmm1, 16(%rsi,%rax)	# tmp153, MEM[(struct Payload *)_67 + ivtmp.126_77 * 1]
	movdqu	32(%rdx), %xmm2	# *_30, tmp154
	movups	%xmm2, 32(%rsi,%rax)	# tmp154, MEM[(struct Payload *)_67 + ivtmp.126_77 * 1]
	movdqu	48(%rdx), %xmm3	# *_30, tmp155
	movups	%xmm3, 48(%rsi,%rax)	# tmp155, MEM[(struct Payload *)_67 + ivtmp.126_77 * 1]
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:141:         for (std::size_t i = 0; i < first; ++i) {
	addq	$64, %rax	#, ivtmp.126
	cmpq	%rax, %r11	# ivtmp.126, _53
	jne	.L77	#,
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:147:         for (std::size_t i = 0; i < second; ++i) {
	movq	%r8, %r11	# <retval>, second
	subq	%r9, %r11	# _68, second
	je	.L78	#,
.L76:
	salq	$6, %r9	#, tmp134
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:146:         const std::size_t second = n - first;
	xorl	%eax, %eax	# ivtmp.121
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:147:         for (std::size_t i = 0; i < second; ++i) {
	xorl	%esi, %esi	# i
	leaq	(%rcx,%r9), %rdx	#, _80
	.p2align 4,,10
	.p2align 3
.L79:
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:148:             T* const slot = std::launder(storage_ + i);
	movq	8(%rdi), %rcx	# q_2(D)->storage_, _39
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:147:         for (std::size_t i = 0; i < second; ++i) {
	addq	$1, %rsi	#, i
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:148:             T* const slot = std::launder(storage_ + i);
	addq	%rax, %rcx	# ivtmp.121, _39
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:149:             destination[first + i] = std::move(*slot);
	movdqu	(%rcx), %xmm4	# *_39, tmp158
	movups	%xmm4, (%rdx,%rax)	# tmp158, MEM[(struct Payload *)_80 + ivtmp.121_83 * 1]
	movdqu	16(%rcx), %xmm5	# *_39, tmp159
	movups	%xmm5, 16(%rdx,%rax)	# tmp159, MEM[(struct Payload *)_80 + ivtmp.121_83 * 1]
	movdqu	32(%rcx), %xmm6	# *_39, tmp160
	movups	%xmm6, 32(%rdx,%rax)	# tmp160, MEM[(struct Payload *)_80 + ivtmp.121_83 * 1]
	movdqu	48(%rcx), %xmm7	# *_39, tmp161
	movups	%xmm7, 48(%rdx,%rax)	# tmp161, MEM[(struct Payload *)_80 + ivtmp.121_83 * 1]
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:147:         for (std::size_t i = 0; i < second; ++i) {
	addq	$64, %rax	#, ivtmp.121
	cmpq	%r11, %rsi	# second, i
	jne	.L79	#,
.L78:
# /usr/include/c++/13/bits/atomic_base.h:481: 	__atomic_store_n(&_M_i, __i, int(__m));
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:153:         consumer_.tail.store((tail + n) & kMask, std::memory_order_release);
	addq	%r8, %r10	# <retval>, tmp140
# <repo>/benchmarks/experiments/asm_probe.cpp:38: }
	movq	%r8, %rax	# <retval>,
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:153:         consumer_.tail.store((tail + n) & kMask, std::memory_order_release);
	andl	$1023, %r10d	#, tmp141
# /usr/include/c++/13/bits/atomic_base.h:481: 	__atomic_store_n(&_M_i, __i, int(__m));
	movq	%r10, 128(%rdi)	#, tmp141,
# <repo>/benchmarks/experiments/asm_probe.cpp:38: }
	ret	
	.p2align 4,,10
	.p2align 3
.L90:
# /usr/include/c++/13/bits/atomic_base.h:505: 	return __atomic_load_n(&_M_i, int(__m));
	movq	64(%rdi), %r8	#, _15
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:131:             consumer_.cached_head = producer_.head.load(std::memory_order_acquire);
	movq	%r8, 136(%rdi)	# _15, q_2(D)->consumer_.cached_head
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:133:             available = (consumer_.cached_head - tail) & kMask;
	subq	%r10, %r8	# _9, tmp124
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:133:             available = (consumer_.cached_head - tail) & kMask;
	andl	$1023, %r8d	#, tmp125
# /usr/include/c++/13/bits/stl_algobase.h:238:       if (__b < __a)
	cmpq	%rdx, %r8	# n, tmp125
	cmova	%rdx, %r8	# tmp125,, n, <retval>
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:136:         if (n == 0) {
	testq	%r8, %r8	# <retval>
	jne	.L80	#,
.L75:
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:126:             return 0;
	xorl	%r8d, %r8d	# <retval>
# <repo>/benchmarks/experiments/asm_probe.cpp:38: }
	movq	%r8, %rax	# <retval>,
	ret	
	.p2align 4,,10
	.p2align 3
.L81:
# <repo>/benchmarks/experiments/batched_spsc_matched_queue.hpp:146:         const std::size_t second = n - first;
	movq	%r8, %r11	# <retval>, second
	jmp	.L76	#
	.cfi_endproc
.LFE4528:
	.size	probe_matched_pop_batch_64, .-probe_matched_pop_batch_64
	.ident	"GCC: (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0"
	.section	.note.GNU-stack,"",@progbits
	.section	.note.gnu.property,"a"
	.align 8
	.long	1f - 0f
	.long	4f - 1f
	.long	5
0:
	.string	"GNU"
1:
	.align 8
	.long	0xc0000002
	.long	3f - 2f
2:
	.long	0x3
3:
	.align 8
4:
