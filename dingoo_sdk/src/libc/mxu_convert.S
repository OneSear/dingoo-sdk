/*
 * Conversions of pixels to RGB565, for the MXU of the JZ4740: see dingoo/mxu.h, which describes these functions and has the
 * macros. Their callers have other code for the processors and the firmwares without MXU.
 *
 * Each loop makes 16 pixels, which are a line of the cache. This line is reserved first: the line whose place it takes has to be
 * written to memory, and the processor would wait if something else was being read. What is read in advance is asked for later,
 * each line far from the other one, for the same reason.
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

/* void _mxu_convert_colors(uint32_t* outColors, const uint16_t* inPalette) */
	function	_mxu_convert_colors
	addiu	a2, a0, 1024
1:
	prepare	0(a0)
	S32LDD	xr1, a1, 0
	S32LDD	xr2, a1, 4
	S32LDD	xr3, a1, 8
	S32LDD	xr4, a1, 12
	S32SFL	xr1, xr1, xr1, xr5, ptn3
	S32SFL	xr2, xr2, xr2, xr6, ptn3
	S32SFL	xr3, xr3, xr3, xr7, ptn3
	S32SFL	xr4, xr4, xr4, xr8, ptn3
	S32STD	xr5, a0, 0
	S32STD	xr1, a0, 4
	S32STD	xr6, a0, 8
	S32STD	xr2, a0, 12
	S32STD	xr7, a0, 16
	S32STD	xr3, a0, 20
	S32STD	xr8, a0, 24
	S32STD	xr4, a0, 28
	addiu	a0, a0, 32
	bne	a0, a2, 1b
	addiu	a1, a1, 16
	jr	ra
	nop
	end	_mxu_convert_colors

/* void _mxu_convert_clut8(uint16_t* outDest, const void* inSrc, uint32_t inBlocks, int32_t inNext, const uint32_t* inColors)
   S32LDDV finds a color with its number: no need to compute an address. */
	function	_mxu_convert_clut8
	lw	t0, 16(sp)
	addu	a3, a3, a1				// what is read in advance
1:
	prepare	0(a0)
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
	lbu	t1, 8(a1)
	lbu	t2, 9(a1)
	lbu	t3, 10(a1)
	lbu	t4, 11(a1)
	lbu	t5, 12(a1)
	lbu	t6, 13(a1)
	lbu	t7, 14(a1)
	lbu	v0, 15(a1)
	fetch	0(a3)
	addiu	a3, a3, 16
	S32SFL	xr0, xr2, xr1, xr1, ptn3
	S32STD	xr1, a0, 0
	S32LDDV	xr9, t0, t1, 2
	S32LDDV	xr10, t0, t2, 2
	S32LDDV	xr11, t0, t3, 2
	S32LDDV	xr12, t0, t4, 2
	S32LDDV	xr13, t0, t5, 2
	S32LDDV	xr14, t0, t6, 2
	S32LDDV	xr1, t0, t7, 2
	S32LDDV	xr2, t0, v0, 2
	S32SFL	xr0, xr4, xr3, xr3, ptn3
	S32SFL	xr0, xr6, xr5, xr5, ptn3
	S32SFL	xr0, xr8, xr7, xr7, ptn3
	S32SFL	xr0, xr10, xr9, xr9, ptn3
	S32SFL	xr0, xr12, xr11, xr11, ptn3
	S32SFL	xr0, xr14, xr13, xr13, ptn3
	S32SFL	xr0, xr2, xr1, xr1, ptn3
	S32STD	xr3, a0, 4
	S32STD	xr5, a0, 8
	S32STD	xr7, a0, 12
	S32STD	xr9, a0, 16
	S32STD	xr11, a0, 20
	S32STD	xr13, a0, 24
	S32STD	xr1, a0, 28
	addiu	a2, a2, -1
	addiu	a1, a1, 16
	bnez	a2, 1b
	addiu	a0, a0, 32
	jr	ra
	nop
	end	_mxu_convert_clut8

/* void _mxu_convert_rgb24(uint16_t* outDest, const void* inSrc, uint32_t inBlocks, int32_t inNext)
   void _mxu_convert_bgr24(uint16_t* outDest, const void* inSrc, uint32_t inBlocks, int32_t inNext)
   void _mxu_convert_rgb32(uint16_t* outDest, const void* inSrc, uint32_t inBlocks, int32_t inNext)
   void _mxu_convert_bgr32(uint16_t* outDest, const void* inSrc, uint32_t inBlocks, int32_t inNext)
   The high halves of two pixels are gathered in a register, and the low ones in another: green is always in the high byte of
   the low half, red and blue are in the low bytes. Four pixels of 24 bits are first taken out of three words. */
	function	_mxu_convert_rgb24
	li	t0, 1
	li	t1, 2
	addu	a3, a3, a1				// what is read in advance
1:
	prepare	0(a0)
	S32LDD	xr5, a1, 4
	S32LDD	xr4, a1, 8
	S32LDD	xr13, a1, 16
	S32LDD	xr12, a1, 20
	S32LDD	xr1, a1, 0
	S32LDD	xr9, a1, 12
	S32ALN	xr3, xr4, xr5, t1
	S32ALN	xr11, xr12, xr13, t1
	S32ALN	xr2, xr5, xr1, t0
	D32SLR	xr4, xr4, xr0, xr0, 8
	S32ALN	xr10, xr13, xr9, t0
	D32SLR	xr12, xr12, xr0, xr0, 8
	S32SFL	xr2, xr2, xr1, xr1, ptn3
	S32SFL	xr4, xr4, xr3, xr3, ptn3
	S32SFL	xr10, xr10, xr9, xr9, ptn3
	S32SFL	xr12, xr12, xr11, xr11, ptn3
	Q16SLR	xr5, xr1, xr3, xr6, 10
	Q16SLR	xr13, xr9, xr11, xr14, 10
	Q16SLL	xr2, xr2, xr4, xr4, 8
	Q16SLR	xr1, xr1, xr3, xr3, 3
	Q16SLL	xr10, xr10, xr12, xr12, 8
	fetch	0(a3)
	Q16SLR	xr9, xr9, xr11, xr11, 3
	Q16SLL	xr5, xr5, xr6, xr6, 5
	Q16SLR	xr2, xr2, xr4, xr4, 11
	Q16SLL	xr1, xr1, xr3, xr3, 11
	Q16SLL	xr13, xr13, xr14, xr14, 5
	Q16SLR	xr10, xr10, xr12, xr12, 11
	Q16SLL	xr9, xr9, xr11, xr11, 11
	Q16ACC	xr5, xr1, xr2, xr0, AA
	Q16ACC	xr13, xr9, xr10, xr0, AA
	Q16ACC	xr6, xr3, xr4, xr0, AA
	S32STD	xr5, a0, 0
	Q16ACC	xr14, xr11, xr12, xr0, AA
	S32STD	xr13, a0, 8
	S32LDD	xr5, a1, 28
	S32LDD	xr4, a1, 32
	S32LDD	xr13, a1, 40
	S32LDD	xr12, a1, 44
	S32LDD	xr1, a1, 24
	S32LDD	xr9, a1, 36
	S32ALN	xr3, xr4, xr5, t1
	S32ALN	xr11, xr12, xr13, t1
	S32ALN	xr2, xr5, xr1, t0
	D32SLR	xr4, xr4, xr0, xr0, 8
	S32ALN	xr10, xr13, xr9, t0
	D32SLR	xr12, xr12, xr0, xr0, 8
	S32STD	xr6, a0, 4
	S32STD	xr14, a0, 12
	S32SFL	xr2, xr2, xr1, xr1, ptn3
	S32SFL	xr4, xr4, xr3, xr3, ptn3
	S32SFL	xr10, xr10, xr9, xr9, ptn3
	S32SFL	xr12, xr12, xr11, xr11, ptn3
	Q16SLR	xr5, xr1, xr3, xr6, 10
	Q16SLR	xr13, xr9, xr11, xr14, 10
	Q16SLL	xr2, xr2, xr4, xr4, 8
	Q16SLR	xr1, xr1, xr3, xr3, 3
	Q16SLL	xr10, xr10, xr12, xr12, 8
	Q16SLR	xr9, xr9, xr11, xr11, 3
	fetch	32(a3)
	addiu	a3, a3, 48
	Q16SLL	xr5, xr5, xr6, xr6, 5
	Q16SLR	xr2, xr2, xr4, xr4, 11
	Q16SLL	xr1, xr1, xr3, xr3, 11
	Q16SLL	xr13, xr13, xr14, xr14, 5
	Q16SLR	xr10, xr10, xr12, xr12, 11
	Q16SLL	xr9, xr9, xr11, xr11, 11
	Q16ACC	xr5, xr1, xr2, xr0, AA
	Q16ACC	xr6, xr3, xr4, xr0, AA
	Q16ACC	xr13, xr9, xr10, xr0, AA
	Q16ACC	xr14, xr11, xr12, xr0, AA
	S32STD	xr5, a0, 16
	S32STD	xr6, a0, 20
	S32STD	xr13, a0, 24
	S32STD	xr14, a0, 28
	addiu	a2, a2, -1
	addiu	a1, a1, 48
	bnez	a2, 1b
	addiu	a0, a0, 32
	jr	ra
	nop
	end	_mxu_convert_rgb24

	function	_mxu_convert_bgr24
	li	t0, 1
	li	t1, 2
	addu	a3, a3, a1				// what is read in advance
1:
	prepare	0(a0)
	S32LDD	xr5, a1, 4
	S32LDD	xr4, a1, 8
	S32LDD	xr13, a1, 16
	S32LDD	xr12, a1, 20
	S32LDD	xr1, a1, 0
	S32LDD	xr9, a1, 12
	S32ALN	xr3, xr4, xr5, t1
	S32ALN	xr11, xr12, xr13, t1
	S32ALN	xr2, xr5, xr1, t0
	D32SLR	xr4, xr4, xr0, xr0, 8
	S32ALN	xr10, xr13, xr9, t0
	D32SLR	xr12, xr12, xr0, xr0, 8
	S32SFL	xr2, xr2, xr1, xr1, ptn3
	S32SFL	xr4, xr4, xr3, xr3, ptn3
	S32SFL	xr10, xr10, xr9, xr9, ptn3
	S32SFL	xr12, xr12, xr11, xr11, ptn3
	Q16SLR	xr5, xr1, xr3, xr6, 10
	Q16SLR	xr13, xr9, xr11, xr14, 10
	Q16SLL	xr1, xr1, xr3, xr3, 8
	Q16SLR	xr2, xr2, xr4, xr4, 3
	Q16SLL	xr9, xr9, xr11, xr11, 8
	fetch	0(a3)
	Q16SLR	xr10, xr10, xr12, xr12, 3
	Q16SLL	xr5, xr5, xr6, xr6, 5
	Q16SLR	xr1, xr1, xr3, xr3, 11
	Q16SLL	xr2, xr2, xr4, xr4, 11
	Q16SLL	xr13, xr13, xr14, xr14, 5
	Q16SLR	xr9, xr9, xr11, xr11, 11
	Q16SLL	xr10, xr10, xr12, xr12, 11
	Q16ACC	xr5, xr1, xr2, xr0, AA
	Q16ACC	xr13, xr9, xr10, xr0, AA
	Q16ACC	xr6, xr3, xr4, xr0, AA
	S32STD	xr5, a0, 0
	Q16ACC	xr14, xr11, xr12, xr0, AA
	S32STD	xr13, a0, 8
	S32LDD	xr5, a1, 28
	S32LDD	xr4, a1, 32
	S32LDD	xr13, a1, 40
	S32LDD	xr12, a1, 44
	S32LDD	xr1, a1, 24
	S32LDD	xr9, a1, 36
	S32ALN	xr3, xr4, xr5, t1
	S32ALN	xr11, xr12, xr13, t1
	S32ALN	xr2, xr5, xr1, t0
	D32SLR	xr4, xr4, xr0, xr0, 8
	S32ALN	xr10, xr13, xr9, t0
	D32SLR	xr12, xr12, xr0, xr0, 8
	S32STD	xr6, a0, 4
	S32STD	xr14, a0, 12
	S32SFL	xr2, xr2, xr1, xr1, ptn3
	S32SFL	xr4, xr4, xr3, xr3, ptn3
	S32SFL	xr10, xr10, xr9, xr9, ptn3
	S32SFL	xr12, xr12, xr11, xr11, ptn3
	Q16SLR	xr5, xr1, xr3, xr6, 10
	Q16SLR	xr13, xr9, xr11, xr14, 10
	Q16SLL	xr1, xr1, xr3, xr3, 8
	Q16SLR	xr2, xr2, xr4, xr4, 3
	Q16SLL	xr9, xr9, xr11, xr11, 8
	Q16SLR	xr10, xr10, xr12, xr12, 3
	fetch	32(a3)
	addiu	a3, a3, 48
	Q16SLL	xr5, xr5, xr6, xr6, 5
	Q16SLR	xr1, xr1, xr3, xr3, 11
	Q16SLL	xr2, xr2, xr4, xr4, 11
	Q16SLL	xr13, xr13, xr14, xr14, 5
	Q16SLR	xr9, xr9, xr11, xr11, 11
	Q16SLL	xr10, xr10, xr12, xr12, 11
	Q16ACC	xr5, xr1, xr2, xr0, AA
	Q16ACC	xr6, xr3, xr4, xr0, AA
	Q16ACC	xr13, xr9, xr10, xr0, AA
	Q16ACC	xr14, xr11, xr12, xr0, AA
	S32STD	xr5, a0, 16
	S32STD	xr6, a0, 20
	S32STD	xr13, a0, 24
	S32STD	xr14, a0, 28
	addiu	a2, a2, -1
	addiu	a1, a1, 48
	bnez	a2, 1b
	addiu	a0, a0, 32
	jr	ra
	nop
	end	_mxu_convert_bgr24

	function	_mxu_convert_rgb32
	addu	a3, a3, a1				// what is read in advance
1:
	prepare	0(a0)
	S32LDD	xr1, a1, 0
	S32LDD	xr2, a1, 4
	S32LDD	xr3, a1, 8
	S32LDD	xr4, a1, 12
	S32LDD	xr9, a1, 16
	S32LDD	xr10, a1, 20
	S32LDD	xr11, a1, 24
	S32LDD	xr12, a1, 28
	S32SFL	xr2, xr2, xr1, xr1, ptn3
	S32SFL	xr4, xr4, xr3, xr3, ptn3
	S32SFL	xr10, xr10, xr9, xr9, ptn3
	S32SFL	xr12, xr12, xr11, xr11, ptn3
	Q16SLR	xr5, xr1, xr3, xr6, 10
	Q16SLR	xr13, xr9, xr11, xr14, 10
	Q16SLL	xr2, xr2, xr4, xr4, 8
	Q16SLR	xr1, xr1, xr3, xr3, 3
	Q16SLL	xr10, xr10, xr12, xr12, 8
	Q16SLR	xr9, xr9, xr11, xr11, 3
	Q16SLL	xr5, xr5, xr6, xr6, 5
	fetch	0(a3)
	Q16SLR	xr2, xr2, xr4, xr4, 11
	Q16SLL	xr1, xr1, xr3, xr3, 11
	Q16SLL	xr13, xr13, xr14, xr14, 5
	Q16SLR	xr10, xr10, xr12, xr12, 11
	Q16SLL	xr9, xr9, xr11, xr11, 11
	Q16ACC	xr5, xr1, xr2, xr0, AA
	Q16ACC	xr6, xr3, xr4, xr0, AA
	Q16ACC	xr13, xr9, xr10, xr0, AA
	Q16ACC	xr14, xr11, xr12, xr0, AA
	S32LDD	xr1, a1, 32
	S32LDD	xr2, a1, 36
	S32LDD	xr3, a1, 40
	S32LDD	xr4, a1, 44
	S32LDD	xr9, a1, 48
	S32LDD	xr10, a1, 52
	S32LDD	xr11, a1, 56
	S32LDD	xr12, a1, 60
	S32STD	xr5, a0, 0
	S32STD	xr6, a0, 4
	S32STD	xr13, a0, 8
	S32STD	xr14, a0, 12
	S32SFL	xr2, xr2, xr1, xr1, ptn3
	S32SFL	xr4, xr4, xr3, xr3, ptn3
	S32SFL	xr10, xr10, xr9, xr9, ptn3
	S32SFL	xr12, xr12, xr11, xr11, ptn3
	Q16SLR	xr5, xr1, xr3, xr6, 10
	Q16SLR	xr13, xr9, xr11, xr14, 10
	Q16SLL	xr2, xr2, xr4, xr4, 8
	Q16SLR	xr1, xr1, xr3, xr3, 3
	Q16SLL	xr10, xr10, xr12, xr12, 8
	Q16SLR	xr9, xr9, xr11, xr11, 3
	Q16SLL	xr5, xr5, xr6, xr6, 5
	Q16SLR	xr2, xr2, xr4, xr4, 11
	fetch	32(a3)
	addiu	a3, a3, 64
	Q16SLL	xr1, xr1, xr3, xr3, 11
	Q16SLL	xr13, xr13, xr14, xr14, 5
	Q16SLR	xr10, xr10, xr12, xr12, 11
	Q16SLL	xr9, xr9, xr11, xr11, 11
	Q16ACC	xr5, xr1, xr2, xr0, AA
	Q16ACC	xr6, xr3, xr4, xr0, AA
	Q16ACC	xr13, xr9, xr10, xr0, AA
	Q16ACC	xr14, xr11, xr12, xr0, AA
	S32STD	xr5, a0, 16
	S32STD	xr6, a0, 20
	S32STD	xr13, a0, 24
	S32STD	xr14, a0, 28
	addiu	a2, a2, -1
	addiu	a1, a1, 64
	bnez	a2, 1b
	addiu	a0, a0, 32
	jr	ra
	nop
	end	_mxu_convert_rgb32

	function	_mxu_convert_bgr32
	addu	a3, a3, a1				// what is read in advance
1:
	prepare	0(a0)
	S32LDD	xr1, a1, 0
	S32LDD	xr2, a1, 4
	S32LDD	xr3, a1, 8
	S32LDD	xr4, a1, 12
	S32LDD	xr9, a1, 16
	S32LDD	xr10, a1, 20
	S32LDD	xr11, a1, 24
	S32LDD	xr12, a1, 28
	S32SFL	xr2, xr2, xr1, xr1, ptn3
	S32SFL	xr4, xr4, xr3, xr3, ptn3
	S32SFL	xr10, xr10, xr9, xr9, ptn3
	S32SFL	xr12, xr12, xr11, xr11, ptn3
	Q16SLR	xr5, xr1, xr3, xr6, 10
	Q16SLR	xr13, xr9, xr11, xr14, 10
	Q16SLL	xr1, xr1, xr3, xr3, 8
	Q16SLR	xr2, xr2, xr4, xr4, 3
	Q16SLL	xr9, xr9, xr11, xr11, 8
	Q16SLR	xr10, xr10, xr12, xr12, 3
	Q16SLL	xr5, xr5, xr6, xr6, 5
	fetch	0(a3)
	Q16SLR	xr1, xr1, xr3, xr3, 11
	Q16SLL	xr2, xr2, xr4, xr4, 11
	Q16SLL	xr13, xr13, xr14, xr14, 5
	Q16SLR	xr9, xr9, xr11, xr11, 11
	Q16SLL	xr10, xr10, xr12, xr12, 11
	Q16ACC	xr5, xr1, xr2, xr0, AA
	Q16ACC	xr6, xr3, xr4, xr0, AA
	Q16ACC	xr13, xr9, xr10, xr0, AA
	Q16ACC	xr14, xr11, xr12, xr0, AA
	S32LDD	xr1, a1, 32
	S32LDD	xr2, a1, 36
	S32LDD	xr3, a1, 40
	S32LDD	xr4, a1, 44
	S32LDD	xr9, a1, 48
	S32LDD	xr10, a1, 52
	S32LDD	xr11, a1, 56
	S32LDD	xr12, a1, 60
	S32STD	xr5, a0, 0
	S32STD	xr6, a0, 4
	S32STD	xr13, a0, 8
	S32STD	xr14, a0, 12
	S32SFL	xr2, xr2, xr1, xr1, ptn3
	S32SFL	xr4, xr4, xr3, xr3, ptn3
	S32SFL	xr10, xr10, xr9, xr9, ptn3
	S32SFL	xr12, xr12, xr11, xr11, ptn3
	Q16SLR	xr5, xr1, xr3, xr6, 10
	Q16SLR	xr13, xr9, xr11, xr14, 10
	Q16SLL	xr1, xr1, xr3, xr3, 8
	Q16SLR	xr2, xr2, xr4, xr4, 3
	Q16SLL	xr9, xr9, xr11, xr11, 8
	Q16SLR	xr10, xr10, xr12, xr12, 3
	Q16SLL	xr5, xr5, xr6, xr6, 5
	Q16SLR	xr1, xr1, xr3, xr3, 11
	fetch	32(a3)
	addiu	a3, a3, 64
	Q16SLL	xr2, xr2, xr4, xr4, 11
	Q16SLL	xr13, xr13, xr14, xr14, 5
	Q16SLR	xr9, xr9, xr11, xr11, 11
	Q16SLL	xr10, xr10, xr12, xr12, 11
	Q16ACC	xr5, xr1, xr2, xr0, AA
	Q16ACC	xr6, xr3, xr4, xr0, AA
	Q16ACC	xr13, xr9, xr10, xr0, AA
	Q16ACC	xr14, xr11, xr12, xr0, AA
	S32STD	xr5, a0, 16
	S32STD	xr6, a0, 20
	S32STD	xr13, a0, 24
	S32STD	xr14, a0, 28
	addiu	a2, a2, -1
	addiu	a1, a1, 64
	bnez	a2, 1b
	addiu	a0, a0, 32
	jr	ra
	nop
	end	_mxu_convert_bgr32

/* void _mxu_convert_rgba5551(uint16_t* outDest, const void* inSrc, uint32_t inBlocks, int32_t inNext)
   void _mxu_convert_rgb555(uint16_t* outDest, const void* inSrc, uint32_t inBlocks, int32_t inNext)
   void _mxu_convert_bgr555(uint16_t* outDest, const void* inSrc, uint32_t inBlocks, int32_t inNext)
   Two shifts, one way then the other, clear the bits around a component. */
	function	_mxu_convert_rgba5551
	addu	a3, a3, a1				// what is read in advance
1:
	prepare	0(a0)
	S32LDD	xr1, a1, 0
	S32LDD	xr2, a1, 4
	S32LDD	xr9, a1, 8
	Q16SLL	xr5, xr1, xr2, xr6, 5
	Q16SLR	xr3, xr1, xr2, xr4, 6
	Q16SLR	xr5, xr5, xr6, xr6, 15
	Q16SLL	xr7, xr1, xr2, xr8, 10
	S32LDD	xr10, a1, 12
	Q16SLL	xr3, xr3, xr4, xr4, 6
	Q16SLL	xr5, xr5, xr6, xr6, 5
	Q16SLR	xr7, xr7, xr8, xr8, 11
	Q16ACC	xr4, xr6, xr8, xr0, AA
	Q16SLL	xr13, xr9, xr10, xr14, 5
	Q16ACC	xr3, xr5, xr7, xr0, AA
	Q16SLR	xr11, xr9, xr10, xr12, 6
	Q16SLR	xr13, xr13, xr14, xr14, 15
	Q16SLL	xr15, xr9, xr10, xr8, 10
	S32LDD	xr1, a1, 16
	S32LDD	xr2, a1, 20
	Q16SLL	xr11, xr11, xr12, xr12, 6
	Q16SLL	xr13, xr13, xr14, xr14, 5
	Q16SLR	xr15, xr15, xr8, xr8, 11
	S32STD	xr3, a0, 0
	S32STD	xr4, a0, 4
	Q16ACC	xr12, xr14, xr8, xr0, AA
	Q16SLL	xr5, xr1, xr2, xr6, 5
	Q16ACC	xr11, xr13, xr15, xr0, AA
	Q16SLR	xr3, xr1, xr2, xr4, 6
	Q16SLR	xr5, xr5, xr6, xr6, 15
	Q16SLL	xr7, xr1, xr2, xr8, 10
	S32LDD	xr9, a1, 24
	fetch	0(a3)
	addiu	a3, a3, 32
	S32LDD	xr10, a1, 28
	Q16SLL	xr3, xr3, xr4, xr4, 6
	Q16SLL	xr5, xr5, xr6, xr6, 5
	Q16SLR	xr7, xr7, xr8, xr8, 11
	S32STD	xr11, a0, 8
	S32STD	xr12, a0, 12
	Q16ACC	xr4, xr6, xr8, xr0, AA
	Q16SLL	xr13, xr9, xr10, xr14, 5
	Q16SLR	xr11, xr9, xr10, xr12, 6
	Q16SLR	xr13, xr13, xr14, xr14, 15
	Q16SLL	xr15, xr9, xr10, xr8, 10
	Q16SLL	xr11, xr11, xr12, xr12, 6
	Q16SLL	xr13, xr13, xr14, xr14, 5
	Q16SLR	xr15, xr15, xr8, xr8, 11
	Q16ACC	xr3, xr5, xr7, xr0, AA
	Q16ACC	xr11, xr13, xr15, xr0, AA
	Q16ACC	xr12, xr14, xr8, xr0, AA
	S32STD	xr3, a0, 16
	S32STD	xr4, a0, 20
	S32STD	xr11, a0, 24
	S32STD	xr12, a0, 28
	addiu	a2, a2, -1
	addiu	a1, a1, 32
	bnez	a2, 1b
	addiu	a0, a0, 32
	jr	ra
	nop
	end	_mxu_convert_rgba5551

	function	_mxu_convert_rgb555
	addu	a3, a3, a1				// what is read in advance
1:
	prepare	0(a0)
	S32LDD	xr1, a1, 0
	S32LDD	xr2, a1, 4
	S32LDD	xr9, a1, 8
	Q16SLR	xr3, xr1, xr2, xr4, 5
	Q16SLL	xr7, xr1, xr2, xr8, 11
	Q16SLL	xr3, xr3, xr4, xr4, 6
	Q16SLR	xr7, xr7, xr8, xr8, 11
	S32LDD	xr10, a1, 12
	Q16ACC	xr4, xr0, xr8, xr0, AA
	Q16ACC	xr3, xr0, xr7, xr0, AA
	Q16SLR	xr11, xr9, xr10, xr12, 5
	Q16SLL	xr15, xr9, xr10, xr8, 11
	Q16SLL	xr11, xr11, xr12, xr12, 6
	Q16SLR	xr15, xr15, xr8, xr8, 11
	S32LDD	xr1, a1, 16
	S32LDD	xr2, a1, 20
	S32STD	xr3, a0, 0
	S32STD	xr4, a0, 4
	Q16ACC	xr12, xr0, xr8, xr0, AA
	Q16ACC	xr11, xr0, xr15, xr0, AA
	Q16SLR	xr3, xr1, xr2, xr4, 5
	Q16SLL	xr7, xr1, xr2, xr8, 11
	Q16SLL	xr3, xr3, xr4, xr4, 6
	Q16SLR	xr7, xr7, xr8, xr8, 11
	fetch	0(a3)
	addiu	a3, a3, 32
	S32LDD	xr9, a1, 24
	S32LDD	xr10, a1, 28
	S32STD	xr11, a0, 8
	S32STD	xr12, a0, 12
	Q16ACC	xr4, xr0, xr8, xr0, AA
	Q16SLR	xr11, xr9, xr10, xr12, 5
	Q16SLL	xr15, xr9, xr10, xr8, 11
	Q16SLL	xr11, xr11, xr12, xr12, 6
	Q16SLR	xr15, xr15, xr8, xr8, 11
	Q16ACC	xr3, xr0, xr7, xr0, AA
	Q16ACC	xr11, xr0, xr15, xr0, AA
	Q16ACC	xr12, xr0, xr8, xr0, AA
	S32STD	xr3, a0, 16
	S32STD	xr4, a0, 20
	S32STD	xr11, a0, 24
	S32STD	xr12, a0, 28
	addiu	a2, a2, -1
	addiu	a1, a1, 32
	bnez	a2, 1b
	addiu	a0, a0, 32
	jr	ra
	nop
	end	_mxu_convert_rgb555

	function	_mxu_convert_bgr555
	addu	a3, a3, a1				// what is read in advance
1:
	prepare	0(a0)
	S32LDD	xr1, a1, 0
	S32LDD	xr2, a1, 4
	S32LDD	xr9, a1, 8
	Q16SLL	xr5, xr1, xr2, xr6, 6
	Q16SLR	xr5, xr5, xr6, xr6, 11
	Q16SLL	xr7, xr1, xr2, xr8, 1
	S32LDD	xr10, a1, 12
	Q16SLL	xr3, xr1, xr2, xr4, 11
	Q16SLL	xr5, xr5, xr6, xr6, 6
	Q16SLR	xr7, xr7, xr8, xr8, 11
	Q16ACC	xr4, xr6, xr8, xr0, AA
	Q16SLL	xr13, xr9, xr10, xr14, 6
	Q16SLR	xr13, xr13, xr14, xr14, 11
	Q16SLL	xr15, xr9, xr10, xr8, 1
	S32LDD	xr1, a1, 16
	S32LDD	xr2, a1, 20
	Q16ACC	xr3, xr5, xr7, xr0, AA
	Q16SLL	xr11, xr9, xr10, xr12, 11
	Q16SLL	xr13, xr13, xr14, xr14, 6
	Q16SLR	xr15, xr15, xr8, xr8, 11
	Q16ACC	xr12, xr14, xr8, xr0, AA
	Q16SLL	xr5, xr1, xr2, xr6, 6
	S32STD	xr3, a0, 0
	S32STD	xr4, a0, 4
	Q16SLR	xr5, xr5, xr6, xr6, 11
	Q16SLL	xr7, xr1, xr2, xr8, 1
	S32LDD	xr9, a1, 24
	S32LDD	xr10, a1, 28
	Q16ACC	xr11, xr13, xr15, xr0, AA
	fetch	0(a3)
	addiu	a3, a3, 32
	Q16SLL	xr3, xr1, xr2, xr4, 11
	Q16SLL	xr5, xr5, xr6, xr6, 6
	Q16SLR	xr7, xr7, xr8, xr8, 11
	Q16ACC	xr4, xr6, xr8, xr0, AA
	Q16SLL	xr13, xr9, xr10, xr14, 6
	S32STD	xr11, a0, 8
	S32STD	xr12, a0, 12
	Q16SLR	xr13, xr13, xr14, xr14, 11
	Q16SLL	xr15, xr9, xr10, xr8, 1
	Q16SLL	xr11, xr9, xr10, xr12, 11
	Q16SLL	xr13, xr13, xr14, xr14, 6
	Q16SLR	xr15, xr15, xr8, xr8, 11
	Q16ACC	xr3, xr5, xr7, xr0, AA
	Q16ACC	xr11, xr13, xr15, xr0, AA
	Q16ACC	xr12, xr14, xr8, xr0, AA
	S32STD	xr3, a0, 16
	S32STD	xr4, a0, 20
	S32STD	xr11, a0, 24
	S32STD	xr12, a0, 28
	addiu	a2, a2, -1
	addiu	a1, a1, 32
	bnez	a2, 1b
	addiu	a0, a0, 32
	jr	ra
	nop
	end	_mxu_convert_bgr555

#endif
