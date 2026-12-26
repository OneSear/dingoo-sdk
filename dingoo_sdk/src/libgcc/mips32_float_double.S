/*
 * Conversions between single and double precision for MIPS32, rounded to the nearest, ties to even. Denormals, infinities
 * and NaN, as well as the results that overflow or underflow, are left to the C functions of compiler-rt,
 * __extendsfdf2_ieee() and __truncdfsf2_ieee().
 */

#define zero	$0
#define v0	$2
#define v1	$3
#define a0	$4
#define a1	$5
#define t0	$8
#define t1	$9
#define t2	$10
#define t3	$11
#define t4	$12
#define t9	$25
#define ra	$31

	.text
	.set	noreorder

/* double __extendsfdf2(float a) */
	.globl	__extendsfdf2
	.ent	__extendsfdf2
__extendsfdf2:
	srl	t0, a0, 23
	andi	t0, t0, 0xff
	addiu	t0, t0, -1
	sltiu	t0, t0, 0xfe
	sll	t1, a0, 1
	beqz	t0, 1f
	srl	t1, t1, 4
	lui	t2, (1023 - 127) << 4
	addu	v1, t1, t2
	lui	t9, 0x8000
	and	t9, a0, t9
	or	v1, v1, t9
	jr	ra
	sll	v0, a0, 29
1:	bnez	t1, 2f
	move	v0, zero
	sll	t1, a0, 1
	bnez	t1, 2f
	nop
	jr	ra
	move	v1, a0
2:	j	__extendsfdf2_ieee
	nop
	.end	__extendsfdf2

/* float __truncdfsf2(double a) */
	.globl	__truncdfsf2
	.ent	__truncdfsf2
__truncdfsf2:
	srl	t0, a1, 20
	andi	t0, t0, 0x7ff
	addiu	t0, t0, -(1023 - 127 + 1)
	sltiu	t0, t0, 0xfe
	beqz	t0, 1f
	lui	t9, 0x8000
	sll	v0, a1, 3
	srl	t1, a0, 29
	or	v0, v0, t1
	lui	t2, 0x4000		/* takes 1023 - 127 from the exponent, whose first bits have left the word */
	addu	v0, v0, t2
	sll	t1, a0, 3		/* the bits to round off */
	andi	t2, v0, 1
	subu	t2, t9, t2
	sltu	t2, t2, t1		/* more than half, or half and odd */
	addu	v0, v0, t2
	and	t9, a1, t9
	jr	ra
	or	v0, v0, t9
1:	sll	t1, a1, 1
	or	t1, t1, a0
	bnez	t1, 2f
	nop
	jr	ra
	move	v0, a1
2:	j	__truncdfsf2_ieee
	nop
	.end	__truncdfsf2
