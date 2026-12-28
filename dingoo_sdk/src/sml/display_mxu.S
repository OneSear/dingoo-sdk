/*
 * Images that display_flip() stretches, for the MXU of the JZ4740: see display.c, which has the same thing for the other
 * processors and the firmwares without MXU, and dingoo/mxu.h for the macros. Both give the same pixels.
 *
 * First the linear filter. A color that lies between two others is ((a * (32 - f)) + (b * f) + 16) / 32, for each of its
 * components. Q8MUL and Q8MAC multiply four bytes at once. Red and blue are first multiplied by 8, plus 4, and green by 4, plus
 * 2: this makes the 16 above, and the results are where a shift, or the choice of some bytes, finds them.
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
#define s0	$16
#define s1	$17
#define s2	$18
#define s3	$19
#define s4	$20
#define s5	$21
#define t8	$24
#define t9	$25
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

/* Starts to read a line of the cache from memory */
	.macro	fetch address
#ifndef NO_PREF4
	pref	4, \address
#endif
	.endm

/* Reserves a line of the cache which is going to be written entirely */
	.macro	prepare address
#ifndef NO_PREF30
	pref	30, \address
#endif
	.endm

/* void _display_mxu_spread(uint32_t* outPixels, const uint16_t* inSrc, uint32_t inCount, const uint16_t* inNext)
   Spreads the components of RGB565 pixels over 4 bytes: 0, red, green and blue. inCount is rounded up to a multiple of 8. The
   pixels at inNext are read from memory meanwhile. */
	function	_display_mxu_spread
	li	t0, 0x00040004
	S32I2M	xr14, t0
	li	t0, 0x02040204
	S32I2M	xr15, t0
1:
	fetch	0(a3)
	addiu	a3, a3, 16
	S32LDD	xr1, a1, 0
	S32LDD	xr2, a1, 4
	S32LDD	xr9, a1, 8
	Q16SLL	xr5, xr1, xr2, xr6, 5
	Q16SLR	xr3, xr1, xr2, xr4, 11
	Q16SLR	xr5, xr5, xr6, xr6, 10
	Q16SLL	xr7, xr1, xr2, xr8, 11
	Q16SLL	xr3, xr3, xr4, xr4, 3
	Q16SLL	xr5, xr5, xr6, xr6, 10
	Q16SLR	xr7, xr7, xr8, xr8, 8
	Q16ACC	xr3, xr14, xr0, xr4, AA
	Q16ACC	xr5, xr7, xr15, xr0, AA
	Q16ACC	xr6, xr8, xr15, xr0, AA
	S32SFL	xr1, xr3, xr5, xr3, ptn3
	S32LDD	xr10, a1, 12
	S32SFL	xr2, xr4, xr6, xr4, ptn3
	S32STD	xr1, a0, 4
	S32STD	xr3, a0, 0
	S32STD	xr2, a0, 12
	Q16SLL	xr13, xr9, xr10, xr1, 5
	Q16SLR	xr11, xr9, xr10, xr12, 11
	Q16SLR	xr13, xr13, xr1, xr1, 10
	Q16SLL	xr2, xr9, xr10, xr3, 11
	Q16SLL	xr11, xr11, xr12, xr12, 3
	Q16SLL	xr13, xr13, xr1, xr1, 10
	Q16SLR	xr2, xr2, xr3, xr3, 8
	Q16ACC	xr11, xr14, xr0, xr12, AA
	Q16ACC	xr13, xr2, xr15, xr0, AA
	Q16ACC	xr1, xr3, xr15, xr0, AA
	S32SFL	xr9, xr11, xr13, xr11, ptn3
	S32SFL	xr10, xr12, xr1, xr12, ptn3
	S32STD	xr4, a0, 8
	S32STD	xr11, a0, 16
	S32STD	xr9, a0, 20
	S32STD	xr12, a0, 24
	S32STD	xr10, a0, 28
	addiu	a2, a2, -8
	addiu	a1, a1, 16
	bgtz	a2, 1b
	addiu	a0, a0, 32
	jr	ra
	nop
	end	_display_mxu_spread

/* void _display_mxu_stretch(uint32_t* outLine, const uint32_t* inPixels, const uint16_t* inIndex, const uint32_t* inWeight,
                             uint32_t inCount)
   Makes inCount pixels, a multiple of 8, from two pixels that follow each other in inPixels: inIndex tells which ones, and
   inWeight has the weight of the second one for each byte: 0, f, f * 2 and f. Each 4 pixels are written as 4 bytes of red, 4 of
   green and 4 of blue. */
	function	_display_mxu_stretch
	lw	t0, 16(sp)
	li	t1, 0x00204020
	S32I2M	xr13, t1				// weights of both pixels together
	li	t1, 0x04040404
	S32I2M	xr14, t1
	li	t1, 0x02020202
	S32I2M	xr15, t1
	addiu	t1, a1, 4
1:
	lhu	t3, 2(a2)
	lhu	t2, 0(a2)
	S32LDD	xr7, a3, 4
	S32LDD	xr3, a3, 0
	S32LDDV	xr5, a1, t3, 2
	D32ADD	xr8, xr13, xr7, xr0, SS
	S32LDDV	xr1, a1, t2, 2
	Q8MUL	xr5, xr5, xr8, xr8
	D32ADD	xr4, xr13, xr3, xr0, SS
	S32LDDV	xr6, t1, t3, 2
	lhu	t4, 4(a2)
	lhu	t5, 6(a2)
	Q8MUL	xr1, xr1, xr4, xr4
	S32LDDV	xr2, t1, t2, 2
	Q8MAC	xr5, xr6, xr7, xr8, AA
	S32LDD	xr11, a3, 8
	S32LDD	xr7, a3, 12
	Q8MAC	xr1, xr2, xr3, xr4, AA
	S32LDDV	xr9, a1, t4, 2
	S32LDDV	xr6, a1, t5, 2
	D32ADD	xr12, xr13, xr11, xr0, SS
	D32ADD	xr3, xr13, xr7, xr0, SS
	Q8MUL	xr9, xr9, xr12, xr12
	Q8MUL	xr6, xr6, xr3, xr3
	S32LDDV	xr10, t1, t4, 2
	S32LDDV	xr2, t1, t5, 2
	Q8MAC	xr9, xr10, xr11, xr12, AA
	Q8MAC	xr6, xr2, xr7, xr3, AA
	lhu	t3, 10(a2)
	S32SFL	xr4, xr8, xr4, xr0, ptn2
	S32SFL	xr12, xr3, xr12, xr0, ptn2
	lhu	t2, 8(a2)
	S32SFL	xr1, xr5, xr1, xr0, ptn2
	S32SFL	xr9, xr6, xr9, xr0, ptn2
	S32SFL	xr4, xr12, xr4, xr2, ptn3
	S32LDD	xr7, a3, 20
	S32SFL	xr0, xr9, xr1, xr9, ptn3
	D32SLL	xr4, xr4, xr0, xr0, 2
	S32LDDV	xr5, a1, t3, 2
	D32SLL	xr9, xr9, xr2, xr2, 3
	D32ADD	xr4, xr4, xr15, xr0, AA
	S32LDD	xr3, a3, 16
	D32ADD	xr8, xr13, xr7, xr0, SS
	D32ACC	xr9, xr14, xr0, xr2, AA
	S32STD	xr4, a0, 4
	S32LDDV	xr1, a1, t2, 2
	Q8MUL	xr5, xr5, xr8, xr8
	D32ADD	xr4, xr13, xr3, xr0, SS
	S32LDDV	xr6, t1, t3, 2
	lhu	t4, 12(a2)
	lhu	t5, 14(a2)
	S32STD	xr2, a0, 8
	Q8MUL	xr1, xr1, xr4, xr4
	S32LDDV	xr2, t1, t2, 2
	Q8MAC	xr5, xr6, xr7, xr8, AA
	S32STD	xr9, a0, 0
	S32LDD	xr11, a3, 24
	S32LDD	xr7, a3, 28
	Q8MAC	xr1, xr2, xr3, xr4, AA
	S32LDDV	xr9, a1, t4, 2
	S32LDDV	xr6, a1, t5, 2
	D32ADD	xr12, xr13, xr11, xr0, SS
	D32ADD	xr3, xr13, xr7, xr0, SS
	Q8MUL	xr9, xr9, xr12, xr12
	Q8MUL	xr6, xr6, xr3, xr3
	S32LDDV	xr10, t1, t4, 2
	S32LDDV	xr2, t1, t5, 2
	Q8MAC	xr9, xr10, xr11, xr12, AA
	Q8MAC	xr6, xr2, xr7, xr3, AA
	S32SFL	xr1, xr5, xr1, xr0, ptn2
	S32SFL	xr4, xr8, xr4, xr0, ptn2
	S32SFL	xr9, xr6, xr9, xr0, ptn2
	S32SFL	xr12, xr3, xr12, xr0, ptn2
	S32SFL	xr0, xr9, xr1, xr9, ptn3
	S32SFL	xr4, xr12, xr4, xr2, ptn3
	D32SLL	xr9, xr9, xr2, xr2, 3
	D32ACC	xr9, xr14, xr0, xr2, AA
	D32SLL	xr4, xr4, xr0, xr0, 2
	D32ADD	xr4, xr4, xr15, xr0, AA
	S32STD	xr9, a0, 12
	S32STD	xr4, a0, 16
	S32STD	xr2, a0, 20
	addiu	t0, t0, -8
	addiu	a2, a2, 16
	addiu	a3, a3, 32
	bnez	t0, 1b
	addiu	a0, a0, 24
	jr	ra
	nop
	end	_display_mxu_stretch

/* void _display_mxu_mix(uint16_t* outLine, const uint32_t* inLine0, const uint32_t* inLine1, uint32_t inCount, uint32_t inFract)
   Makes a line of RGB565 pixels, a multiple of 16, from two lines that _display_mxu_stretch() has made: inFract is the weight of
   the second one, from 0 to 31. */
	function	_display_mxu_mix
	lw	t0, 16(sp)
	beqz	t0, 3f
	andi	t4, a0, 31
	li	t1, 0x01010101
	mul	t2, t0, t1
	li	t3, 0x20202020
	subu	t3, t3, t2
	S32I2M	xr15, t2				// weight of inLine1 in each byte
	S32I2M	xr14, t3				// and the one of inLine0
1:
	bnez	t4, 2f
	addiu	a3, a3, -16
	prepare	0(a0)
2:
	S32LDD	xr1, a1, 0
	S32LDD	xr2, a1, 4
	S32LDD	xr3, a1, 8
	Q8MUL	xr1, xr1, xr14, xr7
	Q8MUL	xr2, xr2, xr14, xr8
	S32LDD	xr4, a2, 0
	S32LDD	xr5, a2, 4
	Q8MUL	xr3, xr3, xr14, xr9
	S32LDD	xr6, a2, 8
	Q8MAC	xr1, xr4, xr15, xr7, AA
	Q8MAC	xr2, xr5, xr15, xr8, AA
	Q8MAC	xr3, xr6, xr15, xr9, AA
	Q16SLR	xr1, xr1, xr7, xr7, 8
	Q16SLR	xr2, xr2, xr8, xr8, 7
	Q16SLL	xr1, xr1, xr7, xr7, 11
	Q16SLL	xr2, xr2, xr8, xr8, 5
	Q16SLR	xr3, xr3, xr9, xr9, 8
	Q16ACC	xr1, xr2, xr3, xr0, AA
	Q16ACC	xr7, xr8, xr9, xr0, AA
	S32STD	xr1, a0, 4
	S32LDD	xr1, a1, 12
	S32LDD	xr2, a1, 16
	S32STD	xr7, a0, 0
	S32LDD	xr3, a1, 20
	Q8MUL	xr1, xr1, xr14, xr7
	Q8MUL	xr2, xr2, xr14, xr8
	S32LDD	xr4, a2, 12
	S32LDD	xr5, a2, 16
	Q8MUL	xr3, xr3, xr14, xr9
	S32LDD	xr6, a2, 20
	Q8MAC	xr1, xr4, xr15, xr7, AA
	Q8MAC	xr2, xr5, xr15, xr8, AA
	Q8MAC	xr3, xr6, xr15, xr9, AA
	Q16SLR	xr1, xr1, xr7, xr7, 8
	Q16SLR	xr2, xr2, xr8, xr8, 7
	Q16SLL	xr1, xr1, xr7, xr7, 11
	Q16SLL	xr2, xr2, xr8, xr8, 5
	Q16SLR	xr3, xr3, xr9, xr9, 8
	Q16ACC	xr1, xr2, xr3, xr0, AA
	Q16ACC	xr7, xr8, xr9, xr0, AA
	S32STD	xr1, a0, 12
	S32LDD	xr1, a1, 24
	S32LDD	xr2, a1, 28
	S32STD	xr7, a0, 8
	S32LDD	xr3, a1, 32
	Q8MUL	xr1, xr1, xr14, xr7
	Q8MUL	xr2, xr2, xr14, xr8
	S32LDD	xr4, a2, 24
	S32LDD	xr5, a2, 28
	Q8MUL	xr3, xr3, xr14, xr9
	S32LDD	xr6, a2, 32
	Q8MAC	xr1, xr4, xr15, xr7, AA
	Q8MAC	xr2, xr5, xr15, xr8, AA
	Q8MAC	xr3, xr6, xr15, xr9, AA
	Q16SLR	xr1, xr1, xr7, xr7, 8
	Q16SLR	xr2, xr2, xr8, xr8, 7
	Q16SLL	xr1, xr1, xr7, xr7, 11
	Q16SLL	xr2, xr2, xr8, xr8, 5
	Q16SLR	xr3, xr3, xr9, xr9, 8
	Q16ACC	xr1, xr2, xr3, xr0, AA
	Q16ACC	xr7, xr8, xr9, xr0, AA
	S32STD	xr1, a0, 20
	S32LDD	xr1, a1, 36
	S32LDD	xr2, a1, 40
	S32STD	xr7, a0, 16
	S32LDD	xr3, a1, 44
	Q8MUL	xr1, xr1, xr14, xr7
	Q8MUL	xr2, xr2, xr14, xr8
	S32LDD	xr4, a2, 36
	S32LDD	xr5, a2, 40
	Q8MUL	xr3, xr3, xr14, xr9
	S32LDD	xr6, a2, 44
	Q8MAC	xr1, xr4, xr15, xr7, AA
	Q8MAC	xr2, xr5, xr15, xr8, AA
	Q8MAC	xr3, xr6, xr15, xr9, AA
	Q16SLR	xr1, xr1, xr7, xr7, 8
	Q16SLR	xr2, xr2, xr8, xr8, 7
	Q16SLL	xr1, xr1, xr7, xr7, 11
	Q16SLL	xr2, xr2, xr8, xr8, 5
	Q16SLR	xr3, xr3, xr9, xr9, 8
	Q16ACC	xr7, xr8, xr9, xr0, AA
	Q16ACC	xr1, xr2, xr3, xr0, AA
	S32STD	xr7, a0, 24
	S32STD	xr1, a0, 28
	addiu	a1, a1, 48
	addiu	a2, a2, 48
	bnez	a3, 1b
	addiu	a0, a0, 32
	jr	ra
	nop

// inLine0 only. The colors are too large by what was added to their components: 0x0400, 0x0010 and nothing.
3:
	li	t0, 0xFBF0FBF0
	S32I2M	xr15, t0
4:
	bnez	t4, 5f
	addiu	a3, a3, -16
	prepare	0(a0)
5:
	S32LDD	xr2, a1, 4
	S32LDD	xr3, a1, 8
	S32LDD	xr1, a1, 0
	S32SFL	xr6, xr0, xr2, xr7, ptn0
	S32SFL	xr8, xr0, xr3, xr9, ptn0
	S32SFL	xr4, xr1, xr0, xr5, ptn0
	Q16SLL	xr6, xr6, xr7, xr7, 3
	Q16SLR	xr8, xr8, xr9, xr9, 3
	Q16ACC	xr4, xr6, xr8, xr0, AA
	Q16ACC	xr5, xr7, xr9, xr0, AA
	S32LDD	xr2, a1, 16
	Q16ACC	xr4, xr15, xr0, xr5, AA
	S32LDD	xr3, a1, 20
	S32LDD	xr1, a1, 12
	S32STD	xr5, a0, 0
	S32STD	xr4, a0, 4
	S32SFL	xr6, xr0, xr2, xr7, ptn0
	S32SFL	xr8, xr0, xr3, xr9, ptn0
	S32SFL	xr4, xr1, xr0, xr5, ptn0
	Q16SLL	xr6, xr6, xr7, xr7, 3
	Q16SLR	xr8, xr8, xr9, xr9, 3
	Q16ACC	xr4, xr6, xr8, xr0, AA
	Q16ACC	xr5, xr7, xr9, xr0, AA
	S32LDD	xr2, a1, 28
	Q16ACC	xr4, xr15, xr0, xr5, AA
	S32LDD	xr3, a1, 32
	S32LDD	xr1, a1, 24
	S32STD	xr5, a0, 8
	S32STD	xr4, a0, 12
	S32SFL	xr6, xr0, xr2, xr7, ptn0
	S32SFL	xr8, xr0, xr3, xr9, ptn0
	S32SFL	xr4, xr1, xr0, xr5, ptn0
	Q16SLL	xr6, xr6, xr7, xr7, 3
	Q16SLR	xr8, xr8, xr9, xr9, 3
	Q16ACC	xr4, xr6, xr8, xr0, AA
	Q16ACC	xr5, xr7, xr9, xr0, AA
	S32LDD	xr2, a1, 40
	Q16ACC	xr4, xr15, xr0, xr5, AA
	S32LDD	xr3, a1, 44
	S32LDD	xr1, a1, 36
	S32STD	xr5, a0, 16
	S32STD	xr4, a0, 20
	S32SFL	xr6, xr0, xr2, xr7, ptn0
	S32SFL	xr8, xr0, xr3, xr9, ptn0
	S32SFL	xr4, xr1, xr0, xr5, ptn0
	Q16SLL	xr6, xr6, xr7, xr7, 3
	Q16SLR	xr8, xr8, xr9, xr9, 3
	Q16ACC	xr4, xr6, xr8, xr0, AA
	Q16ACC	xr5, xr7, xr9, xr0, AA
	addiu	a1, a1, 48
	Q16ACC	xr4, xr15, xr0, xr5, AA
	S32STD	xr5, a0, 24
	S32STD	xr4, a0, 28
	bnez	a3, 4b
	addiu	a0, a0, 32
	jr	ra
	nop
	end	_display_mxu_mix

/* void _display_mxu_mix_rgb565(uint16_t* outLine, const uint16_t* inLine0, const uint16_t* inLine1, uint32_t inCount,
                                uint32_t inFract, const uint16_t* inNext)
   Same as _display_mxu_mix(), from RGB565 pixels at addresses that are multiples of 4. The line at inNext is read from memory
   meanwhile. See _mxu_blend_rgb565(). */
	function	_display_mxu_mix_rgb565
	lw	t0, 16(sp)
	lw	t5, 20(sp)
	li	t1, 0x01010101
	mul	t2, t0, t1
	li	t3, 0x20202020
	subu	t3, t3, t2
	S32I2M	xr15, t2
	andi	t4, a0, 31
	S32I2M	xr14, t3
	li	t1, 0x00100010
	S32I2M	xr13, t1
	sll	t1, t1, 3
	S32I2M	xr12, t1
1:
	bnez	t4, 2f
	addiu	a3, a3, -16
	prepare	0(a0)
2:
	S32LDD	xr1, a1, 0
	S32LDD	xr2, a1, 4
	S32LDD	xr3, a2, 0
	Q16SLL	xr5, xr1, xr2, xr6, 5
	S32LDD	xr4, a2, 4
	Q16SLR	xr5, xr5, xr6, xr6, 10
	S32SFL	xr0, xr6, xr5, xr5, ptn1
	Q16SLR	xr8, xr1, xr2, xr9, 11
	Q16SLL	xr6, xr3, xr4, xr7, 5
	S32SFL	xr0, xr9, xr8, xr8, ptn1
	Q16SLL	xr11, xr1, xr2, xr1, 3
	Q16SLR	xr6, xr6, xr7, xr7, 10
	Q16SLR	xr9, xr3, xr4, xr10, 11
	S32SFL	xr0, xr1, xr11, xr11, ptn1
	S32SFL	xr0, xr7, xr6, xr6, ptn1
	S32SFL	xr0, xr10, xr9, xr9, ptn1
	Q16SLL	xr1, xr3, xr4, xr2, 3
	Q8MUL	xr7, xr5, xr14, xr5
	Q8MUL	xr10, xr8, xr14, xr8
	S32SFL	xr0, xr2, xr1, xr1, ptn1
	Q8MUL	xr2, xr11, xr14, xr11
	Q8MAC	xr7, xr6, xr15, xr5, AA
	Q8MAC	xr10, xr9, xr15, xr8, AA
	Q8MAC	xr2, xr1, xr15, xr11, AA
	Q16ACC	xr7, xr13, xr0, xr5, AA
	Q16ACC	xr10, xr13, xr0, xr8, AA
	Q16ACC	xr2, xr12, xr0, xr11, AA
	Q16SLR	xr5, xr5, xr7, xr7, 5
	Q16SLR	xr8, xr8, xr10, xr10, 5
	Q16SLL	xr5, xr5, xr7, xr7, 5
	Q16SLL	xr8, xr8, xr10, xr10, 11
	Q16SLR	xr11, xr11, xr2, xr2, 8
	Q16ACC	xr5, xr8, xr11, xr0, AA
	Q16ACC	xr7, xr10, xr2, xr0, AA
	S32LDD	xr1, a1, 8
	S32LDD	xr2, a1, 12
	S32STD	xr5, a0, 0
	Q16SLL	xr5, xr1, xr2, xr6, 5
	S32LDD	xr3, a2, 8
	S32LDD	xr4, a2, 12
	Q16SLR	xr5, xr5, xr6, xr6, 10
	S32STD	xr7, a0, 4
	S32SFL	xr0, xr6, xr5, xr5, ptn1
	Q16SLR	xr8, xr1, xr2, xr9, 11
	Q16SLL	xr6, xr3, xr4, xr7, 5
	S32SFL	xr0, xr9, xr8, xr8, ptn1
	Q16SLL	xr11, xr1, xr2, xr1, 3
	Q16SLR	xr6, xr6, xr7, xr7, 10
	Q16SLR	xr9, xr3, xr4, xr10, 11
	S32SFL	xr0, xr1, xr11, xr11, ptn1
	S32SFL	xr0, xr7, xr6, xr6, ptn1
	S32SFL	xr0, xr10, xr9, xr9, ptn1
	Q16SLL	xr1, xr3, xr4, xr2, 3
	Q8MUL	xr7, xr5, xr14, xr5
	Q8MUL	xr10, xr8, xr14, xr8
	S32SFL	xr0, xr2, xr1, xr1, ptn1
	Q8MUL	xr2, xr11, xr14, xr11
	Q8MAC	xr7, xr6, xr15, xr5, AA
	fetch	0(t5)
	addiu	t5, t5, 32
	Q8MAC	xr10, xr9, xr15, xr8, AA
	Q8MAC	xr2, xr1, xr15, xr11, AA
	Q16ACC	xr7, xr13, xr0, xr5, AA
	Q16ACC	xr10, xr13, xr0, xr8, AA
	Q16ACC	xr2, xr12, xr0, xr11, AA
	Q16SLR	xr5, xr5, xr7, xr7, 5
	Q16SLR	xr8, xr8, xr10, xr10, 5
	Q16SLL	xr5, xr5, xr7, xr7, 5
	Q16SLL	xr8, xr8, xr10, xr10, 11
	Q16SLR	xr11, xr11, xr2, xr2, 8
	Q16ACC	xr5, xr8, xr11, xr0, AA
	Q16ACC	xr7, xr10, xr2, xr0, AA
	S32LDD	xr1, a1, 16
	S32LDD	xr2, a1, 20
	S32STD	xr5, a0, 8
	Q16SLL	xr5, xr1, xr2, xr6, 5
	S32LDD	xr3, a2, 16
	S32LDD	xr4, a2, 20
	Q16SLR	xr5, xr5, xr6, xr6, 10
	S32STD	xr7, a0, 12
	S32SFL	xr0, xr6, xr5, xr5, ptn1
	Q16SLR	xr8, xr1, xr2, xr9, 11
	Q16SLL	xr6, xr3, xr4, xr7, 5
	S32SFL	xr0, xr9, xr8, xr8, ptn1
	Q16SLL	xr11, xr1, xr2, xr1, 3
	Q16SLR	xr6, xr6, xr7, xr7, 10
	Q16SLR	xr9, xr3, xr4, xr10, 11
	S32SFL	xr0, xr1, xr11, xr11, ptn1
	S32SFL	xr0, xr7, xr6, xr6, ptn1
	S32SFL	xr0, xr10, xr9, xr9, ptn1
	Q16SLL	xr1, xr3, xr4, xr2, 3
	Q8MUL	xr7, xr5, xr14, xr5
	Q8MUL	xr10, xr8, xr14, xr8
	S32SFL	xr0, xr2, xr1, xr1, ptn1
	Q8MUL	xr2, xr11, xr14, xr11
	Q8MAC	xr7, xr6, xr15, xr5, AA
	Q8MAC	xr10, xr9, xr15, xr8, AA
	Q8MAC	xr2, xr1, xr15, xr11, AA
	Q16ACC	xr7, xr13, xr0, xr5, AA
	Q16ACC	xr10, xr13, xr0, xr8, AA
	Q16ACC	xr2, xr12, xr0, xr11, AA
	Q16SLR	xr5, xr5, xr7, xr7, 5
	Q16SLR	xr8, xr8, xr10, xr10, 5
	Q16SLL	xr5, xr5, xr7, xr7, 5
	Q16SLL	xr8, xr8, xr10, xr10, 11
	Q16SLR	xr11, xr11, xr2, xr2, 8
	Q16ACC	xr5, xr8, xr11, xr0, AA
	Q16ACC	xr7, xr10, xr2, xr0, AA
	S32LDD	xr1, a1, 24
	S32LDD	xr2, a1, 28
	S32STD	xr5, a0, 16
	Q16SLL	xr5, xr1, xr2, xr6, 5
	S32LDD	xr3, a2, 24
	S32LDD	xr4, a2, 28
	Q16SLR	xr5, xr5, xr6, xr6, 10
	S32STD	xr7, a0, 20
	S32SFL	xr0, xr6, xr5, xr5, ptn1
	Q16SLR	xr8, xr1, xr2, xr9, 11
	Q16SLL	xr6, xr3, xr4, xr7, 5
	S32SFL	xr0, xr9, xr8, xr8, ptn1
	Q16SLL	xr11, xr1, xr2, xr1, 3
	Q16SLR	xr6, xr6, xr7, xr7, 10
	Q16SLR	xr9, xr3, xr4, xr10, 11
	S32SFL	xr0, xr1, xr11, xr11, ptn1
	S32SFL	xr0, xr7, xr6, xr6, ptn1
	S32SFL	xr0, xr10, xr9, xr9, ptn1
	Q16SLL	xr1, xr3, xr4, xr2, 3
	Q8MUL	xr7, xr5, xr14, xr5
	Q8MUL	xr10, xr8, xr14, xr8
	S32SFL	xr0, xr2, xr1, xr1, ptn1
	Q8MUL	xr2, xr11, xr14, xr11
	Q8MAC	xr7, xr6, xr15, xr5, AA
	Q8MAC	xr10, xr9, xr15, xr8, AA
	Q8MAC	xr2, xr1, xr15, xr11, AA
	Q16ACC	xr7, xr13, xr0, xr5, AA
	Q16ACC	xr10, xr13, xr0, xr8, AA
	Q16ACC	xr2, xr12, xr0, xr11, AA
	Q16SLR	xr5, xr5, xr7, xr7, 5
	Q16SLR	xr8, xr8, xr10, xr10, 5
	Q16SLL	xr5, xr5, xr7, xr7, 5
	Q16SLL	xr8, xr8, xr10, xr10, 11
	Q16SLR	xr11, xr11, xr2, xr2, 8
	Q16ACC	xr5, xr8, xr11, xr0, AA
	Q16ACC	xr7, xr10, xr2, xr0, AA
	S32STD	xr5, a0, 24
	S32STD	xr7, a0, 28
	addiu	a1, a1, 32
	addiu	a2, a2, 32
	bnez	a3, 1b
	addiu	a0, a0, 32
	jr	ra
	nop
	end	_display_mxu_mix_rgb565

/* void _display_mxu_double(uint16_t* outLine, const uint8_t* inSrc, uint32_t inLines, const uint8_t* inNext,
                            const uint32_t* inColors)
   Each pixel of an image of 8 bits makes two. outLine is a multiple of 32, and inLines a number of lines of the cache. inColors
   comes from _mxu_convert_colors(): a word has the same color twice. */
	function	_display_mxu_double
	lw	t0, 16(sp)
1:
	lbu	t1, 0(a1)
	lbu	t2, 1(a1)
	lbu	t3, 2(a1)
	lbu	t4, 3(a1)
	lbu	t5, 4(a1)
	lbu	t6, 5(a1)
	lbu	t7, 6(a1)
	lbu	v0, 7(a1)
	S32LDDV	xr1, t0, t1, 2
	S32LDDV	xr2, t0, t2, 2
	S32LDDV	xr3, t0, t3, 2
	S32LDDV	xr4, t0, t4, 2
	S32LDDV	xr5, t0, t5, 2
	S32LDDV	xr6, t0, t6, 2
	S32LDDV	xr7, t0, t7, 2
	S32LDDV	xr8, t0, v0, 2
	prepare	0(a0)
	fetch	0(a3)
	addiu	a3, a3, 8
	S32STD	xr1, a0, 0
	S32STD	xr2, a0, 4
	S32STD	xr3, a0, 8
	S32STD	xr4, a0, 12
	S32STD	xr5, a0, 16
	S32STD	xr6, a0, 20
	S32STD	xr7, a0, 24
	S32STD	xr8, a0, 28
	addiu	a2, a2, -1
	addiu	a1, a1, 8
	bnez	a2, 1b
	addiu	a0, a0, 32
	jr	ra
	nop
	end	_display_mxu_double

/* void _display_mxu_widen(uint16_t* outLine, const uint8_t* inSrc, const uint8_t* inNext, const uint32_t* inColors)
   256 pixels of 8 bits make 320, as scale_256_nearest() does: a b c d makes a b b c d. outLine is a multiple of 32. */
	function	_display_mxu_widen
	addiu	t0, a0, 640
1:
	lbu	t1, 0(a1)
	lbu	t2, 1(a1)
	lbu	t3, 2(a1)
	lbu	t4, 3(a1)
	lbu	t5, 4(a1)
	lbu	t7, 6(a1)
	lbu	v0, 7(a1)
	lbu	t6, 5(a1)
	S32LDDV	xr1, a3, t1, 2
	S32LDDV	xr2, a3, t2, 2
	S32LDDV	xr3, a3, t3, 2
	S32LDDV	xr4, a3, t4, 2
	S32LDDV	xr5, a3, t5, 2
	S32LDDV	xr7, a3, t7, 2
	S32LDDV	xr8, a3, v0, 2
	lbu	t1, 8(a1)
	lbu	t2, 9(a1)
	S32LDDV	xr6, a3, t6, 2
	lbu	t3, 10(a1)
	lbu	t4, 11(a1)
	lbu	t5, 12(a1)
	lbu	t7, 14(a1)
	lbu	v0, 15(a1)
	lbu	t6, 13(a1)
	S32SFL	xr1, xr2, xr1, xr0, ptn3
	prepare	0(a0)
	fetch	0(a2)
	S32STD	xr1, a0, 0
	S32LDDV	xr9, a3, t1, 2
	S32LDDV	xr10, a3, t2, 2
	S32LDDV	xr11, a3, t3, 2
	S32LDDV	xr12, a3, t4, 2
	S32LDDV	xr13, a3, t5, 2
	S32LDDV	xr15, a3, t7, 2
	S32LDDV	xr1, a3, v0, 2
	lbu	t1, 16(a1)
	lbu	t2, 17(a1)
	S32LDDV	xr14, a3, t6, 2
	lbu	t3, 18(a1)
	lbu	t4, 19(a1)
	lbu	t5, 20(a1)
	lbu	t7, 22(a1)
	lbu	v0, 23(a1)
	S32SFL	xr2, xr3, xr2, xr0, ptn3
	lbu	t6, 21(a1)
	S32SFL	xr4, xr5, xr4, xr0, ptn3
	S32STD	xr2, a0, 4
	S32SFL	xr9, xr10, xr9, xr0, ptn3
	S32SFL	xr7, xr8, xr7, xr0, ptn3
	S32STD	xr4, a0, 8
	S32STD	xr6, a0, 12
	S32STD	xr9, a0, 20
	S32LDDV	xr2, a3, t1, 2
	S32LDDV	xr3, a3, t2, 2
	S32STD	xr7, a0, 16
	S32LDDV	xr4, a3, t3, 2
	S32LDDV	xr5, a3, t4, 2
	S32LDDV	xr6, a3, t5, 2
	S32LDDV	xr8, a3, t7, 2
	S32LDDV	xr9, a3, v0, 2
	lbu	t1, 24(a1)
	lbu	t2, 25(a1)
	S32LDDV	xr7, a3, t6, 2
	lbu	t3, 26(a1)
	lbu	t4, 27(a1)
	lbu	t5, 28(a1)
	lbu	t7, 30(a1)
	lbu	v0, 31(a1)
	S32SFL	xr10, xr11, xr10, xr0, ptn3
	lbu	t6, 29(a1)
	S32SFL	xr12, xr13, xr12, xr0, ptn3
	S32STD	xr10, a0, 24
	S32SFL	xr2, xr3, xr2, xr0, ptn3
	S32SFL	xr15, xr1, xr15, xr0, ptn3
	S32STD	xr12, a0, 28
	prepare	32(a0)
	S32STD	xr14, a0, 32
	S32STD	xr2, a0, 40
	S32LDDV	xr10, a3, t1, 2
	S32LDDV	xr11, a3, t2, 2
	S32STD	xr15, a0, 36
	S32LDDV	xr12, a3, t3, 2
	S32LDDV	xr13, a3, t4, 2
	S32LDDV	xr14, a3, t5, 2
	S32LDDV	xr1, a3, t7, 2
	S32LDDV	xr2, a3, v0, 2
	lbu	t1, 32(a1)
	lbu	t2, 33(a1)
	S32LDDV	xr15, a3, t6, 2
	lbu	t3, 34(a1)
	lbu	t4, 35(a1)
	lbu	t5, 36(a1)
	lbu	t7, 38(a1)
	lbu	v0, 39(a1)
	S32SFL	xr3, xr4, xr3, xr0, ptn3
	lbu	t6, 37(a1)
	S32SFL	xr5, xr6, xr5, xr0, ptn3
	S32STD	xr3, a0, 44
	S32SFL	xr10, xr11, xr10, xr0, ptn3
	S32SFL	xr8, xr9, xr8, xr0, ptn3
	S32STD	xr5, a0, 48
	S32STD	xr7, a0, 52
	S32STD	xr10, a0, 60
	S32LDDV	xr3, a3, t1, 2
	S32LDDV	xr4, a3, t2, 2
	S32STD	xr8, a0, 56
	S32LDDV	xr5, a3, t3, 2
	S32LDDV	xr6, a3, t4, 2
	S32LDDV	xr7, a3, t5, 2
	S32LDDV	xr9, a3, t7, 2
	S32LDDV	xr10, a3, v0, 2
	lbu	t1, 40(a1)
	lbu	t2, 41(a1)
	S32LDDV	xr8, a3, t6, 2
	lbu	t3, 42(a1)
	lbu	t4, 43(a1)
	lbu	t5, 44(a1)
	lbu	t7, 46(a1)
	lbu	v0, 47(a1)
	S32SFL	xr11, xr12, xr11, xr0, ptn3
	lbu	t6, 45(a1)
	S32SFL	xr13, xr14, xr13, xr0, ptn3
	prepare	64(a0)
	fetch	32(a2)
	addiu	a2, a2, 64
	S32STD	xr11, a0, 64
	S32SFL	xr3, xr4, xr3, xr0, ptn3
	S32SFL	xr1, xr2, xr1, xr0, ptn3
	S32STD	xr13, a0, 68
	S32STD	xr15, a0, 72
	S32STD	xr3, a0, 80
	S32LDDV	xr11, a3, t1, 2
	S32LDDV	xr12, a3, t2, 2
	S32STD	xr1, a0, 76
	S32LDDV	xr13, a3, t3, 2
	S32LDDV	xr14, a3, t4, 2
	S32LDDV	xr15, a3, t5, 2
	S32LDDV	xr2, a3, t7, 2
	S32LDDV	xr3, a3, v0, 2
	lbu	t1, 48(a1)
	lbu	t2, 49(a1)
	S32LDDV	xr1, a3, t6, 2
	lbu	t3, 50(a1)
	lbu	t4, 51(a1)
	lbu	t5, 52(a1)
	lbu	t7, 54(a1)
	lbu	v0, 55(a1)
	S32SFL	xr4, xr5, xr4, xr0, ptn3
	lbu	t6, 53(a1)
	S32SFL	xr6, xr7, xr6, xr0, ptn3
	S32STD	xr4, a0, 84
	S32SFL	xr11, xr12, xr11, xr0, ptn3
	S32SFL	xr9, xr10, xr9, xr0, ptn3
	S32STD	xr6, a0, 88
	S32STD	xr8, a0, 92
	prepare	96(a0)
	S32STD	xr11, a0, 100
	S32LDDV	xr4, a3, t1, 2
	S32LDDV	xr5, a3, t2, 2
	S32STD	xr9, a0, 96
	S32LDDV	xr6, a3, t3, 2
	S32LDDV	xr7, a3, t4, 2
	S32LDDV	xr8, a3, t5, 2
	S32LDDV	xr10, a3, t7, 2
	S32LDDV	xr11, a3, v0, 2
	lbu	t1, 56(a1)
	lbu	t2, 57(a1)
	S32LDDV	xr9, a3, t6, 2
	lbu	t3, 58(a1)
	lbu	t4, 59(a1)
	lbu	t5, 60(a1)
	lbu	t7, 62(a1)
	lbu	v0, 63(a1)
	S32SFL	xr12, xr13, xr12, xr0, ptn3
	lbu	t6, 61(a1)
	S32SFL	xr14, xr15, xr14, xr0, ptn3
	S32STD	xr12, a0, 104
	S32SFL	xr4, xr5, xr4, xr0, ptn3
	S32SFL	xr2, xr3, xr2, xr0, ptn3
	S32STD	xr14, a0, 108
	S32STD	xr1, a0, 112
	S32STD	xr4, a0, 120
	S32LDDV	xr12, a3, t1, 2
	S32LDDV	xr13, a3, t2, 2
	S32STD	xr2, a0, 116
	S32LDDV	xr14, a3, t3, 2
	S32LDDV	xr15, a3, t4, 2
	S32LDDV	xr1, a3, t5, 2
	S32LDDV	xr3, a3, t7, 2
	S32LDDV	xr4, a3, v0, 2
	S32LDDV	xr2, a3, t6, 2
	S32SFL	xr12, xr13, xr12, xr0, ptn3
	S32SFL	xr5, xr6, xr5, xr0, ptn3
	S32SFL	xr7, xr8, xr7, xr0, ptn3
	S32SFL	xr10, xr11, xr10, xr0, ptn3
	S32SFL	xr13, xr14, xr13, xr0, ptn3
	S32SFL	xr15, xr1, xr15, xr0, ptn3
	S32SFL	xr3, xr4, xr3, xr0, ptn3
	S32STD	xr5, a0, 124
	prepare	128(a0)
	S32STD	xr7, a0, 128
	S32STD	xr9, a0, 132
	S32STD	xr10, a0, 136
	S32STD	xr12, a0, 140
	S32STD	xr13, a0, 144
	S32STD	xr15, a0, 148
	S32STD	xr2, a0, 152
	S32STD	xr3, a0, 156
	addiu	a0, a0, 160
	bne	a0, t0, 1b
	addiu	a1, a1, 64
	jr	ra
	nop
	end	_display_mxu_widen

/* void _display_mxu_rotate(uint16_t* outDest, int32_t inDestPitch, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inTiles,
                            uint16_t* inDestNext, const uint16_t* inSrcNext)
   16 lines of RGB565 pixels, inSrcPitch bytes from each other, make 16 columns of the screen, whose lines are inDestPitch bytes from
   each other: outDest is the start of a line of the cache, and inSrc a multiple of 4. This is done by tiles of 16 pixels by 16.
   Two pixels of two lines are read at once, then written as two pixels of two other lines. Meanwhile, the cache gets ready for the
   next tile. After the last one, it is at inDestNext and inSrcNext, or there is none if they are NULL: what is asked for is then what
   the cache already has. A line of the destination that has pixels must not be reserved again, which makes it black if something
   else, such as an interrupt, has taken its place in the cache meanwhile: without inDestNext, a line of the stack is, 16 times. */
	function	_display_mxu_rotate
	lw	t3, 16(sp)
	addiu	sp, sp, -64
	addiu	t6, sp, 31
	srl	t6, t6, 5
	sll	t6, t6, 5				// this line,
	move	v1, a1					// and the distance between the ones to reserve
	sll	v0, a1, 4
1:
	addiu	t3, t3, -1
	addu	t8, a0, v0
	bnez	t3, 2f
	addiu	t9, a2, 32
	lw	t8, 64 + 20(sp)				// the last tile
	lw	t9, 64 + 24(sp)
	movz	v1, zero, t8
	movz	t8, t6, t8
	movz	t9, a2, t9
2:
	addiu	t4, a2, -4				// a line before the first word to read,
	subu	t5, a0, a1				// and the line of the screen before the first one
	li	t7, 8
3:
	prepare	0(t8)
	move	t0, t4
	addu	t1, t4, a3
	move	t2, t5
	S32LDI	xr1, t0, 4
	S32LDI	xr2, t1, 4
	S32LDI	xr3, t0, 4
	S32LDI	xr4, t1, 4
	S32SFL	xr5, xr2, xr1, xr6, ptn3
	fetch	0(t9)
	S32SDIV	xr6, t2, a1, 0
	S32SFL	xr7, xr4, xr3, xr8, ptn3
	S32SDIV	xr5, t2, a1, 0
	S32LDI	xr1, t0, 4
	S32LDI	xr2, t1, 4
	S32SDIV	xr8, t2, a1, 0
	S32SDIV	xr7, t2, a1, 0
	S32LDI	xr3, t0, 4
	S32LDI	xr4, t1, 4
	S32SFL	xr5, xr2, xr1, xr6, ptn3
	addu	t8, t8, v1
	S32SDIV	xr6, t2, a1, 0
	S32SFL	xr7, xr4, xr3, xr8, ptn3
	S32SDIV	xr5, t2, a1, 0
	prepare	0(t8)
	S32SDIV	xr8, t2, a1, 0
	S32SDIV	xr7, t2, a1, 0
	S32LDI	xr1, t0, 4
	S32LDI	xr2, t1, 4
	S32LDI	xr3, t0, 4
	S32LDI	xr4, t1, 4
	S32SFL	xr5, xr2, xr1, xr6, ptn3
	addu	t9, t9, a3
	S32SDIV	xr6, t2, a1, 0
	S32SFL	xr7, xr4, xr3, xr8, ptn3
	fetch	0(t9)
	S32SDIV	xr5, t2, a1, 0
	S32LDI	xr1, t0, 4
	S32LDI	xr2, t1, 4
	S32SDIV	xr8, t2, a1, 0
	S32SDIV	xr7, t2, a1, 0
	S32LDI	xr3, t0, 4
	S32LDI	xr4, t1, 4
	S32SFL	xr5, xr2, xr1, xr6, ptn3
	addu	t8, t8, v1
	S32SDIV	xr6, t2, a1, 0
	S32SFL	xr7, xr4, xr3, xr8, ptn3
	S32SDIV	xr5, t2, a1, 0
	addu	t9, t9, a3
	S32SDIV	xr8, t2, a1, 0
	addu	t4, t4, a3
	S32SDIV	xr7, t2, a1, 0
	addu	t4, t4, a3
	addiu	t7, t7, -1
	bnez	t7, 3b
	addiu	t5, t5, 4
	addiu	a2, a2, 32
	bnez	t3, 1b
	addu	a0, a0, v0
	jr	ra
	addiu	sp, sp, 64
	end	_display_mxu_rotate

/* void _display_mxu_rotate_clut8(uint16_t* outDest, int32_t inDestPitch, const uint8_t* inSrc, int32_t inSrcPitch, uint32_t inTiles,
                                  uint16_t* inDestNext, const uint8_t* inSrcNext, const uint32_t* inColors)
   Same thing from an image of 8 bits, at any address. inColors comes from _mxu_convert_colors(). A line of the cache has the pixels
   of two tiles: each tile asks for half of the ones of the next two tiles. */
	.macro	rotate_4 offset
	lbu	t0, \offset(t4)
	lbu	t1, \offset(s0)
	lbu	t2, \offset + 1(t4)
	lbu	t3, \offset + 1(s0)
	lbu	t6, \offset + 2(t4)
	lbu	v0, \offset + 2(s0)
	lbu	v1, \offset + 3(t4)
	lbu	s1, \offset + 3(s0)
	S32LDDV	xr1, s2, t0, 2
	S32LDDV	xr2, s2, t1, 2
	S32LDDV	xr3, s2, t2, 2
	S32LDDV	xr4, s2, t3, 2
	S32LDDV	xr5, s2, t6, 2
	S32SFL	xr1, xr2, xr1, xr0, ptn3
	S32LDDV	xr6, s2, v0, 2
	S32SFL	xr3, xr4, xr3, xr0, ptn3
	S32LDDV	xr7, s2, v1, 2
	S32LDDV	xr8, s2, s1, 2
	S32SDIV	xr1, s3, a1, 0
	S32SFL	xr5, xr6, xr5, xr0, ptn3
	S32SDIV	xr3, s3, a1, 0
	S32SFL	xr7, xr8, xr7, xr0, ptn3
	S32SDIV	xr5, s3, a1, 0
	S32SDIV	xr7, s3, a1, 0
	.endm

	function	_display_mxu_rotate_clut8
	addiu	sp, sp, -88
	sw	s0, 64(sp)
	sw	s1, 68(sp)
	sw	s2, 72(sp)
	sw	s3, 76(sp)
	sw	s4, 80(sp)
	sw	s5, 84(sp)
	lw	s4, 88 + 16(sp)
	lw	s2, 88 + 28(sp)
	move	s5, a1					// distance between the lines to reserve
1:
	sll	t2, a1, 4
	lw	t0, 88 + 20(sp)
	lw	t1, 88 + 24(sp)
	addiu	s4, s4, -1
	addu	t8, a0, t2
	addiu	t6, sp, 31
	srl	t6, t6, 5
	sll	t6, t6, 5
	or	t2, s4, t0
	movz	s5, zero, t2
	movz	t0, t6, t0
	movz	t8, t0, s4
	movz	t1, a2, t1
	andi	t3, s4, 1				// 0 for one tile out of two, the last one included
	addiu	t9, a2, 32
	srl	t6, s4, 1
	movz	t9, t1, t6
	sll	t2, a3, 3
	addu	t2, t9, t2
	movz	t9, t2, t3
	move	t4, a2
	subu	t5, a0, a1
	li	t7, 8
2:
	prepare	0(t8)
	addu	s0, t4, a3
	move	s3, t5
	rotate_4	0
	addu	t8, t8, s5
	fetch	0(t9)
	rotate_4	4
	addu	t9, t9, a3
	rotate_4	8
	prepare	0(t8)
	addu	t8, t8, s5
	rotate_4	12
	addu	t4, s0, a3
	addiu	t7, t7, -1
	bnez	t7, 2b
	addiu	t5, t5, 4
	sll	t0, a1, 4
	addiu	a2, a2, 16
	bnez	s4, 1b
	addu	a0, a0, t0
	lw	s0, 64(sp)
	lw	s1, 68(sp)
	lw	s2, 72(sp)
	lw	s3, 76(sp)
	lw	s4, 80(sp)
	lw	s5, 84(sp)
	jr	ra
	addiu	sp, sp, 88
	end	_display_mxu_rotate_clut8

#endif
