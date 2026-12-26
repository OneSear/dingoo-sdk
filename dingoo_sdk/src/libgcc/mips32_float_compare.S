/*
 * Single-precision comparisons for MIPS32. __lesf2() and __gesf2() return -1, 0 or 1 when a is less than b, equal to it or
 * greater. If one of them is a NaN, __lesf2() returns 1 and __gesf2() -1: every comparison is then false. __eqsf2() only
 * tells whether a and b are equal, by returning 0.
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
#define ra	$31

	.text
	.set	noreorder

	.macro	compare	nan
	sll	t0, a0, 1
	sll	t1, a1, 1
	or	t2, t0, t1
	beqz	t2, 4f			/* two zeros, whatever their signs */
	lui	t3, 0xff00
	sltu	t4, t3, t2
	bnez	t4, 3f			/* maybe a NaN */
	and	t5, a0, a1
1:	bltz	t5, 2f
	slt	v0, a1, a0
	slt	t4, a0, a1
	jr	ra
	subu	v0, v0, t4
2:	slt	t4, a0, a1		/* two negative numbers are in the opposite order */
	jr	ra
	subu	v0, t4, v0
3:	sltu	t0, t3, t0
	sltu	t1, t3, t1
	or	t0, t0, t1
	beqz	t0, 1b
	nop
	jr	ra
	li	v0, \nan
4:	jr	ra
	move	v0, zero
	.endm

/* int __lesf2(float a, float b) */
	.globl	__lesf2
	.globl	__ltsf2
	.globl	__cmpsf2
	.ent	__lesf2
__lesf2:
__ltsf2:
__cmpsf2:
	compare	1
	.end	__lesf2

/* int __gesf2(float a, float b) */
	.globl	__gesf2
	.globl	__gtsf2
	.ent	__gesf2
__gesf2:
__gtsf2:
	compare	-1
	.end	__gesf2

/* int __eqsf2(float a, float b) */
	.globl	__eqsf2
	.globl	__nesf2
	.ent	__eqsf2
__eqsf2:
__nesf2:
	or	t0, a0, a1
	sll	t0, t0, 1
	beqz	t0, 1f			/* two zeros, whatever their signs */
	xor	v0, a0, a1
	bnez	v0, 2f
	lui	t1, 0xff00
	sll	t0, a0, 1
	jr	ra
	sltu	v0, t1, t0		/* a NaN is not equal to itself */
1:	jr	ra
	move	v0, zero
2:	jr	ra
	nop
	.end	__eqsf2

/* int __unordsf2(float a, float b) */
	.globl	__unordsf2
	.ent	__unordsf2
__unordsf2:
	sll	t0, a0, 1
	sll	t1, a1, 1
	lui	t3, 0xff00
	sltu	t0, t3, t0
	sltu	t1, t3, t1
	jr	ra
	or	v0, t0, t1
	.end	__unordsf2
