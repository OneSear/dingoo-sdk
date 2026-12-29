/*
 * Images of 8 bits that display_flip() and display_lines() smooth, for the MXU of the JZ4740: see scale.c, which has the same
 * thing for the other processors, the firmwares without MXU, and the few lines that this cannot make. Both give the same pixels.
 *
 * Two lines are made at once. The number of a pixel gives a word of a table, which holds two weights of its color: S32SFL takes the
 * ones of the same pixel in both lines, and makes two words of them: one weight for each line, then the other one. A color of
 * both lines is then the sum of two or three of these words, and a last S32SFL gives two pixels of each line. The tables are the
 * ones of _scale_colors[] in scale.c.
 *
 * The instructions are in the order that makes none of them wait: up to 4 cycles after a lbu, 2 after S32LDDV or D32ACC. The
 * requests to the cache are where the memory was found to do them in time, by trying hundreds of places.
 */
#ifdef MPU_JZ4740

#include <dingoo/mxu.h>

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
#define s6	$22
#define s7	$23
#define t8	$24
#define t9	$25
#define sp	$29
#define ra	$31

	.set	noreorder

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

/* void _scale_mxu_...(uint16_t* outDestA, uint16_t* outDestB, const uint8_t* inSrcA, const uint8_t* inSrcB, const uint8_t* inEndA,
                       const uint8_t* inNextA, const uint8_t* inNextB, const uint32_t* inColors, void* ioReserveA, void* ioReserveB,
                       uint32_t inWhole)
   The lines at inSrcA and inSrcB, as long as the first one goes until inEndA, make the ones at outDestA and outDestB, multiples of
   4. A turn reads \src bytes of each line, and writes \dest bytes: there are two turns at least. s0 to s3 are the tables.

   Each turn gets the cache ready for the next one. In the destination, it reserves the lines of the cache that start in what the
   next turn will write. A line which has pixels already is never reserved again: this makes it black if something else, such as
   an interrupt, has taken its place in the cache meanwhile. With the last turn, this is for ioReserveA and ioReserveB, where 64
   bytes are lost: the lines that the next call will make, or none in particular.
   In the image, the last turn asks for inNextA and inNextB, what the next call will start with. The second line is asked for 16
   bytes further than the first one, for the two of them not to need a line of the cache in the same turns.
   When outDestA + the length of a line is not the end of a line of the cache, what is after it there is lost. */
	.macro	pair_start name, src, dest
	.section .text.\name, "ax", @progbits
	.align	5
	.globl	\name
	.type	\name, @function
\name:
	addiu	sp, sp, -40
	sw	s0, 8(sp)
	sw	s1, 12(sp)
	sw	s2, 16(sp)
	sw	s3, 20(sp)
	sw	s4, 24(sp)
	sw	s5, 28(sp)
	sw	s6, 32(sp)
	sw	s7, 36(sp)
	prepare	28(a0)
	lw	s4, 40 + 16(sp)
	lw	s0, 40 + 28(sp)
	addiu	t8, a2, \src
	addiu	t9, a3, \src + 16
	addiu	s5, s4, -2 * \src			// the last two turns are not like the other ones
	addiu	s6, a0, \dest
	addiu	s7, a1, \dest
	prepare	28(a1)
	prepare	\dest - 4(a0)
	prepare	\dest - 4(a1)
	.endm

	.macro	pair_loop src
	bne	a2, s5, 2f
	nop
1:
	addiu	s5, s5, \src
	lw	t0, 40 + 20(sp)
	lw	t1, 40 + 24(sp)
	lw	t2, 40 + 32(sp)
	lw	t3, 40 + 36(sp)
	xor	t4, s5, s4				// t4 = 0 for the last one
	movn	t9, t1, t4
	movz	t8, t0, t4
	movz	s6, t2, t4
	movz	s7, t3, t4
	.endm

	.macro	pair_end name, src, dest
	addiu	a0, a0, \dest
	addiu	a1, a1, \dest
	addiu	a2, a2, \src
	addiu	a3, a3, \src
	addiu	t8, t8, \src
	addiu	t9, t9, \src
	addiu	s6, s6, \dest
	bne	a2, s5, 2b
	addiu	s7, s7, \dest
	bne	s5, s4, 1b
	nop
	lw	s0, 8(sp)
	lw	s1, 12(sp)
	lw	s2, 16(sp)
	lw	s3, 20(sp)
	lw	s4, 24(sp)
	lw	s5, 28(sp)
	lw	s6, 32(sp)
	lw	s7, 36(sp)
	jr	ra
	addiu	sp, sp, 40
	.size	\name, . - \name
	.endm

	.macro	pair_tables
	addiu	s1, s0, 1024
	addiu	s2, s0, 2048
	addiu	s3, s0, 3072
	.endm

/* a makes a, 1/2 a + 1/2 b, where b is the next pixel. It is read where s1 and s2 tell: with the last turn, there is none after
   the last pixel, which is then its own next one. When inWhole is 0, only the second line ends: it is what follows the first one.
   xr15 and xr14 keep what it gave for the next turn. */
	pair_start _scale_mxu_1_2, 16, 64
	lbu	t0, 0(a2)
	lbu	t1, 0(a3)
	addiu	s1, a2, 16
	addiu	s2, a3, 16
	lw	s3, 40 + 40(sp)				// inWhole
	S32LDDV	xr1, s0, t0, 2
	S32LDDV	xr2, s0, t1, 2
	S32SFL	xr15, xr1, xr2, xr14, ptn3
	pair_loop 16
	sltiu	t4, t4, 1
	and	t3, t4, s3
	subu	s1, s1, t3
	subu	s2, s2, t4
2:
	fetch	0(t8)
	fetch	0(t9)
	lbu	v0, 1(a2)
	lbu	v1, 1(a3)
	lbu	t0, 2(a2)
	lbu	t1, 2(a3)
	lbu	t2, 3(a2)
	lbu	t3, 3(a3)
	lbu	t4, 4(a2)
	lbu	t5, 4(a3)
	S32LDDV	xr1, s0, v0, 2
	S32LDDV	xr2, s0, v1, 2
	S32LDDV	xr3, s0, t0, 2
	S32LDDV	xr4, s0, t1, 2
	S32LDDV	xr5, s0, t2, 2
	S32LDDV	xr6, s0, t3, 2
	S32LDDV	xr7, s0, t4, 2
	S32LDDV	xr8, s0, t5, 2
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	S32SFL	xr8, xr7, xr8, xr7, ptn3
	D32ACC	xr14, xr2, xr1, xr0, SS
	D32ACC	xr1, xr4, xr3, xr0, SS
	D32ACC	xr3, xr6, xr5, xr0, SS
	D32ACC	xr5, xr8, xr7, xr0, SS
	S32SFL	xr15, xr14, xr15, xr14, ptn3
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	S32STD	xr15, a0, 0
	S32STD	xr14, a1, 0
	S32STD	xr2, a0, 4
	S32STD	xr1, a1, 4
	S32STD	xr4, a0, 8
	S32STD	xr3, a1, 8
	S32STD	xr6, a0, 12
	S32STD	xr5, a1, 12
	lbu	t5, 5(a2)
	lbu	t4, 5(a3)
	lbu	t3, 6(a2)
	lbu	t2, 6(a3)
	prepare	28(s7)
	lbu	t1, 7(a2)
	lbu	t0, 7(a3)
	lbu	v1, 8(a2)
	lbu	v0, 8(a3)
	S32LDDV	xr5, s0, t5, 2
	S32LDDV	xr6, s0, t4, 2
	S32LDDV	xr3, s0, t3, 2
	S32LDDV	xr4, s0, t2, 2
	S32LDDV	xr1, s0, t1, 2
	S32LDDV	xr2, s0, t0, 2
	S32LDDV	xr14, s0, v1, 2
	S32LDDV	xr15, s0, v0, 2
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr15, xr14, xr15, xr14, ptn3
	D32ACC	xr7, xr6, xr5, xr0, SS
	D32ACC	xr5, xr4, xr3, xr0, SS
	D32ACC	xr3, xr2, xr1, xr0, SS
	D32ACC	xr1, xr15, xr14, xr0, SS
	S32SFL	xr8, xr7, xr8, xr7, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32STD	xr8, a0, 16
	S32STD	xr7, a1, 16
	S32STD	xr6, a0, 20
	S32STD	xr5, a1, 20
	S32STD	xr4, a0, 24
	S32STD	xr3, a1, 24
	S32STD	xr2, a0, 28
	S32STD	xr1, a1, 28
	lbu	v0, 9(a2)
	lbu	v1, 9(a3)
	prepare	28(s6)
	lbu	t0, 10(a2)
	lbu	t1, 10(a3)
	lbu	t2, 11(a2)
	lbu	t3, 11(a3)
	lbu	t4, 12(a2)
	lbu	t5, 12(a3)
	S32LDDV	xr1, s0, v0, 2
	S32LDDV	xr2, s0, v1, 2
	S32LDDV	xr3, s0, t0, 2
	S32LDDV	xr4, s0, t1, 2
	S32LDDV	xr5, s0, t2, 2
	S32LDDV	xr6, s0, t3, 2
	S32LDDV	xr7, s0, t4, 2
	S32LDDV	xr8, s0, t5, 2
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	S32SFL	xr8, xr7, xr8, xr7, ptn3
	D32ACC	xr14, xr2, xr1, xr0, SS
	D32ACC	xr1, xr4, xr3, xr0, SS
	D32ACC	xr3, xr6, xr5, xr0, SS
	D32ACC	xr5, xr8, xr7, xr0, SS
	S32SFL	xr15, xr14, xr15, xr14, ptn3
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	S32STD	xr15, a0, 32
	S32STD	xr14, a1, 32
	S32STD	xr2, a0, 36
	S32STD	xr1, a1, 36
	S32STD	xr4, a0, 40
	S32STD	xr3, a1, 40
	S32STD	xr6, a0, 44
	S32STD	xr5, a1, 44
	lbu	t5, 13(a2)
	prepare	60(s6)
	lbu	t4, 13(a3)
	lbu	t3, 14(a2)
	lbu	t2, 14(a3)
	lbu	t1, 15(a2)
	lbu	t0, 15(a3)
	lbu	v1, 0(s1)
	lbu	v0, 0(s2)
	S32LDDV	xr5, s0, t5, 2
	S32LDDV	xr6, s0, t4, 2
	S32LDDV	xr3, s0, t3, 2
	S32LDDV	xr4, s0, t2, 2
	S32LDDV	xr1, s0, t1, 2
	S32LDDV	xr2, s0, t0, 2
	S32LDDV	xr14, s0, v1, 2
	S32LDDV	xr15, s0, v0, 2
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr15, xr14, xr15, xr14, ptn3
	D32ACC	xr7, xr6, xr5, xr0, SS
	D32ACC	xr5, xr4, xr3, xr0, SS
	D32ACC	xr3, xr2, xr1, xr0, SS
	D32ACC	xr1, xr15, xr14, xr0, SS
	S32SFL	xr8, xr7, xr8, xr7, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32STD	xr8, a0, 48
	S32STD	xr7, a1, 48
	S32STD	xr6, a0, 52
	S32STD	xr5, a1, 52
	S32STD	xr4, a0, 56
	prepare	60(s7)
	S32STD	xr3, a1, 56
	S32STD	xr2, a0, 60
	S32STD	xr1, a1, 60
	addiu	s1, s1, 16
	addiu	s2, s2, 16
	pair_end _scale_mxu_1_2, 16, 64

/* a b makes a, 1/2 a + 1/2 b, b. */
	pair_start _scale_mxu_2_3, 16, 48
	pair_loop 16
2:
	lbu	v0, 0(a2)
	lbu	v1, 0(a3)
	lbu	t0, 1(a2)
	prepare	28(s6)
	lbu	t1, 1(a3)
	lbu	t2, 2(a2)
	lbu	t3, 2(a3)
	lbu	t4, 3(a2)
	lbu	t5, 3(a3)
	S32LDDV	xr1, s0, v0, 2
	S32LDDV	xr2, s0, v1, 2
	S32LDDV	xr3, s0, t0, 2
	S32LDDV	xr4, s0, t1, 2
	S32LDDV	xr5, s0, t2, 2
	S32LDDV	xr6, s0, t3, 2
	S32LDDV	xr7, s0, t4, 2
	S32LDDV	xr8, s0, t5, 2
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	S32SFL	xr8, xr7, xr8, xr7, ptn3
	D32ACC	xr1, xr4, xr3, xr0, SS
	D32ACC	xr5, xr8, xr7, xr0, SS
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr4, xr6, xr4, xr6, ptn3
	S32SFL	xr5, xr8, xr5, xr8, ptn3
	S32STD	xr2, a0, 0
	S32STD	xr1, a1, 0
	S32STD	xr4, a0, 4
	S32STD	xr6, a1, 4
	S32STD	xr5, a0, 8
	S32STD	xr8, a1, 8
	lbu	t5, 4(a2)
	lbu	t4, 4(a3)
	lbu	t3, 5(a2)
	lbu	t2, 5(a3)
	lbu	t1, 6(a2)
	lbu	t0, 6(a3)
	lbu	v1, 7(a2)
	prepare	44(s7)
	lbu	v0, 7(a3)
	S32LDDV	xr8, s0, t5, 2
	S32LDDV	xr5, s0, t4, 2
	S32LDDV	xr6, s0, t3, 2
	fetch	0(t8)
	S32LDDV	xr4, s0, t2, 2
	S32LDDV	xr1, s0, t1, 2
	S32LDDV	xr2, s0, t0, 2
	S32LDDV	xr7, s0, v1, 2
	S32LDDV	xr3, s0, v0, 2
	S32SFL	xr5, xr8, xr5, xr8, ptn3
	S32SFL	xr4, xr6, xr4, xr6, ptn3
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr3, xr7, xr3, xr7, ptn3
	D32ACC	xr8, xr4, xr6, xr0, SS
	D32ACC	xr1, xr3, xr7, xr0, SS
	S32SFL	xr5, xr8, xr5, xr8, ptn3
	S32SFL	xr4, xr2, xr4, xr2, ptn3
	S32SFL	xr1, xr3, xr1, xr3, ptn3
	S32STD	xr5, a0, 12
	S32STD	xr8, a1, 12
	S32STD	xr4, a0, 16
	S32STD	xr2, a1, 16
	S32STD	xr1, a0, 20
	S32STD	xr3, a1, 20
	lbu	v0, 8(a2)
	lbu	v1, 8(a3)
	prepare	28(s7)
	lbu	t0, 9(a2)
	fetch	0(t9)
	lbu	t1, 9(a3)
	lbu	t2, 10(a2)
	lbu	t3, 10(a3)
	lbu	t4, 11(a2)
	lbu	t5, 11(a3)
	S32LDDV	xr3, s0, v0, 2
	S32LDDV	xr1, s0, v1, 2
	S32LDDV	xr2, s0, t0, 2
	S32LDDV	xr4, s0, t1, 2
	S32LDDV	xr8, s0, t2, 2
	S32LDDV	xr5, s0, t3, 2
	S32LDDV	xr7, s0, t4, 2
	S32LDDV	xr6, s0, t5, 2
	S32SFL	xr1, xr3, xr1, xr3, ptn3
	S32SFL	xr4, xr2, xr4, xr2, ptn3
	S32SFL	xr5, xr8, xr5, xr8, ptn3
	S32SFL	xr6, xr7, xr6, xr7, ptn3
	D32ACC	xr3, xr4, xr2, xr0, SS
	D32ACC	xr8, xr6, xr7, xr0, SS
	S32SFL	xr1, xr3, xr1, xr3, ptn3
	S32SFL	xr4, xr5, xr4, xr5, ptn3
	S32SFL	xr8, xr6, xr8, xr6, ptn3
	S32STD	xr1, a0, 24
	S32STD	xr3, a1, 24
	S32STD	xr4, a0, 28
	S32STD	xr5, a1, 28
	S32STD	xr8, a0, 32
	S32STD	xr6, a1, 32
	lbu	t5, 12(a2)
	lbu	t4, 12(a3)
	lbu	t3, 13(a2)
	lbu	t2, 13(a3)
	lbu	t1, 14(a2)
	lbu	t0, 14(a3)
	lbu	v1, 15(a2)
	lbu	v0, 15(a3)
	S32LDDV	xr6, s0, t5, 2
	S32LDDV	xr8, s0, t4, 2
	S32LDDV	xr5, s0, t3, 2
	S32LDDV	xr4, s0, t2, 2
	prepare	44(s6)
	S32LDDV	xr3, s0, t1, 2
	S32LDDV	xr1, s0, t0, 2
	S32LDDV	xr7, s0, v1, 2
	S32LDDV	xr2, s0, v0, 2
	S32SFL	xr8, xr6, xr8, xr6, ptn3
	S32SFL	xr4, xr5, xr4, xr5, ptn3
	S32SFL	xr1, xr3, xr1, xr3, ptn3
	S32SFL	xr2, xr7, xr2, xr7, ptn3
	D32ACC	xr6, xr4, xr5, xr0, SS
	D32ACC	xr3, xr2, xr7, xr0, SS
	S32SFL	xr8, xr6, xr8, xr6, ptn3
	S32SFL	xr4, xr1, xr4, xr1, ptn3
	S32SFL	xr3, xr2, xr3, xr2, ptn3
	S32STD	xr8, a0, 36
	S32STD	xr6, a1, 36
	S32STD	xr4, a0, 40
	S32STD	xr1, a1, 40
	S32STD	xr3, a0, 44
	S32STD	xr2, a1, 44
	pair_end _scale_mxu_2_3, 16, 48

/* a b c makes a, 1/4 a + 3/4 b, 3/4 b + 1/4 c, c. */
	pair_start _scale_mxu_3_4, 12, 32
	pair_loop 12
2:
	fetch	0(t8)
	lbu	v0, 0(a2)
	lbu	v1, 0(a3)
	lbu	t0, 1(a2)
	lbu	t1, 1(a3)
	lbu	t2, 2(a2)
	lbu	t3, 2(a3)
	S32LDDV	xr1, s0, v0, 2
	S32LDDV	xr2, s0, v1, 2
	S32LDDV	xr3, s0, t0, 2
	S32LDDV	xr4, s0, t1, 2
	S32LDDV	xr5, s0, t2, 2
	S32LDDV	xr6, s0, t3, 2
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	D32ACC	xr1, xr4, xr3, xr5, SS
	lbu	t3, 3(a2)
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr5, xr6, xr5, xr6, ptn3
	S32STD	xr2, a0, 0
	S32STD	xr1, a1, 0
	S32STD	xr5, a0, 4
	S32STD	xr6, a1, 4
	lbu	t2, 3(a3)
	lbu	t1, 4(a2)
	lbu	t0, 4(a3)
	lbu	v1, 5(a2)
	lbu	v0, 5(a3)
	S32LDDV	xr6, s0, t3, 2
	S32LDDV	xr5, s0, t2, 2
	S32LDDV	xr1, s0, t1, 2
	S32LDDV	xr2, s0, t0, 2
	S32LDDV	xr3, s0, v1, 2
	prepare	28(s6)
	S32LDDV	xr4, s0, v0, 2
	S32SFL	xr5, xr6, xr5, xr6, ptn3
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	D32ACC	xr6, xr2, xr1, xr3, SS
	fetch	0(t9)
	S32SFL	xr5, xr6, xr5, xr6, ptn3
	S32SFL	xr3, xr4, xr3, xr4, ptn3
	S32STD	xr5, a0, 8
	S32STD	xr6, a1, 8
	S32STD	xr3, a0, 12
	S32STD	xr4, a1, 12
	lbu	v0, 6(a2)
	lbu	v1, 6(a3)
	lbu	t0, 7(a2)
	lbu	t1, 7(a3)
	lbu	t2, 8(a2)
	lbu	t3, 8(a3)
	S32LDDV	xr4, s0, v0, 2
	S32LDDV	xr3, s0, v1, 2
	S32LDDV	xr6, s0, t0, 2
	S32LDDV	xr5, s0, t1, 2
	S32LDDV	xr1, s0, t2, 2
	S32LDDV	xr2, s0, t3, 2
	S32SFL	xr3, xr4, xr3, xr4, ptn3
	S32SFL	xr5, xr6, xr5, xr6, ptn3
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	D32ACC	xr4, xr5, xr6, xr1, SS
	lbu	t3, 9(a2)
	S32SFL	xr3, xr4, xr3, xr4, ptn3
	S32SFL	xr1, xr2, xr1, xr2, ptn3
	S32STD	xr3, a0, 16
	S32STD	xr4, a1, 16
	S32STD	xr1, a0, 20
	S32STD	xr2, a1, 20
	lbu	t2, 9(a3)
	lbu	t1, 10(a2)
	lbu	t0, 10(a3)
	lbu	v1, 11(a2)
	lbu	v0, 11(a3)
	S32LDDV	xr2, s0, t3, 2
	S32LDDV	xr1, s0, t2, 2
	S32LDDV	xr4, s0, t1, 2
	S32LDDV	xr3, s0, t0, 2
	S32LDDV	xr6, s0, v1, 2
	S32LDDV	xr5, s0, v0, 2
	S32SFL	xr1, xr2, xr1, xr2, ptn3
	S32SFL	xr3, xr4, xr3, xr4, ptn3
	S32SFL	xr5, xr6, xr5, xr6, ptn3
	D32ACC	xr2, xr3, xr4, xr6, SS
	prepare	28(s7)
	S32SFL	xr1, xr2, xr1, xr2, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	S32STD	xr1, a0, 24
	S32STD	xr2, a1, 24
	S32STD	xr6, a0, 28
	S32STD	xr5, a1, 28
	pair_end _scale_mxu_3_4, 12, 32

/* a b c d makes a, 1/4 a + 3/4 b, 1/2 b + 1/2 c, 3/4 c + 1/4 d, d. */
	pair_start _scale_mxu_4_5, 16, 40
	pair_tables
	pair_loop 16
2:
	lbu	v0, 0(a2)
	lbu	v1, 0(a3)
	lbu	t0, 1(a2)
	lbu	t1, 1(a3)
	lbu	t2, 2(a2)
	lbu	t3, 2(a3)
	lbu	t4, 3(a2)
	lbu	t5, 3(a3)
	S32LDDV	xr1, s0, v0, 2
	S32LDDV	xr2, s0, v1, 2
	S32LDDV	xr3, s1, t0, 2
	S32LDDV	xr4, s1, t1, 2
	S32LDDV	xr5, s2, t2, 2
	S32LDDV	xr6, s2, t3, 2
	S32LDDV	xr7, s0, t4, 2
	prepare	28(s7)
	S32LDDV	xr8, s0, t5, 2
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	S32SFL	xr8, xr7, xr8, xr7, ptn3
	D32ADD	xr4, xr1, xr4, xr0, AA
	D32ADD	xr5, xr3, xr5, xr0, AA
	D32ADD	xr7, xr6, xr7, xr0, AA
	S32SFL	xr2, xr4, xr2, xr4, ptn3
	S32SFL	xr5, xr7, xr5, xr7, ptn3
	S32STD	xr2, a0, 0
	S32STD	xr4, a1, 0
	S32STD	xr5, a0, 4
	S32STD	xr7, a1, 4
	lbu	t5, 4(a2)
	lbu	t4, 4(a3)
	lbu	t3, 5(a2)
	lbu	t2, 5(a3)
	lbu	t1, 6(a2)
	lbu	t0, 6(a3)
	lbu	v1, 7(a2)
	lbu	v0, 7(a3)
	S32LDDV	xr7, s0, t5, 2
	S32LDDV	xr5, s0, t4, 2
	S32LDDV	xr4, s1, t3, 2
	S32LDDV	xr2, s1, t2, 2
	S32LDDV	xr6, s2, t1, 2
	S32LDDV	xr3, s2, t0, 2
	S32LDDV	xr1, s0, v1, 2
	S32LDDV	xr9, s0, v0, 2
	S32SFL	xr5, xr7, xr5, xr7, ptn3
	S32SFL	xr2, xr4, xr2, xr4, ptn3
	S32SFL	xr3, xr6, xr3, xr6, ptn3
	S32SFL	xr9, xr1, xr9, xr1, ptn3
	D32ADD	xr2, xr7, xr2, xr0, AA
	D32ADD	xr6, xr4, xr6, xr0, AA
	D32ADD	xr1, xr3, xr1, xr0, AA
	prepare	36(s6)
	fetch	0(t8)
	S32SFL	xr8, xr5, xr8, xr5, ptn3
	S32SFL	xr2, xr6, xr2, xr6, ptn3
	fetch	0(t9)
	S32SFL	xr1, xr9, xr1, xr9, ptn3
	S32STD	xr8, a0, 8
	S32STD	xr5, a1, 8
	S32STD	xr2, a0, 12
	S32STD	xr6, a1, 12
	S32STD	xr1, a0, 16
	S32STD	xr9, a1, 16
	lbu	v0, 8(a2)
	lbu	v1, 8(a3)
	lbu	t0, 9(a2)
	lbu	t1, 9(a3)
	lbu	t2, 10(a2)
	lbu	t3, 10(a3)
	lbu	t4, 11(a2)
	lbu	t5, 11(a3)
	S32LDDV	xr9, s0, v0, 2
	S32LDDV	xr1, s0, v1, 2
	S32LDDV	xr6, s1, t0, 2
	S32LDDV	xr2, s1, t1, 2
	S32LDDV	xr5, s2, t2, 2
	S32LDDV	xr8, s2, t3, 2
	S32LDDV	xr3, s0, t4, 2
	S32LDDV	xr4, s0, t5, 2
	S32SFL	xr1, xr9, xr1, xr9, ptn3
	S32SFL	xr2, xr6, xr2, xr6, ptn3
	S32SFL	xr8, xr5, xr8, xr5, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	D32ADD	xr2, xr9, xr2, xr0, AA
	D32ADD	xr5, xr6, xr5, xr0, AA
	D32ADD	xr3, xr8, xr3, xr0, AA
	S32SFL	xr1, xr2, xr1, xr2, ptn3
	S32SFL	xr5, xr3, xr5, xr3, ptn3
	S32STD	xr1, a0, 20
	S32STD	xr2, a1, 20
	S32STD	xr5, a0, 24
	S32STD	xr3, a1, 24
	lbu	t5, 12(a2)
	lbu	t4, 12(a3)
	prepare	36(s7)
	lbu	t3, 13(a2)
	lbu	t2, 13(a3)
	lbu	t1, 14(a2)
	lbu	t0, 14(a3)
	lbu	v1, 15(a2)
	lbu	v0, 15(a3)
	S32LDDV	xr3, s0, t5, 2
	S32LDDV	xr5, s0, t4, 2
	S32LDDV	xr2, s1, t3, 2
	S32LDDV	xr1, s1, t2, 2
	S32LDDV	xr8, s2, t1, 2
	S32LDDV	xr6, s2, t0, 2
	S32LDDV	xr9, s0, v1, 2
	S32LDDV	xr7, s0, v0, 2
	S32SFL	xr5, xr3, xr5, xr3, ptn3
	S32SFL	xr1, xr2, xr1, xr2, ptn3
	S32SFL	xr6, xr8, xr6, xr8, ptn3
	S32SFL	xr7, xr9, xr7, xr9, ptn3
	D32ADD	xr1, xr3, xr1, xr0, AA
	D32ADD	xr8, xr2, xr8, xr0, AA
	D32ADD	xr9, xr6, xr9, xr0, AA
	S32SFL	xr4, xr5, xr4, xr5, ptn3
	S32SFL	xr1, xr8, xr1, xr8, ptn3
	S32SFL	xr9, xr7, xr9, xr7, ptn3
	S32STD	xr4, a0, 28
	S32STD	xr5, a1, 28
	S32STD	xr1, a0, 32
	prepare	28(s6)
	S32STD	xr8, a1, 32
	S32STD	xr9, a0, 36
	S32STD	xr7, a1, 36
	pair_end _scale_mxu_4_5, 16, 40

/* a b c d e f makes 3/4 a + 1/4 b, 3/4 b + 1/4 c, 1/2 c + 1/2 d, 1/4 d + 3/4 e, 1/4 e + 3/4 f. */
	pair_start _scale_mxu_6_5, 24, 40
	pair_tables
	pair_loop 24
2:
	fetch	0(t8)
	lbu	v0, 0(a2)
	lbu	v1, 0(a3)
	lbu	t0, 1(a2)
	lbu	t1, 1(a3)
	lbu	t2, 2(a2)
	lbu	t3, 2(a3)
	S32LDDV	xr1, s0, v0, 2
	S32LDDV	xr2, s0, v1, 2
	S32LDDV	xr3, s0, t0, 2
	S32LDDV	xr4, s0, t1, 2
	S32LDDV	xr5, s1, t2, 2
	S32LDDV	xr6, s1, t3, 2
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	D32ACC	xr5, xr4, xr3, xr0, SS
	D32ACC	xr3, xr2, xr1, xr0, SS
	lbu	t3, 3(a2)
	S32SFL	xr3, xr5, xr3, xr5, ptn3
	S32STD	xr3, a0, 0
	S32STD	xr5, a1, 0
	lbu	t2, 3(a3)
	lbu	t1, 4(a2)
	lbu	t0, 4(a3)
	lbu	v1, 5(a2)
	lbu	v0, 5(a3)
	S32LDDV	xr5, s2, t3, 2
	S32LDDV	xr3, s2, t2, 2
	S32LDDV	xr1, s0, t1, 2
	S32LDDV	xr2, s0, t0, 2
	S32LDDV	xr4, s0, v1, 2
	S32LDDV	xr7, s0, v0, 2
	S32SFL	xr3, xr5, xr3, xr5, ptn3
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr7, xr4, xr7, xr4, ptn3
	D32ADD	xr3, xr6, xr3, xr0, AA
	D32ACC	xr5, xr2, xr1, xr0, SS
	D32ACC	xr1, xr7, xr4, xr0, SS
	S32SFL	xr3, xr5, xr3, xr5, ptn3
	S32STD	xr3, a0, 4
	S32STD	xr5, a1, 4
	lbu	v0, 6(a2)
	lbu	v1, 6(a3)
	lbu	t0, 7(a2)
	lbu	t1, 7(a3)
	lbu	t2, 8(a2)
	lbu	t3, 8(a3)
	S32LDDV	xr5, s0, v0, 2
	S32LDDV	xr3, s0, v1, 2
	S32LDDV	xr4, s0, t0, 2
	S32LDDV	xr7, s0, t1, 2
	S32LDDV	xr2, s1, t2, 2
	S32LDDV	xr6, s1, t3, 2
	S32SFL	xr3, xr5, xr3, xr5, ptn3
	prepare	36(s6)
	S32SFL	xr7, xr4, xr7, xr4, ptn3
	S32SFL	xr6, xr2, xr6, xr2, ptn3
	D32ACC	xr2, xr7, xr4, xr0, SS
	D32ACC	xr4, xr3, xr5, xr0, SS
	lbu	t3, 9(a2)
	S32SFL	xr1, xr4, xr1, xr4, ptn3
	S32STD	xr1, a0, 8
	S32STD	xr4, a1, 8
	lbu	t2, 9(a3)
	lbu	t1, 10(a2)
	lbu	t0, 10(a3)
	lbu	v1, 11(a2)
	lbu	v0, 11(a3)
	S32LDDV	xr4, s2, t3, 2
	S32LDDV	xr1, s2, t2, 2
	S32LDDV	xr5, s0, t1, 2
	S32LDDV	xr3, s0, t0, 2
	S32LDDV	xr7, s0, v1, 2
	S32LDDV	xr8, s0, v0, 2
	S32SFL	xr1, xr4, xr1, xr4, ptn3
	S32SFL	xr3, xr5, xr3, xr5, ptn3
	S32SFL	xr8, xr7, xr8, xr7, ptn3
	D32ADD	xr1, xr6, xr1, xr0, AA
	D32ACC	xr4, xr3, xr5, xr0, SS
	D32ACC	xr5, xr8, xr7, xr0, SS
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr4, xr5, xr4, xr5, ptn3
	S32STD	xr2, a0, 12
	S32STD	xr1, a1, 12
	S32STD	xr4, a0, 16
	S32STD	xr5, a1, 16
	lbu	v0, 12(a2)
	lbu	v1, 12(a3)
	lbu	t0, 13(a2)
	lbu	t1, 13(a3)
	lbu	t2, 14(a2)
	lbu	t3, 14(a3)
	prepare	36(s7)
	fetch	0(t9)
	S32LDDV	xr5, s0, v0, 2
	S32LDDV	xr4, s0, v1, 2
	S32LDDV	xr1, s0, t0, 2
	S32LDDV	xr2, s0, t1, 2
	S32LDDV	xr7, s1, t2, 2
	S32LDDV	xr8, s1, t3, 2
	S32SFL	xr4, xr5, xr4, xr5, ptn3
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr8, xr7, xr8, xr7, ptn3
	D32ACC	xr7, xr2, xr1, xr0, SS
	D32ACC	xr1, xr4, xr5, xr0, SS
	lbu	t3, 15(a2)
	S32SFL	xr1, xr7, xr1, xr7, ptn3
	S32STD	xr1, a0, 20
	S32STD	xr7, a1, 20
	lbu	t2, 15(a3)
	lbu	t1, 16(a2)
	lbu	t0, 16(a3)
	lbu	v1, 17(a2)
	lbu	v0, 17(a3)
	S32LDDV	xr7, s2, t3, 2
	S32LDDV	xr1, s2, t2, 2
	S32LDDV	xr5, s0, t1, 2
	S32LDDV	xr4, s0, t0, 2
	S32LDDV	xr2, s0, v1, 2
	S32LDDV	xr3, s0, v0, 2
	S32SFL	xr1, xr7, xr1, xr7, ptn3
	S32SFL	xr4, xr5, xr4, xr5, ptn3
	S32SFL	xr3, xr2, xr3, xr2, ptn3
	D32ADD	xr1, xr8, xr1, xr0, AA
	D32ACC	xr7, xr4, xr5, xr0, SS
	D32ACC	xr5, xr3, xr2, xr0, SS
	S32SFL	xr1, xr7, xr1, xr7, ptn3
	S32STD	xr1, a0, 24
	S32STD	xr7, a1, 24
	lbu	v0, 18(a2)
	lbu	v1, 18(a3)
	lbu	t0, 19(a2)
	lbu	t1, 19(a3)
	lbu	t2, 20(a2)
	lbu	t3, 20(a3)
	S32LDDV	xr7, s0, v0, 2
	S32LDDV	xr1, s0, v1, 2
	S32LDDV	xr2, s0, t0, 2
	S32LDDV	xr3, s0, t1, 2
	S32LDDV	xr4, s1, t2, 2
	S32LDDV	xr8, s1, t3, 2
	S32SFL	xr1, xr7, xr1, xr7, ptn3
	S32SFL	xr3, xr2, xr3, xr2, ptn3
	S32SFL	xr8, xr4, xr8, xr4, ptn3
	D32ACC	xr4, xr3, xr2, xr0, SS
	D32ACC	xr2, xr1, xr7, xr0, SS
	prepare	28(s6)
	S32SFL	xr5, xr2, xr5, xr2, ptn3
	S32STD	xr5, a0, 28
	S32STD	xr2, a1, 28
	lbu	t3, 21(a2)
	lbu	t2, 21(a3)
	lbu	t1, 22(a2)
	lbu	t0, 22(a3)
	lbu	v1, 23(a2)
	lbu	v0, 23(a3)
	S32LDDV	xr2, s2, t3, 2
	S32LDDV	xr5, s2, t2, 2
	S32LDDV	xr7, s0, t1, 2
	S32LDDV	xr1, s0, t0, 2
	S32LDDV	xr3, s0, v1, 2
	S32LDDV	xr6, s0, v0, 2
	S32SFL	xr5, xr2, xr5, xr2, ptn3
	S32SFL	xr1, xr7, xr1, xr7, ptn3
	S32SFL	xr6, xr3, xr6, xr3, ptn3
	D32ADD	xr5, xr8, xr5, xr0, AA
	D32ACC	xr2, xr1, xr7, xr0, SS
	D32ACC	xr7, xr6, xr3, xr0, SS
	S32SFL	xr4, xr5, xr4, xr5, ptn3
	S32SFL	xr2, xr7, xr2, xr7, ptn3
	prepare	28(s7)
	S32STD	xr4, a0, 32
	S32STD	xr5, a1, 32
	S32STD	xr2, a0, 36
	S32STD	xr7, a1, 36
	pair_end _scale_mxu_6_5, 24, 40

/* a b c d e f g makes 3/4 a + 1/4 b, 3/4 b + 1/4 c, 1/2 c + 1/2 d, 1/2 d + 1/2 e, 1/4 e + 3/4 f, 1/4 f + 3/4 g. */
	pair_start _scale_mxu_7_6, 28, 48
	pair_tables
	pair_loop 28
2:
	fetch	0(t8)
	lbu	v0, 0(a2)
	lbu	v1, 0(a3)
	lbu	t0, 1(a2)
	lbu	t1, 1(a3)
	lbu	t2, 2(a2)
	lbu	t3, 2(a3)
	lbu	t4, 3(a2)
	lbu	t5, 3(a3)
	S32LDDV	xr1, s0, v0, 2
	S32LDDV	xr2, s0, v1, 2
	S32LDDV	xr3, s0, t0, 2
	S32LDDV	xr4, s0, t1, 2
	S32LDDV	xr5, s1, t2, 2
	S32LDDV	xr6, s1, t3, 2
	S32LDDV	xr7, s3, t4, 2
	S32LDDV	xr8, s3, t5, 2
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	S32SFL	xr8, xr7, xr8, xr7, ptn3
	D32ACC	xr5, xr4, xr3, xr0, SS
	D32ACC	xr3, xr2, xr1, xr0, SS
	D32ACC	xr6, xr8, xr7, xr0, SS
	S32SFL	xr3, xr5, xr3, xr5, ptn3
	S32STD	xr3, a0, 0
	S32STD	xr5, a1, 0
	lbu	t5, 4(a2)
	lbu	t4, 4(a3)
	lbu	t3, 5(a2)
	lbu	t2, 5(a3)
	lbu	t1, 6(a2)
	lbu	t0, 6(a3)
	S32LDDV	xr5, s2, t5, 2
	S32LDDV	xr3, s2, t4, 2
	S32LDDV	xr8, s0, t3, 2
	S32LDDV	xr1, s0, t2, 2
	S32LDDV	xr2, s0, t1, 2
	S32LDDV	xr4, s0, t0, 2
	S32SFL	xr3, xr5, xr3, xr5, ptn3
	S32SFL	xr1, xr8, xr1, xr8, ptn3
	S32SFL	xr4, xr2, xr4, xr2, ptn3
	D32ADD	xr3, xr7, xr3, xr0, AA
	D32ACC	xr5, xr1, xr8, xr0, SS
	D32ACC	xr8, xr4, xr2, xr0, SS
	S32SFL	xr6, xr3, xr6, xr3, ptn3
	S32SFL	xr5, xr8, xr5, xr8, ptn3
	S32STD	xr6, a0, 4
	S32STD	xr3, a1, 4
	S32STD	xr5, a0, 8
	S32STD	xr8, a1, 8
	lbu	t0, 7(a2)
	lbu	t1, 7(a3)
	lbu	t2, 8(a2)
	lbu	t3, 8(a3)
	lbu	t4, 9(a2)
	lbu	t5, 9(a3)
	lbu	v1, 10(a2)
	lbu	v0, 10(a3)
	S32LDDV	xr8, s0, t0, 2
	S32LDDV	xr5, s0, t1, 2
	S32LDDV	xr3, s0, t2, 2
	S32LDDV	xr6, s0, t3, 2
	S32LDDV	xr2, s1, t4, 2
	S32LDDV	xr4, s1, t5, 2
	prepare	44(s7)
	S32LDDV	xr1, s3, v1, 2
	S32LDDV	xr7, s3, v0, 2
	S32SFL	xr5, xr8, xr5, xr8, ptn3
	S32SFL	xr6, xr3, xr6, xr3, ptn3
	S32SFL	xr4, xr2, xr4, xr2, ptn3
	S32SFL	xr7, xr1, xr7, xr1, ptn3
	D32ACC	xr2, xr6, xr3, xr0, SS
	D32ACC	xr3, xr5, xr8, xr0, SS
	fetch	0(t9)
	D32ACC	xr4, xr7, xr1, xr0, SS
	S32SFL	xr3, xr2, xr3, xr2, ptn3
	S32STD	xr3, a0, 12
	S32STD	xr2, a1, 12
	lbu	v0, 11(a2)
	lbu	v1, 11(a3)
	lbu	t5, 12(a2)
	lbu	t4, 12(a3)
	lbu	t3, 13(a2)
	lbu	t2, 13(a3)
	S32LDDV	xr2, s2, v0, 2
	S32LDDV	xr3, s2, v1, 2
	S32LDDV	xr7, s0, t5, 2
	S32LDDV	xr8, s0, t4, 2
	S32LDDV	xr5, s0, t3, 2
	S32LDDV	xr6, s0, t2, 2
	S32SFL	xr3, xr2, xr3, xr2, ptn3
	S32SFL	xr8, xr7, xr8, xr7, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	D32ADD	xr3, xr1, xr3, xr0, AA
	D32ACC	xr2, xr8, xr7, xr0, SS
	D32ACC	xr7, xr6, xr5, xr0, SS
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr2, xr7, xr2, xr7, ptn3
	S32STD	xr4, a0, 16
	S32STD	xr3, a1, 16
	S32STD	xr2, a0, 20
	S32STD	xr7, a1, 20
	lbu	t2, 14(a2)
	lbu	t3, 14(a3)
	lbu	t4, 15(a2)
	lbu	t5, 15(a3)
	lbu	v1, 16(a2)
	lbu	v0, 16(a3)
	lbu	t1, 17(a2)
	lbu	t0, 17(a3)
	S32LDDV	xr7, s0, t2, 2
	S32LDDV	xr2, s0, t3, 2
	S32LDDV	xr3, s0, t4, 2
	S32LDDV	xr4, s0, t5, 2
	S32LDDV	xr5, s1, v1, 2
	S32LDDV	xr6, s1, v0, 2
	S32LDDV	xr8, s3, t1, 2
	S32LDDV	xr1, s3, t0, 2
	S32SFL	xr2, xr7, xr2, xr7, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	S32SFL	xr1, xr8, xr1, xr8, ptn3
	D32ACC	xr5, xr4, xr3, xr0, SS
	D32ACC	xr3, xr2, xr7, xr0, SS
	D32ACC	xr6, xr1, xr8, xr0, SS
	S32SFL	xr3, xr5, xr3, xr5, ptn3
	S32STD	xr3, a0, 24
	S32STD	xr5, a1, 24
	lbu	t0, 18(a2)
	lbu	t1, 18(a3)
	lbu	v0, 19(a2)
	lbu	v1, 19(a3)
	lbu	t5, 20(a2)
	lbu	t4, 20(a3)
	S32LDDV	xr5, s2, t0, 2
	S32LDDV	xr3, s2, t1, 2
	S32LDDV	xr1, s0, v0, 2
	S32LDDV	xr7, s0, v1, 2
	prepare	28(s7)
	S32LDDV	xr2, s0, t5, 2
	S32LDDV	xr4, s0, t4, 2
	S32SFL	xr3, xr5, xr3, xr5, ptn3
	S32SFL	xr7, xr1, xr7, xr1, ptn3
	S32SFL	xr4, xr2, xr4, xr2, ptn3
	D32ADD	xr3, xr8, xr3, xr0, AA
	D32ACC	xr5, xr7, xr1, xr0, SS
	D32ACC	xr1, xr4, xr2, xr0, SS
	S32SFL	xr6, xr3, xr6, xr3, ptn3
	S32SFL	xr5, xr1, xr5, xr1, ptn3
	S32STD	xr6, a0, 28
	S32STD	xr3, a1, 28
	S32STD	xr5, a0, 32
	S32STD	xr1, a1, 32
	lbu	t4, 21(a2)
	lbu	t5, 21(a3)
	lbu	v1, 22(a2)
	lbu	v0, 22(a3)
	lbu	t1, 23(a2)
	lbu	t0, 23(a3)
	lbu	t3, 24(a2)
	lbu	t2, 24(a3)
	S32LDDV	xr1, s0, t4, 2
	S32LDDV	xr5, s0, t5, 2
	S32LDDV	xr3, s0, v1, 2
	S32LDDV	xr6, s0, v0, 2
	S32LDDV	xr2, s1, t1, 2
	S32LDDV	xr4, s1, t0, 2
	S32LDDV	xr7, s3, t3, 2
	S32LDDV	xr8, s3, t2, 2
	prepare	28(s6)
	S32SFL	xr5, xr1, xr5, xr1, ptn3
	S32SFL	xr6, xr3, xr6, xr3, ptn3
	S32SFL	xr4, xr2, xr4, xr2, ptn3
	S32SFL	xr8, xr7, xr8, xr7, ptn3
	D32ACC	xr2, xr6, xr3, xr0, SS
	D32ACC	xr3, xr5, xr1, xr0, SS
	D32ACC	xr4, xr8, xr7, xr0, SS
	S32SFL	xr3, xr2, xr3, xr2, ptn3
	S32STD	xr3, a0, 36
	S32STD	xr2, a1, 36
	lbu	t2, 25(a2)
	lbu	t3, 25(a3)
	lbu	t0, 26(a2)
	lbu	t1, 26(a3)
	lbu	v0, 27(a2)
	lbu	v1, 27(a3)
	S32LDDV	xr2, s2, t2, 2
	S32LDDV	xr3, s2, t3, 2
	S32LDDV	xr8, s0, t0, 2
	S32LDDV	xr1, s0, t1, 2
	S32LDDV	xr5, s0, v0, 2
	S32LDDV	xr6, s0, v1, 2
	S32SFL	xr3, xr2, xr3, xr2, ptn3
	S32SFL	xr1, xr8, xr1, xr8, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	D32ADD	xr3, xr7, xr3, xr0, AA
	D32ACC	xr2, xr1, xr8, xr0, SS
	D32ACC	xr8, xr6, xr5, xr0, SS
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr2, xr8, xr2, xr8, ptn3
	prepare	44(s6)
	S32STD	xr4, a0, 40
	S32STD	xr3, a1, 40
	S32STD	xr2, a0, 44
	S32STD	xr8, a1, 44
	pair_end _scale_mxu_7_6, 28, 48

/* a b c d e makes 3/4 a + 1/4 b, 1/2 b + 1/2 c, 1/2 c + 1/2 d, 1/4 d + 3/4 e. */
	pair_start _scale_mxu_5_4, 20, 32
	pair_tables
	pair_loop 20
2:
	fetch	0(t8)
	lbu	v0, 0(a2)
	lbu	v1, 0(a3)
	lbu	t0, 1(a2)
	lbu	t1, 1(a3)
	lbu	t2, 2(a2)
	lbu	t3, 2(a3)
	S32LDDV	xr1, s0, v0, 2
	S32LDDV	xr2, s0, v1, 2
	S32LDDV	xr3, s1, t0, 2
	S32LDDV	xr4, s1, t1, 2
	S32LDDV	xr5, s3, t2, 2
	S32LDDV	xr6, s3, t3, 2
	S32SFL	xr2, xr1, xr2, xr1, ptn3
	S32SFL	xr4, xr3, xr4, xr3, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	D32ACC	xr3, xr2, xr1, xr0, SS
	D32ACC	xr4, xr6, xr5, xr0, SS
	lbu	t3, 3(a2)
	S32SFL	xr3, xr4, xr3, xr4, ptn3
	S32STD	xr3, a0, 0
	S32STD	xr4, a1, 0
	lbu	t2, 3(a3)
	lbu	t1, 4(a2)
	lbu	t0, 4(a3)
	S32LDDV	xr4, s2, t3, 2
	S32LDDV	xr3, s2, t2, 2
	S32LDDV	xr6, s0, t1, 2
	S32LDDV	xr1, s0, t0, 2
	S32SFL	xr3, xr4, xr3, xr4, ptn3
	S32SFL	xr1, xr6, xr1, xr6, ptn3
	D32ADD	xr3, xr5, xr3, xr0, AA
	D32ACC	xr4, xr1, xr6, xr0, SS
	lbu	t0, 5(a2)
	S32SFL	xr3, xr4, xr3, xr4, ptn3
	S32STD	xr3, a0, 4
	S32STD	xr4, a1, 4
	lbu	t1, 5(a3)
	lbu	t2, 6(a2)
	lbu	t3, 6(a3)
	lbu	v1, 7(a2)
	lbu	v0, 7(a3)
	S32LDDV	xr4, s0, t0, 2
	S32LDDV	xr3, s0, t1, 2
	S32LDDV	xr6, s1, t2, 2
	S32LDDV	xr1, s1, t3, 2
	S32LDDV	xr5, s3, v1, 2
	S32LDDV	xr2, s3, v0, 2
	S32SFL	xr3, xr4, xr3, xr4, ptn3
	S32SFL	xr1, xr6, xr1, xr6, ptn3
	S32SFL	xr2, xr5, xr2, xr5, ptn3
	D32ACC	xr6, xr3, xr4, xr0, SS
	D32ACC	xr1, xr2, xr5, xr0, SS
	prepare	28(s6)
	S32SFL	xr6, xr1, xr6, xr1, ptn3
	S32STD	xr6, a0, 8
	S32STD	xr1, a1, 8
	lbu	v0, 8(a2)
	lbu	v1, 8(a3)
	lbu	t3, 9(a2)
	lbu	t2, 9(a3)
	S32LDDV	xr1, s2, v0, 2
	S32LDDV	xr6, s2, v1, 2
	S32LDDV	xr2, s0, t3, 2
	S32LDDV	xr4, s0, t2, 2
	S32SFL	xr6, xr1, xr6, xr1, ptn3
	S32SFL	xr4, xr2, xr4, xr2, ptn3
	D32ADD	xr6, xr5, xr6, xr0, AA
	D32ACC	xr1, xr4, xr2, xr0, SS
	lbu	t2, 10(a2)
	S32SFL	xr6, xr1, xr6, xr1, ptn3
	S32STD	xr6, a0, 12
	S32STD	xr1, a1, 12
	lbu	t3, 10(a3)
	lbu	v1, 11(a2)
	lbu	v0, 11(a3)
	lbu	t1, 12(a2)
	lbu	t0, 12(a3)
	S32LDDV	xr1, s0, t2, 2
	S32LDDV	xr6, s0, t3, 2
	S32LDDV	xr2, s1, v1, 2
	S32LDDV	xr4, s1, v0, 2
	S32LDDV	xr5, s3, t1, 2
	S32LDDV	xr3, s3, t0, 2
	S32SFL	xr6, xr1, xr6, xr1, ptn3
	S32SFL	xr4, xr2, xr4, xr2, ptn3
	S32SFL	xr3, xr5, xr3, xr5, ptn3
	D32ACC	xr2, xr6, xr1, xr0, SS
	prepare	28(s7)
	D32ACC	xr4, xr3, xr5, xr0, SS
	lbu	t0, 13(a2)
	S32SFL	xr2, xr4, xr2, xr4, ptn3
	S32STD	xr2, a0, 16
	S32STD	xr4, a1, 16
	lbu	t1, 13(a3)
	lbu	v0, 14(a2)
	lbu	v1, 14(a3)
	S32LDDV	xr4, s2, t0, 2
	S32LDDV	xr2, s2, t1, 2
	S32LDDV	xr3, s0, v0, 2
	S32LDDV	xr1, s0, v1, 2
	S32SFL	xr2, xr4, xr2, xr4, ptn3
	fetch	0(t9)
	S32SFL	xr1, xr3, xr1, xr3, ptn3
	D32ADD	xr2, xr5, xr2, xr0, AA
	D32ACC	xr4, xr1, xr3, xr0, SS
	lbu	v1, 15(a2)
	S32SFL	xr2, xr4, xr2, xr4, ptn3
	S32STD	xr2, a0, 20
	S32STD	xr4, a1, 20
	lbu	v0, 15(a3)
	lbu	t1, 16(a2)
	lbu	t0, 16(a3)
	lbu	t3, 17(a2)
	lbu	t2, 17(a3)
	S32LDDV	xr4, s0, v1, 2
	S32LDDV	xr2, s0, v0, 2
	S32LDDV	xr3, s1, t1, 2
	S32LDDV	xr1, s1, t0, 2
	S32LDDV	xr5, s3, t3, 2
	S32LDDV	xr6, s3, t2, 2
	S32SFL	xr2, xr4, xr2, xr4, ptn3
	S32SFL	xr1, xr3, xr1, xr3, ptn3
	S32SFL	xr6, xr5, xr6, xr5, ptn3
	D32ACC	xr3, xr2, xr4, xr0, SS
	D32ACC	xr1, xr6, xr5, xr0, SS
	lbu	t2, 18(a2)
	S32SFL	xr3, xr1, xr3, xr1, ptn3
	S32STD	xr3, a0, 24
	S32STD	xr1, a1, 24
	lbu	t3, 18(a3)
	lbu	t0, 19(a2)
	lbu	t1, 19(a3)
	S32LDDV	xr1, s2, t2, 2
	S32LDDV	xr3, s2, t3, 2
	S32LDDV	xr6, s0, t0, 2
	S32LDDV	xr4, s0, t1, 2
	S32SFL	xr3, xr1, xr3, xr1, ptn3
	S32SFL	xr4, xr6, xr4, xr6, ptn3
	D32ADD	xr3, xr5, xr3, xr0, AA
	D32ACC	xr1, xr4, xr6, xr0, SS
	S32SFL	xr3, xr1, xr3, xr1, ptn3
	S32STD	xr3, a0, 28
	S32STD	xr1, a1, 28
	pair_end _scale_mxu_5_4, 20, 32

#endif
