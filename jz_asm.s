@ Jazelle entry/exit stub for fpjvm.  ARM state.
@ struct jzctx offsets: 0 table, 4 fp, 8 sp(in/out), 12 pc(in/out), 16 exit(out),
@  20 main cfg, 24 array cfg, 28 enable, 32..44 r0..r3 (in/out), 48 has_l0, 52 r4 out
	.cpu arm926ej-s
	.arm
	.text
	.global jz_run
	.type jz_run, %function
	.p2align 2
jz_run:
	push	{r0, r4-r12, lr}
	ldr	r5, [r0, #0]
	ldr	r7, [r0, #4]
	ldr	r6, [r0, #8]
	ldr	lr, [r0, #12]
	ldr	r4, [r0, #28]
	cmp	r4, #0
	beq	1f
	mov	r1, #2
	mcr	p14, 7, r1, c1, c0, 0	@ OS Control: CV=1
	ldr	r1, [r0, #24]
	mcr	p14, 7, r1, c3, c0, 0	@ array layout
	ldr	r1, [r0, #20]
	mcr	p14, 7, r1, c2, c0, 0	@ main config (JE)
1:	ldr	r4, [r7]		@ local 0 is cached in r4
	ldr	r1, [r0, #36]
	ldr	r2, [r0, #40]
	ldr	r3, [r0, #44]
	ldr	r0, [r0, #32]
	adr	r12, jz_unavail
	bxj	r12
jz_unavail:
	mov	r12, #0xff
	b	jz_done
	.global jz_trap
jz_trap:
	ldrb	r12, [lr]
	orr	r12, r12, #0x100
	b	jz_done
.macro EX n
	.global jz_ex\n
jz_ex\n:
	mov	r12, #(\n * 4)
	b	jz_done
.endm
	EX 0
	EX 1
	EX 2
	EX 3
	EX 4
	EX 5
	EX 6
	EX 7
jz_done:
	push	{r12}
	ldr	r12, [sp, #4]		@ ctx
	str	r0, [r12, #32]
	str	r1, [r12, #36]
	str	r2, [r12, #40]
	str	r3, [r12, #44]
	str	r4, [r12, #52]
	str	r6, [r12, #8]
	str	lr, [r12, #12]
	str	r7, [r12, #4]
	ldr	r0, [sp]
	str	r0, [r12, #16]
	ldr	r0, [r12, #48]
	cmp	r0, #0
	strne	r4, [r7]
	add	sp, sp, #4
	pop	{r0, r4-r12, lr}
	bx	lr
	.size jz_run, .-jz_run
@ ---- quickened field access, handled without leaving assembly ----
@ 0xe0 qgetfield slot_lo slot_hi : 1-word instance field read.   0xe1 qputfield : write.
	.global jz_qgf
jz_qgf:
	ldr	r0, [r6, #-4]
	cmp	r0, #0
	beq	jz_ex0
	ldrb	r1, [lr, #1]
	ldrb	r2, [lr, #2]
	orr	r1, r1, r2, lsl #8
	ldr	r0, [r0, r1, lsl #2]
	str	r0, [r6, #-4]
	add	lr, lr, #3
	adr	r12, jz_unavail
	bxj	r12
	.global jz_qpf
jz_qpf:
	ldr	r0, [r6, #-4]		@ value
	ldr	r3, [r6, #-8]		@ object
	cmp	r3, #0
	beq	jz_ex0
	ldrb	r1, [lr, #1]
	ldrb	r2, [lr, #2]
	orr	r1, r1, r2, lsl #8
	str	r0, [r3, r1, lsl #2]
	sub	r6, r6, #8
	add	lr, lr, #3
	adr	r12, jz_unavail
	bxj	r12
@ 0xe2 qgetstatic / 0xe3 qputstatic: operand = index into jz_stat[] (pointer to the static slot)
	.global jz_qgs
jz_qgs:
	ldrb	r1, [lr, #1]
	ldrb	r2, [lr, #2]
	orr	r1, r1, r2, lsl #8
	ldr	r2, =jz_stat
	ldr	r2, [r2]
	ldr	r2, [r2, r1, lsl #2]
	ldr	r0, [r2]
	str	r0, [r6], #4
	add	lr, lr, #3
	adr	r12, jz_unavail
	bxj	r12
	.global jz_qps
jz_qps:
	ldrb	r1, [lr, #1]
	ldrb	r2, [lr, #2]
	orr	r1, r1, r2, lsl #8
	ldr	r2, =jz_stat
	ldr	r2, [r2]
	ldr	r2, [r2, r1, lsl #2]
	ldr	r0, [r6, #-4]!
	str	r0, [r2]
	add	lr, lr, #3
	adr	r12, jz_unavail
	bxj	r12
@ calls/returns: save the Java state in jz_state, run the C helper, reload (it may have changed frame), re-enter.
@ helper returns nonzero = could not do it: leave to the interpreter with the state unchanged.
.macro SHIM name, helper, arg
	.global \name
\name:
	ldr	r0, =jz_state
	str	r6, [r0, #0]
	str	r7, [r0, #4]
	str	lr, [r0, #8]
	mov	r0, #\arg
	ldr	r1, =\helper
	sub	sp, sp, #4
	blx	r1
	add	sp, sp, #4
	ldr	r1, =jz_state
	ldr	r6, [r1, #0]
	ldr	r7, [r1, #4]
	ldr	lr, [r1, #8]
	cmp	r0, #0
	bne	jz_trap
	ldr	r4, [r7]
	adr	r12, jz_unavail
	bxj	r12
.endm
	SHIM jz_h_inv0, jzh_invoke, 0
	SHIM jz_h_inv1, jzh_invoke, 1
	SHIM jz_h_ret, jzh_return, 0
	.ltorg
@ jz_sync(addr, len): make freshly patched bytecode visible to the hardware fetch
	.global jz_sync
	.type jz_sync, %function
jz_sync:
	add	r1, r0, r1
	bic	r0, r0, #31
1:	mcr	p15, 0, r0, c7, c10, 1	@ clean D line
	mcr	p15, 0, r0, c7, c5, 1	@ invalidate I line
	add	r0, r0, #32
	cmp	r0, r1
	blo	1b
	mov	r2, #0
	mcr	p15, 0, r2, c7, c10, 4	@ drain write buffer
	bx	lr
	.global jz_id
	.type jz_id, %function
jz_id:
	mrc	p14, 7, r0, c0, c0, 0
	bx	lr
	.global jz_off
	.type jz_off, %function
jz_off:
	mov	r0, #0
	mcr	p14, 7, r0, c2, c0, 0	@ JE=0
	mcr	p14, 7, r0, c3, c0, 0
	mcr	p14, 7, r0, c1, c0, 0	@ CV=0
	bx	lr
