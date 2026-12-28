/*
 * Loops which several libraries share, for the MXU of the JZ4740: see dingoo/mxu.h, which describes these functions and has the
 * macros. Their callers have other code for the processors and the firmwares without MXU.
 *
 * Each one works on 32 bytes at a time. What is done to each part of them is mixed with what is done to the others, so that no
 * instruction ever waits for a result. The two lines of the cache that are read in advance meanwhile are asked for far from each
 * other: the second one would have to wait for the first.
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
#define sp	$29
#define ra	$31

	.set	noreorder

	.macro	function name
	.section .text.\name, "ax", @progbits
	.align	5
	.globl	\name
	.type	\name, @function
\name:
	.endm

	.macro	end name
	.size	\name, . - \name
	.endm

/* Starts to read a line from memory */
	.macro	fetch address
#ifndef NO_PREF4
	pref	4, \address
#endif
	.endm

/* void _mxu_add_s16(int16_t* ioDest, const int16_t* inSrc, uint32_t inLines)
   void _mxu_mix_s16(int16_t* ioDest, const int16_t* inSrc, uint32_t inLines, uint32_t inVolume)
   For each sample: ((ioDest * 128) + (inSrc * inVolume) + (127 if inSrc is negative)) / 128, kept within 16 bits. */
	function	_mxu_add_s16
	lui	t1, 1
	S32I2M	xr11, t1				// 1, 0
	li	t1, 32767
	S32I2M	xr14, t1				// the limits
	nor	t1, t1, zero
	S32I2M	xr13, t1
	sltiu	t1, a2, 3
	addiu	a3, a2, -2				// the last 2 lines have nothing to read ahead
	movn	a3, a2, t1
	li	t0, 64
	movn	t0, zero, t1
1:
	addu	t1, a1, t0
	fetch	0(t1)
	S32LDD	xr3, a0, 0
	S32LDD	xr4, a0, 4
	D16MUL	xr7, xr11, xr3, xr8, HW
	S32LDD	xr1, a1, 0
	D16MUL	xr9, xr11, xr4, xr10, HW
	S32LDD	xr2, a1, 4
	D16MAC	xr7, xr11, xr1, xr8, AA, HW
	D16MAC	xr9, xr11, xr2, xr10, AA, HW
	S32LDD	xr3, a0, 8
	S32MAX	xr7, xr7, xr13
	S32MAX	xr8, xr8, xr13
	S32MIN	xr7, xr7, xr14
	S32MIN	xr8, xr8, xr14
	S32MAX	xr9, xr9, xr13
	S32MAX	xr10, xr10, xr13
	S32MIN	xr9, xr9, xr14
	S32MIN	xr10, xr10, xr14
	D32SARL	xr15, xr7, xr8, 0
	S32STD	xr15, a0, 0
	S32LDD	xr4, a0, 12
	D16MUL	xr7, xr11, xr3, xr8, HW
	D32SARL	xr15, xr9, xr10, 0
	S32LDD	xr1, a1, 8
	D16MUL	xr9, xr11, xr4, xr10, HW
	S32LDD	xr2, a1, 12
	D16MAC	xr7, xr11, xr1, xr8, AA, HW
	D16MAC	xr9, xr11, xr2, xr10, AA, HW
	S32STD	xr15, a0, 4
	S32MAX	xr7, xr7, xr13
	S32MAX	xr8, xr8, xr13
	S32MIN	xr7, xr7, xr14
	S32MIN	xr8, xr8, xr14
	S32MAX	xr9, xr9, xr13
	S32MAX	xr10, xr10, xr13
	S32LDD	xr3, a0, 16
	S32MIN	xr9, xr9, xr14
	S32MIN	xr10, xr10, xr14
	D32SARL	xr15, xr7, xr8, 0
	S32STD	xr15, a0, 8
	S32LDD	xr4, a0, 20
	addu	t2, a0, t0
	fetch	0(t2)
	D16MUL	xr7, xr11, xr3, xr8, HW
	D32SARL	xr15, xr9, xr10, 0
	S32LDD	xr1, a1, 16
	D16MUL	xr9, xr11, xr4, xr10, HW
	S32LDD	xr2, a1, 20
	D16MAC	xr7, xr11, xr1, xr8, AA, HW
	D16MAC	xr9, xr11, xr2, xr10, AA, HW
	S32STD	xr15, a0, 12
	S32MAX	xr7, xr7, xr13
	S32MAX	xr8, xr8, xr13
	S32MIN	xr7, xr7, xr14
	S32MIN	xr8, xr8, xr14
	S32MAX	xr9, xr9, xr13
	S32MAX	xr10, xr10, xr13
	S32LDD	xr3, a0, 24
	S32MIN	xr9, xr9, xr14
	S32MIN	xr10, xr10, xr14
	D32SARL	xr15, xr7, xr8, 0
	S32STD	xr15, a0, 16
	S32LDD	xr4, a0, 28
	D16MUL	xr7, xr11, xr3, xr8, HW
	D32SARL	xr15, xr9, xr10, 0
	S32LDD	xr1, a1, 24
	D16MUL	xr9, xr11, xr4, xr10, HW
	S32LDD	xr2, a1, 28
	D16MAC	xr7, xr11, xr1, xr8, AA, HW
	D16MAC	xr9, xr11, xr2, xr10, AA, HW
	S32STD	xr15, a0, 20
	S32MAX	xr7, xr7, xr13
	S32MAX	xr8, xr8, xr13
	S32MIN	xr7, xr7, xr14
	S32MIN	xr8, xr8, xr14
	S32MAX	xr9, xr9, xr13
	S32MAX	xr10, xr10, xr13
	S32MIN	xr9, xr9, xr14
	S32MIN	xr10, xr10, xr14
	D32SARL	xr15, xr7, xr8, 0
	S32STD	xr15, a0, 24
	D32SARL	xr15, xr9, xr10, 0
	S32STD	xr15, a0, 28
	addiu	a3, a3, -1
	addiu	a1, a1, 32
	bnez	a3, 1b
	addiu	a0, a0, 32
	li	a3, 2
	bnez	t0, 1b
	move	t0, zero
	jr	ra
	nop
	end	_mxu_add_s16

	function	_mxu_mix_s16
	lui	t1, 128
	or	t1, t1, a3
	S32I2M	xr11, t1				// 128, volume
	li	t1, 127
	S32I2M	xr12, t1				// 0, 127
	li	t1, 0x003fffff
	S32I2M	xr14, t1				// the limits, times 128
	nor	t1, t1, zero
	S32I2M	xr13, t1
	sltiu	t1, a2, 3
	addiu	a3, a2, -2				// the last 2 lines have nothing to read ahead
	movn	a3, a2, t1
	li	t0, 64
	movn	t0, zero, t1
1:
	addu	t1, a1, t0
	fetch	0(t1)
	S32LDD	xr3, a0, 0
	S32LDD	xr4, a0, 4
	D16MUL	xr7, xr11, xr3, xr8, HW
	S32LDD	xr1, a1, 0
	D16MUL	xr9, xr11, xr4, xr10, HW
	S32LDD	xr2, a1, 4
	D16MAC	xr7, xr11, xr1, xr8, AA, LW
	Q16SAR	xr5, xr1, xr2, xr6, 15
	D16MAC	xr9, xr11, xr2, xr10, AA, LW
	D16MAC	xr7, xr12, xr5, xr8, SS, LW
	S32LDD	xr3, a0, 8
	D16MAC	xr9, xr12, xr6, xr10, SS, LW
	S32MAX	xr7, xr7, xr13
	S32MAX	xr8, xr8, xr13
	S32MIN	xr7, xr7, xr14
	S32MIN	xr8, xr8, xr14
	S32MAX	xr9, xr9, xr13
	S32MAX	xr10, xr10, xr13
	S32MIN	xr9, xr9, xr14
	S32MIN	xr10, xr10, xr14
	D32SARL	xr15, xr7, xr8, 7
	S32STD	xr15, a0, 0
	S32LDD	xr4, a0, 12
	D16MUL	xr7, xr11, xr3, xr8, HW
	D32SARL	xr15, xr9, xr10, 7
	S32LDD	xr1, a1, 8
	D16MUL	xr9, xr11, xr4, xr10, HW
	S32LDD	xr2, a1, 12
	D16MAC	xr7, xr11, xr1, xr8, AA, LW
	Q16SAR	xr5, xr1, xr2, xr6, 15
	D16MAC	xr9, xr11, xr2, xr10, AA, LW
	D16MAC	xr7, xr12, xr5, xr8, SS, LW
	S32STD	xr15, a0, 4
	D16MAC	xr9, xr12, xr6, xr10, SS, LW
	S32MAX	xr7, xr7, xr13
	S32MAX	xr8, xr8, xr13
	S32MIN	xr7, xr7, xr14
	S32MIN	xr8, xr8, xr14
	S32MAX	xr9, xr9, xr13
	S32MAX	xr10, xr10, xr13
	S32LDD	xr3, a0, 16
	S32MIN	xr9, xr9, xr14
	S32MIN	xr10, xr10, xr14
	D32SARL	xr15, xr7, xr8, 7
	S32STD	xr15, a0, 8
	S32LDD	xr4, a0, 20
	addu	t2, a0, t0
	fetch	0(t2)
	D16MUL	xr7, xr11, xr3, xr8, HW
	D32SARL	xr15, xr9, xr10, 7
	S32LDD	xr1, a1, 16
	D16MUL	xr9, xr11, xr4, xr10, HW
	S32LDD	xr2, a1, 20
	D16MAC	xr7, xr11, xr1, xr8, AA, LW
	Q16SAR	xr5, xr1, xr2, xr6, 15
	D16MAC	xr9, xr11, xr2, xr10, AA, LW
	D16MAC	xr7, xr12, xr5, xr8, SS, LW
	S32STD	xr15, a0, 12
	D16MAC	xr9, xr12, xr6, xr10, SS, LW
	S32MAX	xr7, xr7, xr13
	S32MAX	xr8, xr8, xr13
	S32MIN	xr7, xr7, xr14
	S32MIN	xr8, xr8, xr14
	S32MAX	xr9, xr9, xr13
	S32MAX	xr10, xr10, xr13
	S32LDD	xr3, a0, 24
	S32MIN	xr9, xr9, xr14
	S32MIN	xr10, xr10, xr14
	D32SARL	xr15, xr7, xr8, 7
	S32STD	xr15, a0, 16
	S32LDD	xr4, a0, 28
	D16MUL	xr7, xr11, xr3, xr8, HW
	D32SARL	xr15, xr9, xr10, 7
	S32LDD	xr1, a1, 24
	D16MUL	xr9, xr11, xr4, xr10, HW
	S32LDD	xr2, a1, 28
	D16MAC	xr7, xr11, xr1, xr8, AA, LW
	Q16SAR	xr5, xr1, xr2, xr6, 15
	D16MAC	xr9, xr11, xr2, xr10, AA, LW
	D16MAC	xr7, xr12, xr5, xr8, SS, LW
	S32STD	xr15, a0, 20
	D16MAC	xr9, xr12, xr6, xr10, SS, LW
	S32MAX	xr7, xr7, xr13
	S32MAX	xr8, xr8, xr13
	S32MIN	xr7, xr7, xr14
	S32MIN	xr8, xr8, xr14
	S32MAX	xr9, xr9, xr13
	S32MAX	xr10, xr10, xr13
	S32MIN	xr9, xr9, xr14
	S32MIN	xr10, xr10, xr14
	D32SARL	xr15, xr7, xr8, 7
	S32STD	xr15, a0, 24
	D32SARL	xr15, xr9, xr10, 7
	S32STD	xr15, a0, 28
	addiu	a3, a3, -1
	addiu	a1, a1, 32
	bnez	a3, 1b
	addiu	a0, a0, 32
	li	a3, 2
	bnez	t0, 1b
	move	t0, zero
	jr	ra
	nop
	end	_mxu_mix_s16

/* void _mxu_blend_rgb565(uint16_t* ioDest, const uint16_t* inSrc, uint32_t inCount, uint32_t inLevel, int32_t inDestNext,
                          int32_t inSrcNext)
   Each component of 4 pixels goes to the 4 bytes of a register: green and red as they are, blue times 8, for there is no
   instruction to clear the bits above it. Q8MUL and Q8MAC multiply these bytes, and shifts put the results in their places. */
	function	_mxu_blend_rgb565
	lw	t0, 16(sp)
	lw	t1, 20(sp)
	lui	t2, 0x0101
	ori	t2, t2, 0x0101
	mul	t3, t2, a3
	li	t4, 32
	subu	t4, t4, a3
	srl	a3, a2, 4				// how many times 16 pixels
	mul	t4, t4, t2
	andi	a2, a2, 12				// and the other ones
	addu	t0, t0, a0
	S32I2M	xr14, t3				// level of inSrc in each byte
	andi	t2, a1, 2
	S32I2M	xr15, t4				// and the one of ioDest
	bnez	t2, 4f
	addu	t1, t1, a1
	beqz	a3, 2f
	nop
1:
	fetch	0(t1)
	S32LDD	xr1, a1, 0
	S32LDD	xr2, a1, 4
	S32LDD	xr3, a0, 0
	Q16SLL	xr5, xr1, xr2, xr6, 5
	S32LDD	xr4, a0, 4
	Q16SLR	xr5, xr5, xr6, xr6, 10
	S32SFL	xr0, xr6, xr5, xr5, ptn1
	Q16SLR	xr8, xr1, xr2, xr9, 11
	Q16SLL	xr6, xr3, xr4, xr7, 5
	S32SFL	xr0, xr9, xr8, xr8, ptn1
	Q16SLL	xr11, xr1, xr2, xr12, 3
	Q16SLR	xr6, xr6, xr7, xr7, 10
	Q16SLR	xr9, xr3, xr4, xr10, 11
	S32SFL	xr0, xr12, xr11, xr11, ptn1
	S32SFL	xr0, xr7, xr6, xr6, ptn1
	S32SFL	xr0, xr10, xr9, xr9, ptn1
	Q16SLL	xr12, xr3, xr4, xr13, 3
	Q8MUL	xr7, xr5, xr14, xr5
	Q8MUL	xr10, xr8, xr14, xr8
	S32SFL	xr0, xr13, xr12, xr12, ptn1
	Q8MUL	xr13, xr11, xr14, xr11
	Q8MAC	xr7, xr6, xr15, xr5, AA
	Q8MAC	xr10, xr9, xr15, xr8, AA
	Q8MAC	xr13, xr12, xr15, xr11, AA
	Q16SLR	xr5, xr5, xr7, xr7, 5
	Q16SLR	xr8, xr8, xr10, xr10, 5
	Q16SLL	xr5, xr5, xr7, xr7, 5
	Q16SLL	xr8, xr8, xr10, xr10, 11
	Q16SLR	xr11, xr11, xr13, xr13, 8
	Q16ACC	xr5, xr8, xr11, xr0, AA
	S32LDD	xr1, a1, 8
	S32LDD	xr2, a1, 12
	S32STD	xr5, a0, 0
	Q16ACC	xr7, xr10, xr13, xr0, AA
	Q16SLL	xr5, xr1, xr2, xr6, 5
	S32LDD	xr3, a0, 8
	S32LDD	xr4, a0, 12
	Q16SLR	xr5, xr5, xr6, xr6, 10
	S32STD	xr7, a0, 4
	S32SFL	xr0, xr6, xr5, xr5, ptn1
	Q16SLR	xr8, xr1, xr2, xr9, 11
	Q16SLL	xr6, xr3, xr4, xr7, 5
	S32SFL	xr0, xr9, xr8, xr8, ptn1
	Q16SLL	xr11, xr1, xr2, xr12, 3
	Q16SLR	xr6, xr6, xr7, xr7, 10
	Q16SLR	xr9, xr3, xr4, xr10, 11
	S32SFL	xr0, xr12, xr11, xr11, ptn1
	S32SFL	xr0, xr7, xr6, xr6, ptn1
	S32SFL	xr0, xr10, xr9, xr9, ptn1
	Q16SLL	xr12, xr3, xr4, xr13, 3
	Q8MUL	xr7, xr5, xr14, xr5
	Q8MUL	xr10, xr8, xr14, xr8
	S32SFL	xr0, xr13, xr12, xr12, ptn1
	Q8MUL	xr13, xr11, xr14, xr11
	Q8MAC	xr7, xr6, xr15, xr5, AA
	Q8MAC	xr10, xr9, xr15, xr8, AA
	Q8MAC	xr13, xr12, xr15, xr11, AA
	Q16SLR	xr5, xr5, xr7, xr7, 5
	Q16SLR	xr8, xr8, xr10, xr10, 5
	Q16SLL	xr5, xr5, xr7, xr7, 5
	Q16SLL	xr8, xr8, xr10, xr10, 11
	Q16SLR	xr11, xr11, xr13, xr13, 8
	Q16ACC	xr5, xr8, xr11, xr0, AA
	S32LDD	xr1, a1, 16
	S32LDD	xr2, a1, 20
	S32STD	xr5, a0, 8
	Q16ACC	xr7, xr10, xr13, xr0, AA
	fetch	0(t0)
	Q16SLL	xr5, xr1, xr2, xr6, 5
	S32LDD	xr3, a0, 16
	S32LDD	xr4, a0, 20
	Q16SLR	xr5, xr5, xr6, xr6, 10
	S32STD	xr7, a0, 12
	S32SFL	xr0, xr6, xr5, xr5, ptn1
	Q16SLR	xr8, xr1, xr2, xr9, 11
	Q16SLL	xr6, xr3, xr4, xr7, 5
	S32SFL	xr0, xr9, xr8, xr8, ptn1
	Q16SLL	xr11, xr1, xr2, xr12, 3
	Q16SLR	xr6, xr6, xr7, xr7, 10
	Q16SLR	xr9, xr3, xr4, xr10, 11
	S32SFL	xr0, xr12, xr11, xr11, ptn1
	S32SFL	xr0, xr7, xr6, xr6, ptn1
	S32SFL	xr0, xr10, xr9, xr9, ptn1
	Q16SLL	xr12, xr3, xr4, xr13, 3
	Q8MUL	xr7, xr5, xr14, xr5
	Q8MUL	xr10, xr8, xr14, xr8
	S32SFL	xr0, xr13, xr12, xr12, ptn1
	Q8MUL	xr13, xr11, xr14, xr11
	Q8MAC	xr7, xr6, xr15, xr5, AA
	Q8MAC	xr10, xr9, xr15, xr8, AA
	Q8MAC	xr13, xr12, xr15, xr11, AA
	Q16SLR	xr5, xr5, xr7, xr7, 5
	Q16SLR	xr8, xr8, xr10, xr10, 5
	Q16SLL	xr5, xr5, xr7, xr7, 5
	Q16SLL	xr8, xr8, xr10, xr10, 11
	Q16SLR	xr11, xr11, xr13, xr13, 8
	Q16ACC	xr5, xr8, xr11, xr0, AA
	S32LDD	xr1, a1, 24
	S32LDD	xr2, a1, 28
	S32STD	xr5, a0, 16
	Q16ACC	xr7, xr10, xr13, xr0, AA
	Q16SLL	xr5, xr1, xr2, xr6, 5
	S32LDD	xr3, a0, 24
	S32LDD	xr4, a0, 28
	Q16SLR	xr5, xr5, xr6, xr6, 10
	S32STD	xr7, a0, 20
	S32SFL	xr0, xr6, xr5, xr5, ptn1
	Q16SLR	xr8, xr1, xr2, xr9, 11
	Q16SLL	xr6, xr3, xr4, xr7, 5
	S32SFL	xr0, xr9, xr8, xr8, ptn1
	Q16SLL	xr11, xr1, xr2, xr12, 3
	Q16SLR	xr6, xr6, xr7, xr7, 10
	Q16SLR	xr9, xr3, xr4, xr10, 11
	S32SFL	xr0, xr12, xr11, xr11, ptn1
	S32SFL	xr0, xr7, xr6, xr6, ptn1
	S32SFL	xr0, xr10, xr9, xr9, ptn1
	Q16SLL	xr12, xr3, xr4, xr13, 3
	Q8MUL	xr7, xr5, xr14, xr5
	Q8MUL	xr10, xr8, xr14, xr8
	S32SFL	xr0, xr13, xr12, xr12, ptn1
	Q8MUL	xr13, xr11, xr14, xr11
	Q8MAC	xr7, xr6, xr15, xr5, AA
	Q8MAC	xr10, xr9, xr15, xr8, AA
	Q8MAC	xr13, xr12, xr15, xr11, AA
	Q16SLR	xr5, xr5, xr7, xr7, 5
	Q16SLR	xr8, xr8, xr10, xr10, 5
	Q16SLL	xr5, xr5, xr7, xr7, 5
	Q16SLL	xr8, xr8, xr10, xr10, 11
	Q16SLR	xr11, xr11, xr13, xr13, 8
	Q16ACC	xr5, xr8, xr11, xr0, AA
	Q16ACC	xr7, xr10, xr13, xr0, AA
	S32STD	xr5, a0, 24
	S32STD	xr7, a0, 28
	addiu	a3, a3, -1
	addiu	t1, t1, 32
	addiu	t0, t0, 32
	addiu	a1, a1, 32
	bnez	a3, 1b
	addiu	a0, a0, 32
2:
	beqz	a2, 7f
	nop
3:
	fetch	0(t1)
	S32LDD	xr1, a1, 0
	S32LDD	xr2, a1, 4
	S32LDD	xr3, a0, 0
	Q16SLL	xr5, xr1, xr2, xr6, 5
	S32LDD	xr4, a0, 4
	Q16SLR	xr5, xr5, xr6, xr6, 10
	S32SFL	xr0, xr6, xr5, xr5, ptn1
	Q16SLR	xr8, xr1, xr2, xr9, 11
	Q16SLL	xr6, xr3, xr4, xr7, 5
	S32SFL	xr0, xr9, xr8, xr8, ptn1
	Q16SLL	xr11, xr1, xr2, xr12, 3
	Q16SLR	xr6, xr6, xr7, xr7, 10
	Q16SLR	xr9, xr3, xr4, xr10, 11
	S32SFL	xr0, xr12, xr11, xr11, ptn1
	S32SFL	xr0, xr7, xr6, xr6, ptn1
	S32SFL	xr0, xr10, xr9, xr9, ptn1
	Q16SLL	xr12, xr3, xr4, xr13, 3
	Q8MUL	xr7, xr5, xr14, xr5
	fetch	0(t0)
	Q8MUL	xr10, xr8, xr14, xr8
	S32SFL	xr0, xr13, xr12, xr12, ptn1
	Q8MUL	xr13, xr11, xr14, xr11
	Q8MAC	xr7, xr6, xr15, xr5, AA
	Q8MAC	xr10, xr9, xr15, xr8, AA
	Q8MAC	xr13, xr12, xr15, xr11, AA
	Q16SLR	xr5, xr5, xr7, xr7, 5
	Q16SLR	xr8, xr8, xr10, xr10, 5
	Q16SLL	xr5, xr5, xr7, xr7, 5
	Q16SLL	xr8, xr8, xr10, xr10, 11
	Q16SLR	xr11, xr11, xr13, xr13, 8
	Q16ACC	xr5, xr8, xr11, xr0, AA
	Q16ACC	xr7, xr10, xr13, xr0, AA
	S32STD	xr5, a0, 0
	S32STD	xr7, a0, 4
	addiu	a2, a2, -4
	addiu	t1, t1, 8
	addiu	t0, t0, 8
	addiu	a1, a1, 8
	bnez	a2, 3b
	addiu	a0, a0, 8
	jr	ra
	nop

4: // inSrc is not a multiple of 4: the pixels come from the words around them
	beqz	a3, 6f
	addiu	a1, a1, -2
5:
	fetch	0(t1)
	S32LDD	xr1, a1, 0
	S32LDD	xr2, a1, 4
	S32LDD	xr5, a1, 8
	S32ALN	xr1, xr2, xr1, t2
	S32ALN	xr2, xr5, xr2, t2
	Q16SLL	xr5, xr1, xr2, xr6, 5
	S32LDD	xr3, a0, 0
	S32LDD	xr4, a0, 4
	Q16SLR	xr5, xr5, xr6, xr6, 10
	S32SFL	xr0, xr6, xr5, xr5, ptn1
	Q16SLR	xr8, xr1, xr2, xr9, 11
	Q16SLL	xr6, xr3, xr4, xr7, 5
	S32SFL	xr0, xr9, xr8, xr8, ptn1
	Q16SLL	xr11, xr1, xr2, xr12, 3
	Q16SLR	xr6, xr6, xr7, xr7, 10
	Q16SLR	xr9, xr3, xr4, xr10, 11
	S32SFL	xr0, xr12, xr11, xr11, ptn1
	S32SFL	xr0, xr7, xr6, xr6, ptn1
	S32SFL	xr0, xr10, xr9, xr9, ptn1
	Q16SLL	xr12, xr3, xr4, xr13, 3
	Q8MUL	xr7, xr5, xr14, xr5
	Q8MUL	xr10, xr8, xr14, xr8
	S32SFL	xr0, xr13, xr12, xr12, ptn1
	Q8MUL	xr13, xr11, xr14, xr11
	Q8MAC	xr7, xr6, xr15, xr5, AA
	Q8MAC	xr10, xr9, xr15, xr8, AA
	Q8MAC	xr13, xr12, xr15, xr11, AA
	Q16SLR	xr5, xr5, xr7, xr7, 5
	Q16SLR	xr8, xr8, xr10, xr10, 5
	Q16SLL	xr5, xr5, xr7, xr7, 5
	Q16SLL	xr8, xr8, xr10, xr10, 11
	Q16SLR	xr11, xr11, xr13, xr13, 8
	Q16ACC	xr5, xr8, xr11, xr0, AA
	S32LDD	xr1, a1, 8
	S32STD	xr5, a0, 0
	S32LDD	xr2, a1, 12
	S32LDD	xr5, a1, 16
	S32ALN	xr1, xr2, xr1, t2
	S32ALN	xr2, xr5, xr2, t2
	Q16ACC	xr7, xr10, xr13, xr0, AA
	Q16SLL	xr5, xr1, xr2, xr6, 5
	S32LDD	xr3, a0, 8
	S32LDD	xr4, a0, 12
	Q16SLR	xr5, xr5, xr6, xr6, 10
	S32STD	xr7, a0, 4
	S32SFL	xr0, xr6, xr5, xr5, ptn1
	Q16SLR	xr8, xr1, xr2, xr9, 11
	Q16SLL	xr6, xr3, xr4, xr7, 5
	S32SFL	xr0, xr9, xr8, xr8, ptn1
	Q16SLL	xr11, xr1, xr2, xr12, 3
	Q16SLR	xr6, xr6, xr7, xr7, 10
	Q16SLR	xr9, xr3, xr4, xr10, 11
	S32SFL	xr0, xr12, xr11, xr11, ptn1
	S32SFL	xr0, xr7, xr6, xr6, ptn1
	S32SFL	xr0, xr10, xr9, xr9, ptn1
	Q16SLL	xr12, xr3, xr4, xr13, 3
	Q8MUL	xr7, xr5, xr14, xr5
	Q8MUL	xr10, xr8, xr14, xr8
	S32SFL	xr0, xr13, xr12, xr12, ptn1
	Q8MUL	xr13, xr11, xr14, xr11
	Q8MAC	xr7, xr6, xr15, xr5, AA
	Q8MAC	xr10, xr9, xr15, xr8, AA
	Q8MAC	xr13, xr12, xr15, xr11, AA
	Q16SLR	xr5, xr5, xr7, xr7, 5
	Q16SLR	xr8, xr8, xr10, xr10, 5
	Q16SLL	xr5, xr5, xr7, xr7, 5
	Q16SLL	xr8, xr8, xr10, xr10, 11
	Q16SLR	xr11, xr11, xr13, xr13, 8
	Q16ACC	xr5, xr8, xr11, xr0, AA
	S32LDD	xr1, a1, 16
	S32STD	xr5, a0, 8
	S32LDD	xr2, a1, 20
	S32LDD	xr5, a1, 24
	fetch	0(t0)
	S32ALN	xr1, xr2, xr1, t2
	S32ALN	xr2, xr5, xr2, t2
	Q16ACC	xr7, xr10, xr13, xr0, AA
	Q16SLL	xr5, xr1, xr2, xr6, 5
	S32LDD	xr3, a0, 16
	S32LDD	xr4, a0, 20
	Q16SLR	xr5, xr5, xr6, xr6, 10
	S32STD	xr7, a0, 12
	S32SFL	xr0, xr6, xr5, xr5, ptn1
	Q16SLR	xr8, xr1, xr2, xr9, 11
	Q16SLL	xr6, xr3, xr4, xr7, 5
	S32SFL	xr0, xr9, xr8, xr8, ptn1
	Q16SLL	xr11, xr1, xr2, xr12, 3
	Q16SLR	xr6, xr6, xr7, xr7, 10
	Q16SLR	xr9, xr3, xr4, xr10, 11
	S32SFL	xr0, xr12, xr11, xr11, ptn1
	S32SFL	xr0, xr7, xr6, xr6, ptn1
	S32SFL	xr0, xr10, xr9, xr9, ptn1
	Q16SLL	xr12, xr3, xr4, xr13, 3
	Q8MUL	xr7, xr5, xr14, xr5
	Q8MUL	xr10, xr8, xr14, xr8
	S32SFL	xr0, xr13, xr12, xr12, ptn1
	Q8MUL	xr13, xr11, xr14, xr11
	Q8MAC	xr7, xr6, xr15, xr5, AA
	Q8MAC	xr10, xr9, xr15, xr8, AA
	Q8MAC	xr13, xr12, xr15, xr11, AA
	Q16SLR	xr5, xr5, xr7, xr7, 5
	Q16SLR	xr8, xr8, xr10, xr10, 5
	Q16SLL	xr5, xr5, xr7, xr7, 5
	Q16SLL	xr8, xr8, xr10, xr10, 11
	Q16SLR	xr11, xr11, xr13, xr13, 8
	Q16ACC	xr5, xr8, xr11, xr0, AA
	S32LDD	xr1, a1, 24
	S32STD	xr5, a0, 16
	S32LDD	xr2, a1, 28
	S32LDD	xr5, a1, 32
	S32ALN	xr1, xr2, xr1, t2
	S32ALN	xr2, xr5, xr2, t2
	Q16ACC	xr7, xr10, xr13, xr0, AA
	Q16SLL	xr5, xr1, xr2, xr6, 5
	S32LDD	xr3, a0, 24
	S32LDD	xr4, a0, 28
	Q16SLR	xr5, xr5, xr6, xr6, 10
	S32STD	xr7, a0, 20
	S32SFL	xr0, xr6, xr5, xr5, ptn1
	Q16SLR	xr8, xr1, xr2, xr9, 11
	Q16SLL	xr6, xr3, xr4, xr7, 5
	S32SFL	xr0, xr9, xr8, xr8, ptn1
	Q16SLL	xr11, xr1, xr2, xr12, 3
	Q16SLR	xr6, xr6, xr7, xr7, 10
	Q16SLR	xr9, xr3, xr4, xr10, 11
	S32SFL	xr0, xr12, xr11, xr11, ptn1
	S32SFL	xr0, xr7, xr6, xr6, ptn1
	S32SFL	xr0, xr10, xr9, xr9, ptn1
	Q16SLL	xr12, xr3, xr4, xr13, 3
	Q8MUL	xr7, xr5, xr14, xr5
	Q8MUL	xr10, xr8, xr14, xr8
	S32SFL	xr0, xr13, xr12, xr12, ptn1
	Q8MUL	xr13, xr11, xr14, xr11
	Q8MAC	xr7, xr6, xr15, xr5, AA
	Q8MAC	xr10, xr9, xr15, xr8, AA
	Q8MAC	xr13, xr12, xr15, xr11, AA
	Q16SLR	xr5, xr5, xr7, xr7, 5
	Q16SLR	xr8, xr8, xr10, xr10, 5
	Q16SLL	xr5, xr5, xr7, xr7, 5
	Q16SLL	xr8, xr8, xr10, xr10, 11
	Q16SLR	xr11, xr11, xr13, xr13, 8
	Q16ACC	xr5, xr8, xr11, xr0, AA
	Q16ACC	xr7, xr10, xr13, xr0, AA
	S32STD	xr5, a0, 24
	S32STD	xr7, a0, 28
	addiu	a3, a3, -1
	addiu	t1, t1, 32
	addiu	t0, t0, 32
	addiu	a1, a1, 32
	bnez	a3, 5b
	addiu	a0, a0, 32
	beqz	a2, 7f
	nop
6:
	fetch	0(t1)
	S32LDD	xr1, a1, 0
	S32LDD	xr2, a1, 4
	S32LDD	xr5, a1, 8
	S32ALN	xr1, xr2, xr1, t2
	S32ALN	xr2, xr5, xr2, t2
	Q16SLL	xr5, xr1, xr2, xr6, 5
	S32LDD	xr3, a0, 0
	S32LDD	xr4, a0, 4
	Q16SLR	xr5, xr5, xr6, xr6, 10
	S32SFL	xr0, xr6, xr5, xr5, ptn1
	Q16SLR	xr8, xr1, xr2, xr9, 11
	Q16SLL	xr6, xr3, xr4, xr7, 5
	S32SFL	xr0, xr9, xr8, xr8, ptn1
	Q16SLL	xr11, xr1, xr2, xr12, 3
	Q16SLR	xr6, xr6, xr7, xr7, 10
	Q16SLR	xr9, xr3, xr4, xr10, 11
	S32SFL	xr0, xr12, xr11, xr11, ptn1
	S32SFL	xr0, xr7, xr6, xr6, ptn1
	S32SFL	xr0, xr10, xr9, xr9, ptn1
	fetch	0(t0)
	Q16SLL	xr12, xr3, xr4, xr13, 3
	Q8MUL	xr7, xr5, xr14, xr5
	Q8MUL	xr10, xr8, xr14, xr8
	S32SFL	xr0, xr13, xr12, xr12, ptn1
	Q8MUL	xr13, xr11, xr14, xr11
	Q8MAC	xr7, xr6, xr15, xr5, AA
	Q8MAC	xr10, xr9, xr15, xr8, AA
	Q8MAC	xr13, xr12, xr15, xr11, AA
	Q16SLR	xr5, xr5, xr7, xr7, 5
	Q16SLR	xr8, xr8, xr10, xr10, 5
	Q16SLL	xr5, xr5, xr7, xr7, 5
	Q16SLL	xr8, xr8, xr10, xr10, 11
	Q16SLR	xr11, xr11, xr13, xr13, 8
	Q16ACC	xr5, xr8, xr11, xr0, AA
	Q16ACC	xr7, xr10, xr13, xr0, AA
	S32STD	xr5, a0, 0
	S32STD	xr7, a0, 4
	addiu	a2, a2, -4
	addiu	t1, t1, 8
	addiu	t0, t0, 8
	addiu	a1, a1, 8
	bnez	a2, 6b
	addiu	a0, a0, 8
7:
	jr	ra
	nop
	end	_mxu_blend_rgb565

#endif
