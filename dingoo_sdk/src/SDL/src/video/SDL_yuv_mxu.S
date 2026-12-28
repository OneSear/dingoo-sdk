/*
    SDL - Simple DirectMedia Layer

    The most used loop of SDL_yuv_sw.c, for the MXU of the JZ4740: planar
    video to RGB565 pixels, at the same size.  See dingoo/mxu.h for the
    macros.

    void SDL_ConvertYUVRowsMXU(Uint16 *row1, Uint16 *row2,
                               const Uint8 *lum, const Uint8 *lum2,
                               const Uint8 *cr, const Uint8 *cb,
                               int blocks, const Uint32 *chroma);

    Each block has 16 pixels of both rows.  There is at least one, and the
    addresses are multiples of 4, except the ones of cr and cb.

    The table has what each value of Cr adds to red and to green, in the
    halves of a word, then what each value of Cb adds to green and to blue.
    Q16ADD adds these to the luminance of two pixels, and Q16SAT keeps the
    results from 0 to 255.  There is no instruction to clear the low bits of
    the components: they are shifted out, then back.
*/
#ifdef MPU_JZ4740

#include <dingoo/mxu.h>

#define zero	$0
#define v0	$2
#define v1	$3
#define a0	$4
#define a1	$5
#define a2	$6
#define a3	$7
#define t0	$8
#define t1	$9
#define t2	$10
#define t3	$11
#define t4	$12
#define t5	$13
#define t6	$14
#define t7	$15
#define t8	$24
#define t9	$25
#define sp	$29
#define ra	$31

/* Starts to read a line from memory */
	.macro	fetch address
#ifndef NO_PREF4
	pref	4, \address
#endif
	.endm

/* Takes a line of the cache without reading it from memory: all of it will be written */
	.macro	prepare address
#ifndef NO_PREF30
	pref	30, \address
#endif
	.endm

	.text
	.set	noreorder
	.globl	SDL_ConvertYUVRowsMXU
	.type	SDL_ConvertYUVRowsMXU, @function
	.align	5
SDL_ConvertYUVRowsMXU:
	lw	t0, 16(sp)				// cr
	lw	t1, 20(sp)				// cb
	lw	t2, 24(sp)
	lw	t3, 28(sp)
	addiu	t4, t3, 1024				// the table for Cb

	// The lines of the cache that begin in each block of the rows are about to be written: no need to read them. When the rows
	// don't begin with a line, the one of the last block ends after them: the line of the stack takes its place, which nobody uses.
	addiu	sp, sp, -32
	or	v0, a0, a1
	andi	v0, v0, 31
	sltu	v0, zero, v0
	subu	t9, zero, v0				// the last value of the counter: 0, or -1 to have a last block with 0
	addu	t2, t2, t9
	li	t5, -32
	addiu	v0, a0, 31
	addiu	v1, a1, 31
	and	v0, v0, t5
	and	v1, v1, t5
1:
	movz	v0, sp, t2
	prepare	0(v0)
	lbu	t5, 0(t0)
	lbu	t7, 1(t0)
	lbu	t6, 0(t1)
	lbu	t8, 1(t1)
	S32LDD	xr7, a2, 0
	S32LDDV	xr1, t3, t5, 2
	S32LDDV	xr4, t3, t7, 2
	S32LDDV	xr2, t4, t6, 2
	S32LDDV	xr5, t4, t8, 2
	Q8ADDE	xr8, xr7, xr0, xr9, AA
	Q16ADD	xr10, xr1, xr9, xr0, AA, HW
	Q16ADD	xr11, xr4, xr8, xr0, AA, HW
	Q16ADD	xr0, xr2, xr1, xr3, AA, XW
	Q16ADD	xr0, xr5, xr4, xr6, AA, XW
	Q16SAT	xr10, xr11, xr10
	Q16ADD	xr12, xr3, xr9, xr0, AA, LW
	Q16ADD	xr11, xr6, xr8, xr0, AA, LW
	Q16SAT	xr12, xr11, xr12
	Q16ADD	xr13, xr2, xr9, xr0, AA, LW
	Q16ADD	xr11, xr5, xr8, xr0, AA, LW
	Q16SAT	xr13, xr11, xr13
	S32SFL	xr11, xr0, xr10, xr10, ptn0
	S32SFL	xr14, xr0, xr12, xr12, ptn0
	Q16SLR	xr11, xr11, xr10, xr10, 3
	Q16SLR	xr14, xr14, xr12, xr12, 2
	S32SFL	xr15, xr0, xr13, xr13, ptn0
	Q16SLL	xr11, xr11, xr10, xr10, 11
	Q16SLL	xr14, xr14, xr12, xr12, 5
	Q16SLR	xr15, xr15, xr13, xr13, 3
	Q16ACC	xr11, xr14, xr15, xr0, AA
	Q16ACC	xr10, xr12, xr13, xr0, AA
	S32LDD	xr7, a3, 0
	S32STD	xr10, a0, 0
	S32STD	xr11, a0, 4
	Q8ADDE	xr8, xr7, xr0, xr9, AA
	Q16ADD	xr10, xr1, xr9, xr0, AA, HW
	Q16ADD	xr11, xr4, xr8, xr0, AA, HW
	Q16SAT	xr10, xr11, xr10
	Q16ADD	xr12, xr3, xr9, xr0, AA, LW
	Q16ADD	xr11, xr6, xr8, xr0, AA, LW
	Q16SAT	xr12, xr11, xr12
	Q16ADD	xr13, xr2, xr9, xr0, AA, LW
	Q16ADD	xr11, xr5, xr8, xr0, AA, LW
	Q16SAT	xr13, xr11, xr13
	S32SFL	xr11, xr0, xr10, xr10, ptn0
	movz	v1, sp, t2
	prepare	0(v1)
	S32SFL	xr14, xr0, xr12, xr12, ptn0
	lbu	t5, 2(t0)
	lbu	t7, 3(t0)
	Q16SLR	xr11, xr11, xr10, xr10, 3
	Q16SLR	xr14, xr14, xr12, xr12, 2
	S32SFL	xr15, xr0, xr13, xr13, ptn0
	lbu	t6, 2(t1)
	lbu	t8, 3(t1)
	Q16SLL	xr11, xr11, xr10, xr10, 11
	Q16SLL	xr14, xr14, xr12, xr12, 5
	Q16SLR	xr15, xr15, xr13, xr13, 3
	Q16ACC	xr11, xr14, xr15, xr0, AA
	Q16ACC	xr10, xr12, xr13, xr0, AA
	S32LDD	xr7, a2, 4
	S32LDDV	xr1, t3, t5, 2
	S32LDDV	xr4, t3, t7, 2
	S32STD	xr10, a1, 0
	S32STD	xr11, a1, 4
	S32LDDV	xr2, t4, t6, 2
	S32LDDV	xr5, t4, t8, 2
	Q8ADDE	xr8, xr7, xr0, xr9, AA
	Q16ADD	xr10, xr1, xr9, xr0, AA, HW
	Q16ADD	xr11, xr4, xr8, xr0, AA, HW
	Q16ADD	xr0, xr2, xr1, xr3, AA, XW
	Q16ADD	xr0, xr5, xr4, xr6, AA, XW
	Q16SAT	xr10, xr11, xr10
	Q16ADD	xr12, xr3, xr9, xr0, AA, LW
	Q16ADD	xr11, xr6, xr8, xr0, AA, LW
	Q16SAT	xr12, xr11, xr12
	Q16ADD	xr13, xr2, xr9, xr0, AA, LW
	Q16ADD	xr11, xr5, xr8, xr0, AA, LW
	Q16SAT	xr13, xr11, xr13
	S32SFL	xr11, xr0, xr10, xr10, ptn0
	S32SFL	xr14, xr0, xr12, xr12, ptn0
	Q16SLR	xr11, xr11, xr10, xr10, 3
	Q16SLR	xr14, xr14, xr12, xr12, 2
	S32SFL	xr15, xr0, xr13, xr13, ptn0
	Q16SLL	xr11, xr11, xr10, xr10, 11
	Q16SLL	xr14, xr14, xr12, xr12, 5
	Q16SLR	xr15, xr15, xr13, xr13, 3
	Q16ACC	xr11, xr14, xr15, xr0, AA
	Q16ACC	xr10, xr12, xr13, xr0, AA
	S32LDD	xr7, a3, 4
	S32STD	xr10, a0, 8
	S32STD	xr11, a0, 12
	fetch	64(a2)
	Q8ADDE	xr8, xr7, xr0, xr9, AA
	Q16ADD	xr10, xr1, xr9, xr0, AA, HW
	Q16ADD	xr11, xr4, xr8, xr0, AA, HW
	Q16SAT	xr10, xr11, xr10
	Q16ADD	xr12, xr3, xr9, xr0, AA, LW
	Q16ADD	xr11, xr6, xr8, xr0, AA, LW
	Q16SAT	xr12, xr11, xr12
	Q16ADD	xr13, xr2, xr9, xr0, AA, LW
	Q16ADD	xr11, xr5, xr8, xr0, AA, LW
	Q16SAT	xr13, xr11, xr13
	S32SFL	xr11, xr0, xr10, xr10, ptn0
	S32SFL	xr14, xr0, xr12, xr12, ptn0
	Q16SLR	xr11, xr11, xr10, xr10, 3
	Q16SLR	xr14, xr14, xr12, xr12, 2
	S32SFL	xr15, xr0, xr13, xr13, ptn0
	Q16SLL	xr11, xr11, xr10, xr10, 11
	Q16SLL	xr14, xr14, xr12, xr12, 5
	Q16SLR	xr15, xr15, xr13, xr13, 3
	Q16ACC	xr11, xr14, xr15, xr0, AA
	Q16ACC	xr10, xr12, xr13, xr0, AA
	S32STD	xr11, a1, 12
	S32STD	xr10, a1, 8
	lbu	t5, 4(t0)
	lbu	t7, 5(t0)
	lbu	t6, 4(t1)
	lbu	t8, 5(t1)
	S32LDD	xr7, a2, 8
	S32LDDV	xr1, t3, t5, 2
	S32LDDV	xr4, t3, t7, 2
	S32LDDV	xr2, t4, t6, 2
	S32LDDV	xr5, t4, t8, 2
	Q8ADDE	xr8, xr7, xr0, xr9, AA
	Q16ADD	xr10, xr1, xr9, xr0, AA, HW
	fetch	48(a3)
	Q16ADD	xr11, xr4, xr8, xr0, AA, HW
	Q16ADD	xr0, xr2, xr1, xr3, AA, XW
	Q16ADD	xr0, xr5, xr4, xr6, AA, XW
	Q16SAT	xr10, xr11, xr10
	Q16ADD	xr12, xr3, xr9, xr0, AA, LW
	Q16ADD	xr11, xr6, xr8, xr0, AA, LW
	Q16SAT	xr12, xr11, xr12
	Q16ADD	xr13, xr2, xr9, xr0, AA, LW
	Q16ADD	xr11, xr5, xr8, xr0, AA, LW
	Q16SAT	xr13, xr11, xr13
	S32SFL	xr11, xr0, xr10, xr10, ptn0
	S32SFL	xr14, xr0, xr12, xr12, ptn0
	Q16SLR	xr11, xr11, xr10, xr10, 3
	Q16SLR	xr14, xr14, xr12, xr12, 2
	S32SFL	xr15, xr0, xr13, xr13, ptn0
	Q16SLL	xr11, xr11, xr10, xr10, 11
	Q16SLL	xr14, xr14, xr12, xr12, 5
	Q16SLR	xr15, xr15, xr13, xr13, 3
	Q16ACC	xr11, xr14, xr15, xr0, AA
	Q16ACC	xr10, xr12, xr13, xr0, AA
	S32LDD	xr7, a3, 8
	S32STD	xr10, a0, 16
	S32STD	xr11, a0, 20
	Q8ADDE	xr8, xr7, xr0, xr9, AA
	Q16ADD	xr10, xr1, xr9, xr0, AA, HW
	Q16ADD	xr11, xr4, xr8, xr0, AA, HW
	Q16SAT	xr10, xr11, xr10
	Q16ADD	xr12, xr3, xr9, xr0, AA, LW
	Q16ADD	xr11, xr6, xr8, xr0, AA, LW
	Q16SAT	xr12, xr11, xr12
	Q16ADD	xr13, xr2, xr9, xr0, AA, LW
	Q16ADD	xr11, xr5, xr8, xr0, AA, LW
	Q16SAT	xr13, xr11, xr13
	S32SFL	xr11, xr0, xr10, xr10, ptn0
	fetch	48(t0)
	S32SFL	xr14, xr0, xr12, xr12, ptn0
	lbu	t5, 6(t0)
	lbu	t7, 7(t0)
	Q16SLR	xr11, xr11, xr10, xr10, 3
	Q16SLR	xr14, xr14, xr12, xr12, 2
	S32SFL	xr15, xr0, xr13, xr13, ptn0
	lbu	t6, 6(t1)
	lbu	t8, 7(t1)
	Q16SLL	xr11, xr11, xr10, xr10, 11
	Q16SLL	xr14, xr14, xr12, xr12, 5
	Q16SLR	xr15, xr15, xr13, xr13, 3
	Q16ACC	xr11, xr14, xr15, xr0, AA
	Q16ACC	xr10, xr12, xr13, xr0, AA
	S32LDD	xr7, a2, 12
	S32LDDV	xr1, t3, t5, 2
	S32LDDV	xr4, t3, t7, 2
	S32STD	xr10, a1, 16
	S32STD	xr11, a1, 20
	S32LDDV	xr2, t4, t6, 2
	S32LDDV	xr5, t4, t8, 2
	Q8ADDE	xr8, xr7, xr0, xr9, AA
	Q16ADD	xr10, xr1, xr9, xr0, AA, HW
	Q16ADD	xr11, xr4, xr8, xr0, AA, HW
	Q16ADD	xr0, xr2, xr1, xr3, AA, XW
	Q16ADD	xr0, xr5, xr4, xr6, AA, XW
	Q16SAT	xr10, xr11, xr10
	Q16ADD	xr12, xr3, xr9, xr0, AA, LW
	Q16ADD	xr11, xr6, xr8, xr0, AA, LW
	Q16SAT	xr12, xr11, xr12
	Q16ADD	xr13, xr2, xr9, xr0, AA, LW
	Q16ADD	xr11, xr5, xr8, xr0, AA, LW
	Q16SAT	xr13, xr11, xr13
	S32SFL	xr11, xr0, xr10, xr10, ptn0
	S32SFL	xr14, xr0, xr12, xr12, ptn0
	fetch	40(t1)
	Q16SLR	xr11, xr11, xr10, xr10, 3
	Q16SLR	xr14, xr14, xr12, xr12, 2
	S32SFL	xr15, xr0, xr13, xr13, ptn0
	Q16SLL	xr11, xr11, xr10, xr10, 11
	Q16SLL	xr14, xr14, xr12, xr12, 5
	Q16SLR	xr15, xr15, xr13, xr13, 3
	Q16ACC	xr11, xr14, xr15, xr0, AA
	Q16ACC	xr10, xr12, xr13, xr0, AA
	S32LDD	xr7, a3, 12
	S32STD	xr10, a0, 24
	S32STD	xr11, a0, 28
	Q8ADDE	xr8, xr7, xr0, xr9, AA
	Q16ADD	xr10, xr1, xr9, xr0, AA, HW
	Q16ADD	xr11, xr4, xr8, xr0, AA, HW
	Q16SAT	xr10, xr11, xr10
	Q16ADD	xr12, xr3, xr9, xr0, AA, LW
	Q16ADD	xr11, xr6, xr8, xr0, AA, LW
	Q16SAT	xr12, xr11, xr12
	Q16ADD	xr13, xr2, xr9, xr0, AA, LW
	Q16ADD	xr11, xr5, xr8, xr0, AA, LW
	Q16SAT	xr13, xr11, xr13
	S32SFL	xr11, xr0, xr10, xr10, ptn0
	S32SFL	xr14, xr0, xr12, xr12, ptn0
	Q16SLR	xr11, xr11, xr10, xr10, 3
	Q16SLR	xr14, xr14, xr12, xr12, 2
	S32SFL	xr15, xr0, xr13, xr13, ptn0
	Q16SLL	xr11, xr11, xr10, xr10, 11
	Q16SLL	xr14, xr14, xr12, xr12, 5
	Q16SLR	xr15, xr15, xr13, xr13, 3
	Q16ACC	xr11, xr14, xr15, xr0, AA
	Q16ACC	xr10, xr12, xr13, xr0, AA
	S32STD	xr11, a1, 28
	S32STD	xr10, a1, 24
	addiu	a2, a2, 16
	addiu	a3, a3, 16
	addiu	t0, t0, 8
	addiu	t1, t1, 8
	addiu	v0, v0, 32
	addiu	v1, v1, 32
	addiu	t2, t2, -1
	addiu	a0, a0, 32
	bne	t2, t9, 1b
	addiu	a1, a1, 32
	jr	ra
	addiu	sp, sp, 32
	.size	SDL_ConvertYUVRowsMXU, . - SDL_ConvertYUVRowsMXU

#endif
