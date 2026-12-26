/*
 * Conversions between integers and double-precision numbers for MIPS32. A number is rounded towards zero. The numbers that
 * are too large give the greatest integer, or the least one.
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

/*
 * unsigned __fixunsdfsi(double a), int __fixdfsi(double a)
 * A negative number gives the same bits with both, and so does a number from 2^31 to 2^32.
 */
	.globl	__fixunsdfsi
	.ent	__fixunsdfsi
__fixunsdfsi:
	bgez	a1, 1f
	li	t4, -1
	.end	__fixunsdfsi

	.globl	__fixdfsi
	.ent	__fixdfsi
__fixdfsi:
	move	t4, zero
1:	srl	t1, a1, 20
	andi	t1, t1, 0x7ff		/* exponent */
	li	t2, 1054
	subu	t2, t2, t1		/* bits after the point, once the first bit of the number is bit 31 */
	sll	v0, a1, 11
	srl	t0, a0, 21
	lui	t9, 0x8000
	or	v0, v0, t0
	sltiu	t3, t2, 32
	beqz	t3, 2f
	or	v0, v0, t9
	srlv	v0, v0, t2
	sra	t0, a1, 31
	xor	v0, v0, t0
	jr	ra
	subu	v0, v0, t0
2:	bgtz	t2, 3f			/* less than 1 */
	move	v0, zero
	sra	v0, a1, 31
	lui	t0, 0x7fff
	ori	t0, t0, 0xffff
	xor	v0, v0, t0
	movn	v0, t4, t4
3:	jr	ra
	nop
	.end	__fixdfsi

/* double __floatunsidf(unsigned int a), double __floatsidf(int a) */
	.globl	__floatunsidf
	.ent	__floatunsidf
__floatunsidf:
	move	t0, zero
	b	1f
	move	v0, a0
	.end	__floatunsidf

	.globl	__floatsidf
	.ent	__floatsidf
__floatsidf:
	sra	t0, a0, 31
	xor	v0, a0, t0
	subu	v0, v0, t0
1:	clz	t1, v0
	beqz	a0, 1f
	sllv	v0, v0, t1
	li	t3, 1053
	subu	t3, t3, t1		/* exponent minus one, since the implicit bit adds one to it */
	sll	t3, t3, 20
	srl	v1, v0, 11
	addu	v1, v1, t3
	sll	t0, t0, 31
	or	v1, v1, t0
	jr	ra
	sll	v0, v0, 21
1:	jr	ra
	move	v1, zero
	.end	__floatsidf
