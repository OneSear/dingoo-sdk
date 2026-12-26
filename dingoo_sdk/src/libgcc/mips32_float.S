/*
 * Single-precision addition, subtraction and multiplication for MIPS32, with the results of IEEE 754 (rounded to the
 * nearest, ties to even). Denormals, infinities and NaN, as well as the results that overflow or underflow, are left to
 * the C functions of compiler-rt, __addsf3_ieee() and __mulsf3_ieee().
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
#define t9	$25
#define ra	$31

	.text
	.set	noreorder

/*
 * float __subsf3(float a, float b), float __addsf3(float a, float b)
 *
 * The significand of the smallest number is shifted, then added to the other number as it is, sign and exponent included.
 * If the exponent does not change, the result only has to be rounded.
 */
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
	addiu	t3, t0, -25
	sltiu	t3, t3, 229		/* a is far from the greatest and the smallest exponents, and so is the result */
	beqz	t3, .Ladd_special
	subu	t2, t0, t1
	addiu	t2, t2, -24		/* what b must be shifted by, minus 24: the same as plus 8 for the instructions */
	bgez	t2, .Ladd_far
	lui	t9, 0x8000
	sll	t3, a1, 8
	or	t3, t3, t9		/* significand of b */
	negu	t5, t2
	srlv	t4, t3, t2
	xor	t6, a0, a1
	bltz	t6, .Lsub
	sllv	t3, t3, t5		/* the bits that are lost */

	/* Same signs */
	addu	v0, a0, t4
	xor	t5, v0, a0
	srl	t5, t5, 23
	bnez	t5, .Ladd_carry
.Ladd_round:
	srl	t5, t3, 31
	beq	t3, t9, .Ladd_half
	nop
	jr	ra
	addu	v0, v0, t5

	/* Exactly half: the result must be even */
.Ladd_half:
	andi	t5, v0, 1
	jr	ra
	addu	v0, v0, t5

	/* One bit too many: halve what exceeds the next power of two */
.Ladd_carry:
	srl	t4, a0, 23
	sll	t4, t4, 23
	lui	t5, 0x80
	addu	t4, t4, t5
	subu	t5, v0, t4
	srl	t5, t5, 1
	addu	t4, t4, t5
	bnez	t3, 1f
	andi	t5, v0, 1
	and	t5, t5, t4		/* exactly half: the result must be even */
1:	jr	ra
	addu	v0, t4, t5

	/* Different signs */
.Lsub:
	sltu	t5, zero, t3
	negu	t3, t3
	subu	v0, a0, t4
	subu	v0, v0, t5
	xor	t5, v0, a0
	srl	t5, t5, 23
	beqz	t5, .Ladd_round
	srl	t5, t3, 31

	/* The first bit has vanished: the significand is the last 23 bits of v0, and the exponent was decreased */
	sll	t6, v0, 9
	bgez	t6, .Lsub_small
	srl	t6, t6, 9
	addu	v0, v0, t6
	addu	v0, v0, t5
	lui	t6, 0x80
	subu	v0, v0, t6
	b	.Ladd_round
	sll	t3, t3, 1

	/* So have others. Then b was shifted by one bit at most, and nothing has to be rounded. */
.Lsub_small:
	addu	t6, t6, t6
	addu	t6, t6, t5
	beqz	t6, .Lsub_zero
	clz	t5, t6
	addiu	t5, t5, -8
	addiu	t0, t0, -2		/* the implicit bit adds one to the exponent */
	subu	t0, t0, t5
	sllv	t6, t6, t5
	srl	v0, a0, 31
	sll	v0, v0, 8
	addu	v0, v0, t0
	sll	v0, v0, 23
	jr	ra
	addu	v0, v0, t6
.Lsub_zero:
	jr	ra
	move	v0, zero

	/* b is less than one bit of a, and too small to matter when it is shifted by 26 or more */
.Ladd_far:
	addiu	t2, t2, -2
	bltz	t2, .Ladd_special
	nop
	jr	ra
	move	v0, a0

.Ladd_special:
	sll	t4, a0, 1
	bnez	t4, 1f
	nop
	jr	ra			/* two zeros */
	and	v0, a0, a1
1:	j	__addsf3_ieee
	nop
	.end	__addsf3

/*
 * float __mulsf3(float a, float b)
 *
 * The sign and the exponent of the result are computed together: the sign is the ninth bit, and a sum of two signs only
 * keeps its last bit once it is shifted into place. The numbers between 2^-31 and 2^33 need no other check than the first.
 */
	.globl	__mulsf3
	.ent	__mulsf3
__mulsf3:
	lui	t9, 0x8000
	sll	t4, a0, 8
	sll	t5, a1, 8
	or	t4, t4, t9
	or	t5, t5, t9
	multu	t4, t5
	srl	t7, a0, 23		/* signs and exponents */
	srl	t1, a1, 23
	addiu	t2, t7, -96
	addiu	t3, t1, -96
	or	t2, t2, t3
	mfhi	v0
	andi	t2, t2, 0xc0
	bnez	t2, .Lmul_check
	addu	t7, t7, t1
.Lmul_normal:
	addiu	t7, t7, -128		/* the implicit bit adds one to the exponent */
	srl	t1, v0, 31		/* the first bit of the product is bit 30 or 31 */
	srlv	t2, v0, t1		/* now it is bit 30 */
	andi	t3, t2, 0x7f
	addiu	t3, t3, -0x40
	beqz	t3, .Lmul_half
	addiu	t2, t2, 0x40
	srl	v0, t2, 7
.Lmul_pack:
	addu	t7, t7, t1
	sll	t7, t7, 23
	jr	ra
	addu	v0, v0, t7

	/* Rounded up already. If this was exactly half, the result must be even. */
.Lmul_half:
	mflo	t3
	and	t4, v0, t1
	srl	v0, t2, 7
	or	t3, t3, t4
	sltiu	t3, t3, 1
	nor	t3, t3, zero
	b	.Lmul_pack
	and	v0, v0, t3

	/* Are the numbers and the result far from the greatest and the smallest exponents? */
.Lmul_check:
	srl	t2, a0, 23
	andi	t2, t2, 0xff
	andi	t3, t1, 0xff
	addu	t6, t2, t3
	addiu	t2, t2, -1
	addiu	t3, t3, -1
	addiu	t6, t6, -129
	sltiu	t2, t2, 0xfe
	sltiu	t3, t3, 0xfe
	sltiu	t6, t6, 252
	and	t2, t2, t3
	and	t2, t2, t6
	bnez	t2, .Lmul_normal
	/* A zero times a number is a zero */
	sll	t4, a0, 1
	sll	t5, a1, 1
	beqz	t4, 1f
	lui	t3, 0xff00
	bnez	t5, 2f
	nop
1:	or	t4, t4, t5
	sltu	t4, t4, t3
	beqz	t4, 2f
	xor	v0, a0, a1
	jr	ra
	and	v0, v0, t9
2:	j	__mulsf3_ieee
	nop
	.end	__mulsf3
