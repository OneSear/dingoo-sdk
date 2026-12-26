/*
 * Double-precision division for MIPS32, with the results of IEEE 754 (rounded to the nearest, ties to even). Denormals,
 * infinities and NaN, divisions by zero, as well as the results that overflow or underflow, are left to the C function of
 * compiler-rt, __divdf3_ieee().
 */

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
#define ra	$31

	.text
	.set	noreorder

/*
 * double __divdf3(double a, double b)
 * a is in a1:a0 and b in a3:a2, the result goes to v1:v0. All the shifts below make the significand of a, doubled if it is
 * less than that of b, and that of b take 53 bits.
 *
 * r is 2^63 divided by the first 32 bits of b, right to 28 bits and never too large: 17 bits come from a division, then one
 * step of Newton's method doubles them. This was checked for every value of these 32 bits. Two digits follow:
 *     q1 = a * r, at most 7.5 units too small, and the exact remainder a - q1 * b
 *     q2 = remainder * r, at most 7.2 units too small
 * q1:q2 has 6 bits more than needed. If they do not tell how to round, the second remainder does. A quotient cannot be
 * exactly halfway between two numbers.
 *
 * The numbers between 2^-255 and 2^257 need no other check of their exponents than the first.
 */
	.globl	__divdf3
	.ent	__divdf3
__divdf3:
	lui	t9, 0x8000
	sll	t3, a3, 11
	srl	t4, a2, 21
	or	t3, t3, t9
	or	t3, t3, t4		/* the first 32 bits of b */
	srl	t4, t3, 16
	li	t5, -1
	divu	zero, t5, t4
	srl	t0, a1, 20		/* signs and exponents */
	srl	t1, a3, 20
	addiu	t2, t0, -768
	addiu	t6, t1, -768
	or	t2, t2, t6
	andi	t2, t2, 0x600
	bnez	t2, .Ldiv_check_exponents
	subu	t0, t0, t1
.Ldiv_normal:
	lui	t8, 0x10
	addiu	t5, t8, -1
	and	a1, a1, t5
	and	a3, a3, t5
	or	a1, a1, t8		/* significands */
	or	a3, a3, t8
	sltu	v1, a0, a2
	subu	t1, a1, a3
	subu	t1, t1, v1
	mflo	v0
	srl	t1, t1, 31		/* is a less than b? */
	subu	t0, t0, t1
	nor	t2, t1, zero
	sll	v0, v0, 15
	multu	v0, t3
	srl	t4, a0, 1
	srlv	t4, t4, t2
	sllv	a1, a1, t1
	mfhi	t5
	or	a1, a1, t4
	sllv	a0, a0, t1
	sll	t4, a1, 10
	negu	t5, t5
	multu	v0, t5
	srl	t2, a0, 22
	or	t4, t4, t2		/* the first 32 bits of a */
	sll	t7, a0, 30
	mfhi	t5
	mflo	t6
	srl	a0, a0, 2
	sll	a1, a1, 30
	or	a1, a1, a0
	sll	t5, t5, 1
	srl	t6, t6, 31
	or	v0, t5, t6
	addiu	v0, v0, -4		/* r */
	multu	t4, v0
	addiu	t0, t0, 1022		/* the implicit bit adds one to the exponent */
	sll	t0, t0, 20
	mfhi	v1			/* q1 */
	multu	v1, a2
	sll	t9, v1, 28
	mflo	t4
	mfhi	t5
	mul	t6, v1, a3
	srl	v1, v1, 4
	sltu	t2, t7, t4
	subu	t4, t7, t4
	subu	a1, a1, t5
	subu	a1, a1, t2
	subu	a1, a1, t6		/* the remainder is a1:t4 */
	sll	t5, a1, 8
	srl	t6, t4, 24
	or	t5, t5, t6
	multu	t5, v0
	mfhi	t6			/* q2 */
	addu	t7, t9, t6
	sltu	t5, t7, t6
	addu	v1, v1, t5		/* the quotient is v1:t7 */
	andi	t5, t7, 63
	addiu	t5, t5, -25
	sltiu	t5, t5, 7
	bnez	t5, .Ldiv_check
	addiu	v0, t7, 32
.Ldiv_round:
	sltu	t5, v0, t7
	addu	v1, v1, t5
	srl	v0, v0, 6
	sll	t5, v1, 26
	or	v0, v0, t5
	srl	v1, v1, 6
	jr	ra
	addu	v1, v1, t0

	/* Slightly less than half: is remainder - q2 * b more than what is missing? */
.Ldiv_check:
	andi	t5, t7, 63
	li	t2, 32
	subu	t2, t2, t5
	addu	t2, t2, t6
	multu	t2, a2
	sll	t3, t4, 28
	srl	t4, t4, 4
	sll	a1, a1, 28
	or	a1, a1, t4
	mflo	t4
	mfhi	t5
	mul	t6, t2, a3
	sltu	t2, t3, t4
	subu	a1, a1, t5
	subu	a1, a1, t2
	subu	a1, a1, t6
	bltz	a1, .Ldiv_round
	nop
	b	.Ldiv_round
	addiu	v0, v0, 8

	/* Are the numbers and the result far from the greatest and the smallest exponents? */
.Ldiv_check_exponents:
	srl	t2, a1, 20
	andi	t2, t2, 0x7ff
	andi	t6, t1, 0x7ff
	subu	t7, t2, t6
	addiu	t2, t2, -1
	addiu	t6, t6, -1
	addiu	t7, t7, 1021
	sltiu	t2, t2, 0x7fe
	sltiu	t6, t6, 0x7fe
	sltiu	t7, t7, 0x7fc
	and	t2, t2, t6
	and	t2, t2, t7
	bnez	t2, .Ldiv_normal
	/* A zero divided by a number is a zero */
	sll	t4, a1, 1
	or	t4, t4, a0
	bnez	t4, 1f
	sll	t5, a3, 1
	or	t4, t5, a2
	beqz	t4, 1f
	lui	t3, 0xffe0
	sltu	t3, t5, t3
	beqz	t3, 1f
	xor	v1, a1, a3
	and	v1, v1, t9
	jr	ra
	move	v0, zero
1:	j	__divdf3_ieee
	nop
	.end	__divdf3
