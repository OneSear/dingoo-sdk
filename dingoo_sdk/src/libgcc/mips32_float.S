/*
 * Single-precision addition, subtraction and multiplication for MIPS32, with the results of IEEE 754 (rounded to the
 * nearest, ties to even). Zeros, denormals, infinities and NaN, as well as the results that overflow or underflow, are
 * left to the C functions of compiler-rt, __addsf3_ieee() and __mulsf3_ieee().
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
#define t9	$25
#define ra	$31

	.text
	.set	noreorder

/*
 * Returns the significand in v0, whose first bit is set, the last ones being rounded off. Its exponent minus one is in
 * t0, the sign in t6 and 0x80000000 in t9.
 */
	.macro	round_and_return
	srl	t1, v0, 8
	sll	t2, v0, 24		/* the bits to round off */
	andi	t3, t1, 1
	subu	t3, t9, t3
	sltu	t3, t3, t2		/* more than half, or half and odd */
	sll	t0, t0, 23
	addu	t1, t1, t3
	addu	t1, t1, t0		/* the implicit bit adds one to the exponent */
	jr	ra
	or	v0, t1, t6
	.endm

/* float __subsf3(float a, float b), float __addsf3(float a, float b) */
	.globl	__subsf3
	.ent	__subsf3
__subsf3:
	lui	t9, 0x8000
	xor	a1, a1, t9
	.end	__subsf3

	.globl	__addsf3
	.ent	__addsf3
__addsf3:
	/* a gets the greatest absolute value */
	sll	t0, a0, 1
	sll	t1, a1, 1
	sltu	t2, t0, t1
	move	t3, a0
	movn	a0, a1, t2
	movn	a1, t3, t2
	srl	t0, a0, 23
	srl	t1, a1, 23
	andi	t0, t0, 0xff		/* exponents */
	andi	t1, t1, 0xff
	beqz	t1, .Ladd_special	/* b is a zero or a denormal */
	addiu	t3, t0, -255
	beqz	t3, .Ladd_special	/* a is an infinity or a NaN */
	subu	t2, t0, t1		/* what b must be shifted by */
	sltiu	t3, t2, 26
	beqz	t3, .Ladd_tiny
	lui	t9, 0x8000

	/* The significands take bits 7 to 30 */
	sll	v0, a0, 8
	or	v0, v0, t9
	srl	v0, v0, 1
	sll	t4, a1, 8
	or	t4, t4, t9
	srl	t4, t4, 1
	srlv	t5, t4, t2
	sllv	t3, t5, t2
	xor	t3, t3, t4
	sltu	t3, zero, t3		/* are bits lost? */
	or	t5, t5, t3
	xor	t4, a0, a1
	sra	t4, t4, 31		/* negates b if the signs are different */
	xor	t5, t5, t4
	subu	t5, t5, t4
	addu	v0, v0, t5
	beqz	v0, .Ladd_zero
	clz	t1, v0
	subu	t0, t0, t1		/* exponent minus one */
	blez	t0, .Ladd_special	/* maybe a denormal */
	sltiu	t3, t0, 0xfe
	beqz	t3, .Ladd_special	/* overflow */
	sllv	v0, v0, t1
	and	t6, a0, t9
	round_and_return

.Ladd_tiny:
	jr	ra
	move	v0, a0
.Ladd_zero:
	jr	ra
	nop
.Ladd_special:
	j	__addsf3_ieee
	nop
	.end	__addsf3

/* float __mulsf3(float a, float b) */
	.globl	__mulsf3
	.ent	__mulsf3
__mulsf3:
	lui	t9, 0x8000
	sll	t4, a0, 8
	or	t4, t4, t9
	sll	t5, a1, 8
	or	t5, t5, t9
	multu	t4, t5
	srl	t0, a0, 23
	srl	t1, a1, 23
	andi	t0, t0, 0xff		/* exponents */
	andi	t1, t1, 0xff
	addiu	t2, t0, -1
	addiu	t3, t1, -1
	sltiu	t2, t2, 0xfe
	sltiu	t3, t3, 0xfe
	and	t2, t2, t3
	beqz	t2, .Lmul_special
	addu	t0, t0, t1
	mflo	t3
	mfhi	v0
	xor	t6, a0, a1
	and	t6, t6, t9		/* sign */
	sltu	t3, zero, t3
	or	v0, v0, t3		/* the last bit tells whether others are lost */
	slt	t1, v0, zero
	xori	t1, t1, 1		/* the first bit is bit 30 or 31 */
	sllv	v0, v0, t1
	addiu	t0, t0, -127
	subu	t0, t0, t1		/* exponent minus one */
	sltiu	t3, t0, 0xfe
	beqz	t3, .Lmul_special	/* overflow or underflow */
	nop
	round_and_return
.Lmul_special:
	j	__mulsf3_ieee
	nop
	.end	__mulsf3
