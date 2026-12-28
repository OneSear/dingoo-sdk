/*
 * The most used loops of sound.c, for the MXU of the JZ4740: they convert a sound of 16 bits to 48 KHz, and add it to the buffer.
 * See dingoo/mxu.h for the macros.
 *
 * Each loop makes 4 samples. Two positions are kept in xr1, one in each half, as 16 bit fractions which go forward together. A
 * sample is a + (b - a) * f / 0x8000, where f is the fraction from 0 to 0x7FFF: it is computed as (b * f) - (a * (f - 0x8000)),
 * for 0x8000 doesn't fit in the halves of a register, but -0x8000 does. The sample of the buffer is added to it in the same way.
 */
#if defined(MPU_JZ4740) && !defined(NO_MXU)

#include <dingoo/mxu.h>

#define zero	$0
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
#define v0	$2
#define v1	$3
#define sp	$29
#define ra	$31

	.set	noreorder

/* Starts to read a line from memory */
	.macro	fetch address
#ifndef NO_PREF4
	pref	4, \address
#endif
	.endm

/* void _sound_mxu_add_stereo16(int16_t* outDest, uintptr_t inLoops, const int16_t* inSrc, uint32_t inFract, uint32_t inStep,
                                const int16_t* inLast)
   void _sound_mxu_add_mono16(...)
   inLast is the last sample that they need: they never ask for what comes after it. inLoops must not be 0. outDest is a multiple
   of 4, and so is inSrc for a stereo sound. */
	.macro	begin name
	.section .text.\name, "ax", @progbits
	.align	5
	.globl	\name
	.type	\name, @function
\name:
	lw	t0, 16(sp)				// step
	lw	t1, 20(sp)				// last sample
	lui	t2, 0x8000
	ori	t2, t2, 0x8000
	S32I2M	xr5, t2					// -0x8000, -0x8000
	lui	t2, 0xC000
	S32I2M	xr6, t2					// lowest sum
	nor	t2, t2, zero
	S32I2M	xr7, t2					// highest sum
	addu	t2, a3, t0
	sll	t2, t2, 16
	andi	t3, a3, 0xffff
	or	t2, t2, t3
	S32I2M	xr1, t2					// fractions of the second and the first sample
	sll	t2, t0, 1
	andi	t3, t2, 0xffff
	sll	t2, t2, 16
	or	t2, t2, t3
	S32I2M	xr4, t2					// what to add to them
	sltiu	t3, a1, 5
	addiu	v1, a1, -4				// the last 4 loops have nothing to read ahead in the buffer
	movn	v1, a1, t3
	li	v0, 64
	movn	v0, zero, t3
	.endm

	.macro	finish name
	bnez	v1, 1b
	addiu	a0, a0, 16
	li	v1, 4
	bnez	v0, 1b
	move	v0, zero
	jr	ra
	nop
	.size	\name, . - \name
	.endm

	begin	_sound_mxu_add_stereo16
	addiu	t6, a2, 4				// the samples which follow
1:
	srl	t4, a3, 16
	addu	a3, a3, t0
	srl	t5, a3, 16
	S32LDDV	xr13, t6, t4, 2
	S32LDDV	xr15, t6, t5, 2
	Q16SLR	xr2, xr1, xr0, xr0, 1
	D16MUL	xr8, xr2, xr13, xr9, LW
	D16MUL	xr10, xr2, xr15, xr11, HW
	S32LDDV	xr12, a2, t4, 2
	S32LDDV	xr14, a2, t5, 2
	Q16ADD	xr3, xr2, xr5, xr0, AA, WW
	D16MAC	xr8, xr3, xr12, xr9, SS, LW
	D16MAC	xr10, xr3, xr14, xr11, SS, HW
	S32LDD	xr13, a0, 0
	S32LDD	xr15, a0, 4
	D16MAC	xr8, xr5, xr13, xr9, SS, LW
	D16MAC	xr10, xr5, xr15, xr11, SS, LW
	sll	t7, t4, 2
	S32MAX	xr8, xr8, xr6
	S32MAX	xr9, xr9, xr6
	addu	a3, a3, t0
	S32MAX	xr10, xr10, xr6
	S32MAX	xr11, xr11, xr6
	srl	t4, a3, 16
	S32MIN	xr8, xr8, xr7
	S32MIN	xr9, xr9, xr7
	S32MIN	xr10, xr10, xr7
	addu	t9, a0, v0
	fetch	0(t9)
	S32MIN	xr11, xr11, xr7
	addu	a3, a3, t0
	srl	t5, a3, 16
	Q16ADD	xr1, xr1, xr4, xr0, AA, WW
	D32SARL	xr8, xr8, xr9, 15
	D32SARL	xr10, xr10, xr11, 15
	S32LDDV	xr13, t6, t4, 2
	S32LDDV	xr15, t6, t5, 2
	S32STD	xr8, a0, 0
	S32STD	xr10, a0, 4
	Q16SLR	xr2, xr1, xr0, xr0, 1
	D16MUL	xr8, xr2, xr13, xr9, LW
	D16MUL	xr10, xr2, xr15, xr11, HW
	S32LDDV	xr12, a2, t4, 2
	S32LDDV	xr14, a2, t5, 2
	Q16ADD	xr3, xr2, xr5, xr0, AA, WW
	D16MAC	xr8, xr3, xr12, xr9, SS, LW
	D16MAC	xr10, xr3, xr14, xr11, SS, HW
	S32LDD	xr13, a0, 8
	S32LDD	xr15, a0, 12
	D16MAC	xr8, xr5, xr13, xr9, SS, LW
	D16MAC	xr10, xr5, xr15, xr11, SS, LW
	addu	t7, t7, a2
	S32MAX	xr8, xr8, xr6
	S32MAX	xr9, xr9, xr6
	S32MAX	xr10, xr10, xr6
	S32MAX	xr11, xr11, xr6
	addiu	t7, t7, 64
	S32MIN	xr8, xr8, xr7
	S32MIN	xr9, xr9, xr7
	S32MIN	xr10, xr10, xr7
	S32MIN	xr11, xr11, xr7
	sltu	t8, t1, t7
	movn	t7, t1, t8
	D32SARL	xr8, xr8, xr9, 15
	D32SARL	xr10, xr10, xr11, 15
	fetch	0(t7)
	Q16ADD	xr1, xr1, xr4, xr0, AA, WW
	S32STD	xr8, a0, 8
	addu	a3, a3, t0
	S32STD	xr10, a0, 12
	addiu	v1, v1, -1
	finish	_sound_mxu_add_stereo16

	begin	_sound_mxu_add_mono16
1:
	srl	t4, a3, 16
	addu	a3, a3, t0
	sll	t7, t4, 1
	srl	t5, a3, 16
	sll	t4, t4, 1
	sll	t5, t5, 1
	addu	t4, t4, a2
	addu	t5, t5, a2
	lwl	t2, 3(t4)
	lwl	t3, 3(t5)
	addu	a3, a3, t0
	Q16SLR	xr2, xr1, xr0, xr0, 1
	lwr	t2, 0(t4)
	lwr	t3, 0(t5)
	srl	t4, a3, 16
	addu	a3, a3, t0
	S32I2M	xr9, t2
	S32I2M	xr8, t3
	srl	t5, a3, 16
	sll	t4, t4, 1
	sll	t5, t5, 1
	S32SFL	xr8, xr8, xr9, xr9, ptn3
	addu	t4, t4, a2
	addu	t5, t5, a2
	D16MUL	xr10, xr8, xr2, xr11, WW
	lwl	t2, 3(t4)
	lwl	t3, 3(t5)
	Q16ADD	xr3, xr2, xr5, xr0, AA, WW
	D16MAC	xr10, xr9, xr3, xr11, SS, WW
	lwr	t2, 0(t4)
	lwr	t3, 0(t5)
	S32LDD	xr8, a0, 0
	S32LDD	xr9, a0, 4
	addu	t9, a0, v0
	fetch	0(t9)
	D32ADD	xr12, xr11, xr0, xr13, AA
	D32ADD	xr14, xr10, xr0, xr15, AA
	D16MAC	xr12, xr5, xr8, xr13, SS, LW
	D16MAC	xr14, xr5, xr9, xr15, SS, LW
	S32I2M	xr9, t2
	S32I2M	xr8, t3
	Q16ADD	xr1, xr1, xr4, xr0, AA, WW
	Q16SLR	xr2, xr1, xr0, xr0, 1
	S32SFL	xr8, xr8, xr9, xr9, ptn3
	S32MAX	xr12, xr12, xr6
	S32MAX	xr13, xr13, xr6
	S32MAX	xr14, xr14, xr6
	S32MAX	xr15, xr15, xr6
	D16MUL	xr10, xr8, xr2, xr11, WW
	S32MIN	xr12, xr12, xr7
	S32MIN	xr13, xr13, xr7
	S32MIN	xr14, xr14, xr7
	S32MIN	xr15, xr15, xr7
	Q16ADD	xr3, xr2, xr5, xr0, AA, WW
	D16MAC	xr10, xr9, xr3, xr11, SS, WW
	D32SARL	xr12, xr12, xr13, 15
	D32SARL	xr14, xr14, xr15, 15
	S32STD	xr12, a0, 0
	S32STD	xr14, a0, 4
	S32LDD	xr8, a0, 8
	S32LDD	xr9, a0, 12
	D32ADD	xr12, xr11, xr0, xr13, AA
	D32ADD	xr14, xr10, xr0, xr15, AA
	D16MAC	xr12, xr5, xr8, xr13, SS, LW
	D16MAC	xr14, xr5, xr9, xr15, SS, LW
	addu	t7, t7, a2
	S32MAX	xr12, xr12, xr6
	S32MAX	xr13, xr13, xr6
	S32MAX	xr14, xr14, xr6
	S32MAX	xr15, xr15, xr6
	addiu	t7, t7, 64
	S32MIN	xr12, xr12, xr7
	S32MIN	xr13, xr13, xr7
	S32MIN	xr14, xr14, xr7
	S32MIN	xr15, xr15, xr7
	sltu	t8, t1, t7
	movn	t7, t1, t8
	D32SARL	xr12, xr12, xr13, 15
	D32SARL	xr14, xr14, xr15, 15
	fetch	0(t7)
	Q16ADD	xr1, xr1, xr4, xr0, AA, WW
	addu	a3, a3, t0
	S32STD	xr12, a0, 8
	S32STD	xr14, a0, 12
	addiu	v1, v1, -1
	finish	_sound_mxu_add_mono16

#endif
