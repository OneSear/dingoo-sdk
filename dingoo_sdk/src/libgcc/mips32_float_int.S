/*
 * Conversions between integers and single-precision numbers for MIPS32. An integer is rounded to the nearest number, ties to
 * even; a number is rounded towards zero. The numbers that are too large give the greatest integer, or the least one.
 */

#define zero	$0
#define v0	$2
#define a0	$4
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
 * unsigned __fixunssfsi(float a), int __fixsfsi(float a)
 * A negative number gives the same bits with both, and so does a number from 2^31 to 2^32.
 */
	.globl	__fixunssfsi
	.ent	__fixunssfsi
__fixunssfsi:
	bgez	a0, 1f
	li	t4, -1
	.end	__fixunssfsi

	.globl	__fixsfsi
	.ent	__fixsfsi
__fixsfsi:
	move	t4, zero
1:	srl	t1, a0, 23
	andi	t1, t1, 0xff		/* exponent */
	li	t2, 158
	subu	t2, t2, t1		/* bits after the point, once the first bit of the number is bit 31 */
	sll	v0, a0, 8
	lui	t9, 0x8000
	sltiu	t3, t2, 32
	beqz	t3, 2f
	or	v0, v0, t9
	srlv	v0, v0, t2
	sra	t0, a0, 31
	xor	v0, v0, t0
	jr	ra
	subu	v0, v0, t0
2:	bgtz	t2, 3f			/* less than 1 */
	move	v0, zero
	sra	v0, a0, 31
	lui	t0, 0x7fff
	ori	t0, t0, 0xffff
	xor	v0, v0, t0
	movn	v0, t4, t4
3:	jr	ra
	nop
	.end	__fixsfsi

/* float __floatunsisf(unsigned int a), float __floatsisf(int a) */
	.globl	__floatunsisf
	.ent	__floatunsisf
__floatunsisf:
	move	t0, zero
	b	1f
	move	v0, a0
	.end	__floatunsisf

	.globl	__floatsisf
	.ent	__floatsisf
__floatsisf:
	sra	t0, a0, 31
	xor	v0, a0, t0
	subu	v0, v0, t0
1:	clz	t1, v0
	beqz	a0, 1f
	sllv	v0, v0, t1
	sll	t2, v0, 24		/* the bits to round off */
	li	t3, 157
	subu	t3, t3, t1		/* exponent minus one, since the implicit bit adds one to it */
	sll	t3, t3, 23
	beqz	t2, 2f
	srl	v0, v0, 8
	lui	t9, 0x8000
	andi	t4, v0, 1
	subu	t4, t9, t4
	sltu	t4, t4, t2		/* more than half, or half and odd */
	addu	v0, v0, t4
2:	addu	v0, v0, t3
	sll	t0, t0, 31
	jr	ra
	or	v0, v0, t0
1:	jr	ra
	nop
	.end	__floatsisf
