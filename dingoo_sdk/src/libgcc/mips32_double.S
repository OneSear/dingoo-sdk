/*
 * Double-precision addition, subtraction and multiplication for MIPS32, with the results of IEEE 754 (rounded to the
 * nearest, ties to even). Zeros, denormals, infinities and NaN, as well as the results that overflow or underflow, are
 * left to the C functions of compiler-rt, __adddf3_ieee() and __muldf3_ieee().
 *
 * The multiplier of the JZ4740 can only start again after 4 cycles, and what it computes takes 4 more cycles to be read:
 * something else is done meanwhile.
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
	beq	t0, t1, .Ladd_tie
	sltu	t2, t0, t1		/* |a| < |b| ? */
.Ladd_ordered:
	/* a gets the greatest absolute value */
	move	t3, a0
	movn	a0, a2, t2
	movn	a2, t3, t2
	move	t3, a1
	movn	a1, a3, t2
	movn	a3, t3, t2
	srl	t0, a1, 20
	srl	t1, a3, 20
	andi	t0, t0, 0x7ff		/* exponents */
	andi	t1, t1, 0x7ff
	beqz	t1, .Ladd_special	/* b is a zero or a denormal */
	addiu	t3, t0, -0x7ff
	beqz	t3, .Ladd_special	/* a is an infinity or a NaN */
	subu	t2, t0, t1		/* what b must be shifted by */
	lui	t4, 0x10
	addiu	t5, t4, -1
	and	v1, a1, t5
	and	t7, a3, t5
	or	v1, v1, t4		/* significand of a: v1:a0 */
	or	t7, t7, t4		/* significand of b: t7:a2 */
	sltiu	t3, t2, 32
	beqz	t3, .Ladd_far
	nor	t3, zero, t2		/* 31 - shift */
	/* b >> shift: t7:t6, followed by the bits that are lost: t8 */
	sll	t8, a2, 1
	sllv	t8, t8, t3
	srlv	t6, a2, t2
	sll	t5, t7, 1
	sllv	t5, t5, t3
	or	t6, t6, t5
	srlv	t7, t7, t2
.Ladd_shifted:
	xor	t9, a1, a3
	bltz	t9, .Lsub
	lui	t9, 0x8000

	/* Same signs */
	addu	v0, a0, t6
	sltu	t5, v0, t6
	addu	v1, v1, t7
	addu	v1, v1, t5
	srl	t5, v1, 21
	beqz	t5, .Lround
	addiu	t0, t0, -1		/* the implicit bit will add one to the exponent */
	/* One bit too many */
	sltiu	t3, t0, 0x7fd
	beqz	t3, .Ladd_special	/* overflow */
	andi	t5, t8, 1
	srl	t8, t8, 1
	or	t8, t8, t5
	sll	t5, v0, 31
	or	t8, t8, t5
	srl	v0, v0, 1
	sll	t5, v1, 31
	or	v0, v0, t5
	srl	v1, v1, 1
	addiu	t0, t0, 1

	/* v1:v0 is the significand, t8 the bits that follow it, t0 the exponent minus one */
.Lround:
	andi	t5, v0, 1
	subu	t5, t9, t5
	sltu	t5, t5, t8		/* more than half, or half and odd */
	addu	v0, v0, t5
	sltu	t5, v0, t5
	addu	v1, v1, t5
	sll	t0, t0, 20
	addu	v1, v1, t0
	and	t9, t9, a1
	jr	ra
	or	v1, v1, t9

	/* Different signs */
.Lsub:
	sltu	t5, zero, t8
	negu	t8, t8
	sltu	t4, a0, t6
	subu	v0, a0, t6
	subu	v1, v1, t7
	subu	v1, v1, t4
	sltu	t4, v0, t5
	subu	v0, v0, t5
	subu	v1, v1, t4
	srl	t5, v1, 20
	bnez	t5, .Lround
	addiu	t0, t0, -1
	/* The first bits have vanished */
	beqz	v1, .Ladd_special
	clz	t2, v1
	addiu	t2, t2, -11
	slt	t5, t2, t0		/* a denormal otherwise */
	beqz	t5, .Ladd_special
	negu	t3, t2
	sllv	v1, v1, t2
	srlv	t5, v0, t3
	or	v1, v1, t5
	sllv	v0, v0, t2
	srlv	t5, t8, t3
	or	v0, v0, t5
	sllv	t8, t8, t2
	b	.Lround
	subu	t0, t0, t2

	/* b is shifted by 32 or more */
.Ladd_far:
	sltiu	t5, t2, 64
	beqz	t5, .Ladd_tiny
	sll	t8, t7, 1
	sllv	t8, t8, t3
	srlv	t5, a2, t2
	or	t8, t8, t5
	sll	t5, a2, 1
	sllv	t5, t5, t3
	sltu	t5, zero, t5
	or	t8, t8, t5
	srlv	t6, t7, t2
	b	.Ladd_shifted
	move	t7, zero
.Ladd_tiny:
	li	t8, 1
	move	t6, zero
	b	.Ladd_shifted
	move	t7, zero

.Ladd_tie:
	b	.Ladd_ordered
	sltu	t2, a0, a2

.Ladd_special:
	j	__adddf3_ieee
	nop
	.end	__adddf3

/*
 * double __muldf3(double a, double b)
 * With a = a1:a0 and b = a3:a2, 53 bits each, b being shifted by 10 so that no sum can overflow:
 *            a.lo * b.lo
 *   + (a.lo * b.hi + a.hi * b.lo) << 32
 *   + a.hi * b.hi << 64
 */
	.globl	__muldf3
	.ent	__muldf3
__muldf3:
	srl	t0, a1, 20
	srl	t1, a3, 20
	andi	t0, t0, 0x7ff		/* exponents */
	andi	t1, t1, 0x7ff
	addiu	t2, t0, -1
	addiu	t3, t1, -1
	sltiu	t2, t2, 0x7fe
	sltiu	t3, t3, 0x7fe
	and	t2, t2, t3
	beqz	t2, .Lmul_special
	sll	t4, a2, 10		/* b.lo */
	multu	a0, t4			/* a.lo * b.lo */
	lui	v0, 0x10
	addiu	v1, v0, -1
	and	t3, a3, v1
	mflo	t6			/* only needed to know whether it is zero */
	mfhi	t5
	or	t3, t3, v0
	sll	t3, t3, 10
	srl	t7, a2, 22
	or	t3, t3, t7		/* b.hi, 31 bits */
	multu	a0, t3			/* a.lo * b.hi */
	and	t2, a1, v1
	or	t2, t2, v0		/* a.hi, 21 bits */
	addu	t0, t0, t1
	maddu	t2, t4			/* + a.hi * b.lo */
	addiu	t0, t0, -1024		/* exponent minus one, since the implicit bit will add one to it */
	xor	t8, a1, a3
	lui	t9, 0x8000
	mflo	t1
	mfhi	t7
	multu	t2, t3			/* a.hi * b.hi */
	and	t8, t8, t9		/* sign */
	sltu	t6, zero, t6
	addu	t1, t1, t5
	mflo	v0
	mfhi	v1
	sltu	t5, t1, t5
	addu	t7, t7, t5
	addu	v0, v0, t7
	sltu	t7, v0, t7
	addu	v1, v1, t7		/* the product is v1:v0:t1:t6 */

	/* Its first bit is the 19th or the 20th of v1: it must become the 21st */
	srl	t5, v1, 19
	addu	t0, t0, t5
	li	t2, 2
	subu	t2, t2, t5
	negu	t3, t2
	sllv	v1, v1, t2
	srlv	t5, v0, t3
	or	v1, v1, t5
	sllv	v0, v0, t2
	srlv	t5, t1, t3
	or	v0, v0, t5
	sllv	t1, t1, t2
	or	t1, t1, t6		/* the bits that are lost */
	sltiu	t5, t0, 0x7fe
	beqz	t5, .Lmul_special	/* overflow or underflow */
	andi	t5, v0, 1
	subu	t5, t9, t5
	sltu	t5, t5, t1		/* more than half, or half and odd */
	addu	v0, v0, t5
	sltu	t5, v0, t5
	addu	v1, v1, t5
	sll	t0, t0, 20
	addu	v1, v1, t0
	jr	ra
	or	v1, v1, t8

.Lmul_special:
	j	__muldf3_ieee
	nop
	.end	__muldf3
