/*
 * Double-precision comparisons for MIPS32. __ledf2() and __gedf2() return -1, 0 or 1 when a is less than b, equal to it or
 * greater. If one of them is a NaN, __ledf2() returns 1 and __gedf2() -1: every comparison is then false. __eqdf2() only
 * tells whether a and b are equal, by returning 0.
 */

#define zero	$0
#define v0	$2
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
#define ra	$31

	.text
	.set	noreorder

	/* a is in a1:a0 and b in a3:a2 */
	.macro	compare	nan
	sll	t0, a1, 1
	sll	t1, a3, 1
	or	t2, t0, t1
	lui	t3, 0xffe0
	sltu	t4, t2, t3
	beqz	t4, 3f			/* maybe a NaN */
	and	t5, a1, a3
1:	beq	a1, a3, 5f
	slt	v0, a3, a1
	beqz	t2, 4f			/* maybe two zeros */
	sll	v0, v0, 1
	bltz	t5, 2f
	addiu	v0, v0, -1
	jr	ra
	nop
2:	jr	ra
	negu	v0, v0			/* two negative numbers are in the opposite order */
	/* Different signs, and the first word of both is zero */
4:	or	t4, a0, a2
	bnez	t4, 6f
	addiu	v0, v0, -1
	move	v0, zero
6:	jr	ra
	nop
	/* The first words are the same */
5:	sltu	v0, a2, a0
	sltu	t4, a0, a2
	subu	v0, v0, t4
	sra	t0, a1, 31
	xor	v0, v0, t0
	jr	ra
	subu	v0, v0, t0
3:	sltu	t4, zero, a0
	or	t0, t0, t4		/* above 0xffe00000 for a NaN */
	sltu	t4, zero, a2
	or	t1, t1, t4
	sltu	t0, t3, t0
	sltu	t1, t3, t1
	or	t0, t0, t1
	beqz	t0, 1b
	nop
	jr	ra
	li	v0, \nan
	.endm

/* int __ledf2(double a, double b) */
	.globl	__ledf2
	.globl	__ltdf2
	.globl	__cmpdf2
	.ent	__ledf2
__ledf2:
__ltdf2:
__cmpdf2:
	compare	1
	.end	__ledf2

/* int __gedf2(double a, double b) */
	.globl	__gedf2
	.globl	__gtdf2
	.ent	__gedf2
__gedf2:
__gtdf2:
	compare	-1
	.end	__gedf2

/* int __eqdf2(double a, double b) */
	.globl	__eqdf2
	.globl	__nedf2
	.ent	__eqdf2
__eqdf2:
__nedf2:
	xor	t0, a0, a2
	xor	t1, a1, a3
	or	v0, t0, t1
	beqz	v0, 1f
	or	t2, a1, a3
	/* Different bits: both may still be zeros */
	sll	t2, t2, 1
	or	t2, t2, a0
	or	t2, t2, a2
	jr	ra
	movz	v0, zero, t2
	/* A NaN is not equal to itself */
1:	sll	t0, a1, 1
	sltu	t1, zero, a0
	or	t0, t0, t1
	lui	t3, 0xffe0
	jr	ra
	sltu	v0, t3, t0
	.end	__eqdf2

/* int __unorddf2(double a, double b) */
	.globl	__unorddf2
	.ent	__unorddf2
__unorddf2:
	sll	t0, a1, 1
	sll	t1, a3, 1
	sltu	t2, zero, a0
	sltu	t4, zero, a2
	or	t0, t0, t2
	or	t1, t1, t4
	lui	t3, 0xffe0
	sltu	t0, t3, t0
	sltu	t1, t3, t1
	jr	ra
	or	v0, t0, t1
	.end	__unorddf2
