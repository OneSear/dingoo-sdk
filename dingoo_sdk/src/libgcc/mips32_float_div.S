/*
 * Single-precision division for MIPS32, with the results of IEEE 754 (rounded to the nearest, ties to even). Denormals,
 * infinities and NaN, divisions by zero, as well as the results that overflow or underflow, are left to the C function of
 * compiler-rt, __divsf3_ieee().
 *
 * On the JZ4740 a division takes one cycle for each bit of the quotient: three divisions give 8 bits each, and the last
 * remainder tells how to round. A quotient cannot be exactly halfway between two numbers.
 */

#define zero	$0
#define v0	$2
#define a0	$4
#define a1	$5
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

/* float __divsf3(float a, float b) */
	.globl	__divsf3
	.ent	__divsf3
__divsf3:
	lui	t9, 0x8000
	sll	t4, a0, 8
	sll	t5, a1, 8
	or	t4, t4, t9
	or	t5, t5, t9
	sltu	t7, t4, t5
	xori	t7, t7, 1		/* is the quotient of the significands at least 1? */
	srlv	t4, t4, t7
	srl	t5, t5, 8
	divu	zero, t4, t5
	srl	t0, a0, 23		/* signs and exponents */
	srl	t1, a1, 23
	andi	t2, t0, 0xff		/* exponents */
	andi	t3, t1, 0xff
	subu	t6, t2, t3
	addiu	t2, t2, -1
	addiu	t3, t3, -1
	sltiu	t2, t2, 0xfe
	sltiu	t3, t3, 0xfe
	addiu	t6, t6, 125
	mfhi	t8
	mflo	v0
	sltiu	t6, t6, 252		/* the result is far from the greatest and the smallest exponents */
	and	t2, t2, t3
	sll	t8, t8, 8
	divu	zero, t8, t5
	and	t2, t2, t6
	beqz	t2, .Ldiv_special
	subu	t0, t0, t1
	addu	t0, t0, t7
	addiu	t0, t0, 125		/* the implicit bit adds one to the exponent */
	sll	t0, t0, 23
	sll	v0, v0, 8
	mfhi	t8
	mflo	t3
	sll	t8, t8, 8
	divu	zero, t8, t5
	or	v0, v0, t3
	sll	v0, v0, 8
	mfhi	t8
	mflo	t3
	addu	v0, v0, t0
	sll	t8, t8, 1
	sltu	t8, t5, t8		/* more than half */
	addu	v0, v0, t3
	jr	ra
	addu	v0, v0, t8

	/* A zero divided by a number is a zero */
.Ldiv_special:
	sll	t4, a0, 1
	bnez	t4, 1f
	sll	t5, a1, 1
	beqz	t5, 1f
	lui	t3, 0xff00
	sltu	t3, t3, t5
	bnez	t3, 1f
	xor	v0, a0, a1
	jr	ra
	and	v0, v0, t9
1:	j	__divsf3_ieee
	nop
	.end	__divsf3
