@ fpj_jmp.s — minimal freestanding ARMv5TE setjmp/longjmp (menu-return path).
@ Saves callee-saved registers r4-r11, sp, lr (10 words = 40 bytes).
	.cpu arm926ej-s
	.arm
	.text
	.align 2

	.global fpj_setjmp
	.type fpj_setjmp, %function
fpj_setjmp:
	stmia	r0, {r4-r11, sp, lr}
	mov	r0, #0
	bx	lr

	.global fpj_longjmp
	.type fpj_longjmp, %function
fpj_longjmp:
	ldmia	r0, {r4-r11, sp, lr}
	movs	r0, r1
	moveq	r0, #1
	bx	lr
