/*
 * Double-precision addition, subtraction and multiplication for MIPS32, with the results of IEEE 754 (rounded to the
 * nearest, ties to even). Denormals, infinities and NaN, as well as the results that overflow or underflow, are left to
 * the C functions of compiler-rt, __adddf3_ieee() and __muldf3_ieee().
 */

#define zero	$0
#define at	$1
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
#define ra	$31

	.text
	.set	noreorder
	.set	noat

/*
 * double __subdf3(double a, double b), double __adddf3(double a, double b)
 * a is in a1:a0 and b in a3:a2, the result goes to v1:v0.
 *
 * The significand of the smallest number is shifted, then added to the other number as it is, sign and exponent included.
 * If the exponent does not change, the result only has to be rounded.
 */
	.globl	__subdf3
	.ent	__subdf3
__subdf3:
	lui	t9, 0x8000
	xor	a3, a3, t9
	.end	__subdf3

	.globl	__adddf3
	.ent	__adddf3
__adddf3:
	sll	t0, a1, 1
	sll	t1, a3, 1
	sltu	t2, t0, t1
	lui	t9, 0x8000
	bnez	t2, .Ladd_swapped	/* b has the greatest absolute value, or the high words are equal */
	srl	t0, t0, 21		/* exponents */
	srl	t1, t1, 21
	addiu	t3, t0, -56
	sltiu	t3, t3, 1990		/* a is far from the greatest and the smallest exponents, and so is the result */
	beqz	t3, .Ladd_special
	subu	t2, t0, t1		/* what b must be shifted by */
	sltiu	t3, t2, 32
	beqz	t3, .Ladd_far
	sll	t7, a3, 11
	or	t7, t7, t9
	srl	t7, t7, 11		/* significand of b: t7:a2 */
	beqz	t2, .Ladd_same_exponent
	xor	at, a1, a3
	/* b >> shift: t7:t6, followed by the bits that are lost: t8 */
	negu	t3, t2
	sllv	t8, a2, t3
	srlv	t6, a2, t2
	sllv	t5, t7, t3
	or	t6, t6, t5
	bltz	at, .Lsub
	srlv	t7, t7, t2

	/* Same signs */
.Ladd_same_signs:
	addu	v0, a0, t6
	sltu	t5, v0, t6
	addu	v1, a1, t7
	addu	v1, v1, t5
	xor	t5, v1, a1
	srl	t5, t5, 20
	bnez	t5, .Ladd_carry
.Ladd_round:
	srl	t5, t8, 31
	beq	t8, t9, .Ladd_half
	addu	v0, v0, t5
	sltu	t5, v0, t5
	jr	ra
	addu	v1, v1, t5

	/* Rounded up already. This was exactly half: the result must be even. */
.Ladd_half:
	andi	t6, v0, 1
	bnez	t6, 1f			/* it was even */
	sltu	t5, v0, t5
	jr	ra
	addu	v1, v1, t5
1:	jr	ra
	addiu	v0, v0, -1

	/* One bit too many: halve what exceeds the next power of two */
.Ladd_carry:
	andi	t4, v0, 1
	srl	v0, v0, 1
	sll	t5, v1, 31
	or	v0, v0, t5
	srl	t6, a1, 20
	sll	t6, t6, 20
	lui	t5, 0x10
	addu	t6, t6, t5
	subu	t5, v1, t6
	srl	t5, t5, 1
	bnez	t8, 1f
	addu	v1, t6, t5
	and	t4, t4, v0		/* exactly half: the result must be even */
1:	addu	v0, v0, t4
	sltu	t5, v0, t4
	jr	ra
	addu	v1, v1, t5

	/* Different signs */
.Lsub:
	sltu	t5, zero, t8
	negu	t8, t8
	sltu	t4, a0, t6
	subu	v0, a0, t6
	subu	v1, a1, t7
	subu	v1, v1, t4
	sltu	t4, v0, t5
	subu	v0, v0, t5
	subu	v1, v1, t4
	xor	t5, v1, a1
	srl	t5, t5, 20
	beqz	t5, .Ladd_round
	/* The first bit has vanished: the significand is the last 52 bits of v1:v0, and the exponent was decreased */
	sll	t6, v1, 12
	bgez	t6, .Lsub_small
	srl	t6, t6, 12
	addu	v1, v1, t6
	srl	t5, v0, 31
	addu	v1, v1, t5
	lui	t4, 0x10
	subu	v1, v1, t4
	sll	v0, v0, 1
	srl	t5, t8, 31
	or	v0, v0, t5
	b	.Ladd_round
	sll	t8, t8, 1

	/* So have others. Then b was shifted by one bit at most, and nothing has to be rounded. */
.Lsub_small:
	addu	t6, t6, t6
	srl	t5, v0, 31
	or	t6, t6, t5
	sll	v0, v0, 1
	srl	t5, t8, 31
	or	v0, v0, t5		/* the significand is t6:v0 */
.Lsub_normalize:
	srl	t7, a1, 31
	beqz	t6, .Lsub_low
	clz	t2, t6
	addiu	t2, t2, -11
	nor	t3, zero, t2
	sllv	t6, t6, t2
	srl	t5, v0, 1
	srlv	t5, t5, t3
	or	t6, t6, t5
	sllv	v0, v0, t2
1:	addiu	t0, t0, -2		/* the implicit bit adds one to the exponent */
	subu	t0, t0, t2
	sll	t7, t7, 11
	addu	t0, t0, t7
	sll	t0, t0, 20
	jr	ra
	addu	v1, t6, t0
.Lsub_low:
	beqz	v0, .Lsub_zero
	clz	t2, v0
	sllv	v0, v0, t2
	srl	t6, v0, 11
	sll	v0, v0, 21
	b	1b
	addiu	t2, t2, 21
.Lsub_zero:
	jr	ra
	move	v1, zero

	/* The exponents are the same: the bits are not shifted, but a may still be less than b */
.Ladd_same_exponent:
	move	t8, zero
	bgez	at, .Ladd_same_signs
	move	t6, a2
	sll	t5, a1, 12
	srl	t5, t5, 12
	sll	t4, a3, 12
	srl	t4, t4, 12
	sltu	t3, a0, a2
	subu	t5, t5, t4
	subu	t5, t5, t3
	bltz	t5, 1f
	subu	v0, a0, a2
	srl	t6, v0, 31
	addu	t5, t5, t5
	or	t6, t6, t5
	b	.Lsub_normalize
	sll	v0, v0, 1
1:	negu	v0, v0
	sltu	t3, zero, v0
	negu	t5, t5
	subu	t5, t5, t3
	move	a1, a3			/* the sign is that of b */
	srl	t6, v0, 31
	addu	t5, t5, t5
	or	t6, t6, t5
	b	.Lsub_normalize
	sll	v0, v0, 1

	/* The same with b first, up to the shift */
.Ladd_swapped:
	srl	t1, t1, 21
	addiu	t3, t1, -56
	sltiu	t3, t3, 1990
	beqz	t3, .Ladd_special
	subu	t2, t1, t0
	sltiu	t3, t2, 32
	beqz	t3, .Ladd_far_swapped
	sll	t7, a1, 11
	or	t7, t7, t9
	srl	t7, t7, 11
	beqz	t2, .Ladd_swap_same
	xor	at, a1, a3
	negu	t3, t2
	sllv	t8, a0, t3
	srlv	t6, a0, t2
	sllv	t5, t7, t3
	or	t6, t6, t5
	srlv	t7, t7, t2
	move	a0, a2
	move	a1, a3
	bgez	at, .Ladd_same_signs
	move	t0, t1
	b	.Lsub
	nop
.Ladd_swap_same:
	sll	t7, a3, 11
	or	t7, t7, t9
	b	.Ladd_same_exponent
	srl	t7, t7, 11

	/* b is shifted by 32 or more */
.Ladd_far_swapped:
	move	t3, a0
	move	a0, a2
	move	a2, t3
	move	t3, a1
	move	a1, a3
	move	a3, t3
	move	t3, t0
	move	t0, t1
	move	t1, t3
.Ladd_far:
	sltiu	t5, t2, 55
	beqz	t5, .Ladd_tiny
	nor	t3, zero, t2		/* 31 - (shift - 32) */
	sll	t7, a3, 11
	or	t7, t7, t9
	srl	t7, t7, 11
	sll	t8, t7, 1
	sllv	t8, t8, t3
	srlv	t5, a2, t2
	or	t8, t8, t5
	sll	t5, a2, 1
	sllv	t5, t5, t3
	sltu	t5, zero, t5
	or	t8, t8, t5
	srlv	t6, t7, t2
	xor	at, a1, a3
	bgez	at, .Ladd_same_signs
	move	t7, zero
	b	.Lsub
	nop
.Ladd_tiny:
	move	v0, a0
	jr	ra
	move	v1, a1

.Ladd_special:
	sll	t4, a1, 1
	sll	t5, a3, 1
	or	t4, t4, t5
	or	t4, t4, a0
	or	t4, t4, a2
	bnez	t4, 1f
	move	v0, zero
	jr	ra			/* two zeros */
	and	v1, a1, a3
1:	j	__adddf3_ieee
	nop
	.end	__adddf3

/*
 * double __muldf3(double a, double b)
 * With the significands a = a1:a0 << 2 and b = a3:a2 << 10, no sum can overflow, and the first bit of the product is the
 * 21st or the 22nd of its first word:
 *            a.lo * b.lo
 *   + (a.lo * b.hi + a.hi * b.lo) << 32
 *   + a.hi * b.hi << 64
 *
 * The multiplier of the JZ4740 can only start again after 4 cycles, and what it computes takes 4 more cycles to be read:
 * something else is done meanwhile. The sign and the exponent of the result are computed together: the sign is the twelfth
 * bit, and a sum of two signs only keeps its last bit once it is shifted into place. The numbers between 2^-255 and 2^257
 * need no other check than the first.
 */
	.globl	__muldf3
	.ent	__muldf3
__muldf3:
	sll	t4, a2, 10		/* b.lo */
	sll	t5, a0, 2		/* a.lo */
	multu	t5, t4
	lui	t9, 0x8000
	srl	t0, a1, 20		/* signs and exponents */
	srl	t1, a3, 20
	sll	t3, a3, 11
	mfhi	t8
	or	t3, t3, t9
	srl	t3, t3, 1
	srl	t7, a2, 22
	or	t3, t3, t7		/* b.hi */
	multu	t5, t3
	sll	t2, a1, 11
	or	t2, t2, t9
	srl	t2, t2, 9
	srl	t7, a0, 30
	or	t2, t2, t7		/* a.hi */
	maddu	t2, t4
	addiu	t6, t0, -768
	addiu	t7, t1, -768
	or	t6, t6, t7
	andi	t6, t6, 0x600
	bnez	t6, .Lmul_check
	addu	t0, t0, t1
.Lmul_normal:
	mflo	t1
	mfhi	t7
	multu	t2, t3
	addiu	t0, t0, -1024		/* the implicit bit adds one to the exponent */
	addu	t1, t1, t8		/* the bits that are lost, except those of a.lo * b.lo */
	sltu	t5, t1, t8
	mflo	v0
	mfhi	v1
	addu	t7, t7, t5
	srl	t6, t1, 31
	addu	v0, v0, t7
	sltu	t7, v0, t7
	addu	v1, v1, t7
	srl	t5, v1, 21
	bnez	t5, .Lmul_big
	nop
	beq	t1, t9, .Lmul_half
	addu	v0, v0, t6
	sltu	t6, v0, t6
	addu	v1, v1, t6
	sll	t0, t0, 20
	jr	ra
	addu	v1, v1, t0

.Lmul_big:
	andi	t6, v0, 1
	srl	v0, v0, 1
	sll	t5, v1, 31
	or	v0, v0, t5
	beqz	t1, .Lmul_big_half
	srl	v1, v1, 1
1:	addu	v0, v0, t6
	sltu	t6, v0, t6
	addu	v1, v1, t6
	addiu	t0, t0, 1
	sll	t0, t0, 20
	jr	ra
	addu	v1, v1, t0

	/* Exactly half, maybe: a.lo * b.lo tells, and if so the result must be even */
.Lmul_big_half:
	mul	t5, a0, a2
	and	t4, t6, v0
	b	1b
	movz	t6, t4, t5
.Lmul_half:
	subu	v0, v0, t6
	mul	t5, a0, a2
	andi	t4, v0, 1
	movz	t6, t4, t5
	addu	v0, v0, t6
	sltu	t6, v0, t6
	addu	v1, v1, t6
	sll	t0, t0, 20
	jr	ra
	addu	v1, v1, t0

	/* Are the numbers and the result far from the greatest and the smallest exponents? */
.Lmul_check:
	srl	t6, a1, 20
	andi	t6, t6, 0x7ff
	andi	t7, t1, 0x7ff
	addu	t5, t6, t7
	addiu	t6, t6, -1
	addiu	t7, t7, -1
	addiu	t5, t5, -1025
	sltiu	t6, t6, 0x7fe
	sltiu	t7, t7, 0x7fe
	sltiu	t5, t5, 0x7fc
	and	t6, t6, t7
	and	t6, t6, t5
	bnez	t6, .Lmul_normal
	/* A zero times a number is a zero */
	sll	t4, a1, 1
	sll	t5, a3, 1
	or	t2, t4, a0
	beqz	t2, 1f
	lui	t3, 0xffe0
	or	t2, t5, a2
	bnez	t2, 2f
	nop
1:	sltu	t4, t4, t3
	sltu	t5, t5, t3
	and	t4, t4, t5
	beqz	t4, 2f
	xor	v1, a1, a3
	and	v1, v1, t9
	jr	ra
	move	v0, zero
2:	j	__muldf3_ieee
	nop
	.end	__muldf3
