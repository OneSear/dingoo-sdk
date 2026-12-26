/*
 * Divisions of 64-bit integers for MIPS32. The processor divides 32 bits by 32 bits, in one cycle per bit of the quotient or
 * so. When b takes 32 bits, the last word of the quotient is made of two digits of 16 bits: the first 16 bits of b give each
 * of them, 2 too large at most.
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
 * unsigned long long __udivdi3(unsigned long long a, unsigned long long b)
 * a is in a1:a0 and b in a3:a2, the quotient goes to v1:v0. The other functions also use the remainder, left in a1:a0, and
 * they need at and t8 to be kept.
 */
	.globl	__udivdi3
	.ent	__udivdi3
__udivdi3:
.Ludivdi3:
	bnez	a3, .Ldiv_64
	sltu	t0, a1, a2
	bnez	a1, 1f
	move	v1, zero
	divu	zero, a0, a2
	mflo	v0
	jr	ra
	mfhi	a0
1:	bnez	t0, 2f			/* the quotient takes 32 bits */
	srl	t1, a2, 16
	divu	zero, a1, a2
	mflo	v1
	mfhi	a1
2:	bnez	t1, .Ldiv_32
	clz	t3, a2

	/* b takes 16 bits */
	sll	a1, a1, 16
	srl	t2, a0, 16
	or	a1, a1, t2
	divu	zero, a1, a2
	andi	a0, a0, 0xffff
	move	a1, zero
	mfhi	t2
	mflo	v0
	sll	t2, t2, 16
	or	a0, a0, t2
	divu	zero, a0, a2
	sll	v0, v0, 16
	mfhi	a0
	mflo	t2
	jr	ra
	or	v0, v0, t2

	/* b takes 32 bits: shift a and b until the first bit of b is bit 31 */
.Ldiv_32:
	nor	t4, zero, t3
	srl	t5, a0, 1
	srlv	t5, t5, t4
	sllv	a1, a1, t3
	or	a1, a1, t5
	sllv	a0, a0, t3
	sllv	a2, a2, t3
	/* a1:a0 / a2, with a1 < a2: the quotient goes to v0, the remainder to t5 */
	.macro	divide_shifted
	srl	t1, a2, 16
	divu	zero, a1, t1
	andi	t2, a2, 0xffff
	srl	t6, a0, 16
	mflo	v0
	mfhi	t5
	mul	t7, v0, t2
	sll	t5, t5, 16
	or	t5, t5, t6
	sltu	t6, t5, t7
	beqz	t6, 1f
	subu	t5, t5, t7
	addu	t5, t5, a2		/* the digit is too large */
	sltu	t6, t5, a2
	bnez	t6, 1f
	addiu	v0, v0, -1
	addu	t5, t5, a2
	addiu	v0, v0, -1
1:	divu	zero, t5, t1
	andi	t6, a0, 0xffff
	sll	v0, v0, 16
	mflo	t0
	mfhi	t5
	mul	t7, t0, t2
	sll	t5, t5, 16
	or	t5, t5, t6
	sltu	t6, t5, t7
	beqz	t6, 2f
	subu	t5, t5, t7
	addu	t5, t5, a2
	sltu	t6, t5, a2
	bnez	t6, 2f
	addiu	t0, t0, -1
	addu	t5, t5, a2
	addiu	t0, t0, -1
2:
	.endm
	divide_shifted
	or	v0, v0, t0
	srlv	a0, t5, t3
	jr	ra
	move	a1, zero

	/*
	 * b takes more than 32 bits, and the quotient 32 at most. The first 32 bits of b give this quotient or the next one,
	 * and the remainder tells.
	 */
.Ldiv_64:
	sltu	t0, a1, a3
	bnez	t0, .Ldiv_less
	move	v1, zero
	clz	t3, a3
	nor	t4, zero, t3
	srl	t5, a2, 1
	srlv	t5, t5, t4
	sllv	t0, a3, t3
	move	v1, a0			/* a goes to a3:v1, and b to t4:t9 */
	move	t9, a2
	or	a2, t0, t5
	move	t4, a3
	move	a3, a1
	sll	t0, a1, 31
	srl	a0, a0, 1
	or	a0, a0, t0
	srl	a1, a1, 1
	divide_shifted
	or	v0, v0, t0
	nor	t0, zero, t3
	srlv	v0, v0, t0
	sltu	t0, zero, v0
	subu	v0, v0, t0
	multu	v0, t9
	mfhi	t1
	mflo	t0
	mul	t2, v0, t4
	sltu	t5, v1, t0
	subu	a0, v1, t0
	subu	a1, a3, t1
	subu	a1, a1, t5
	subu	a1, a1, t2
	/* is the remainder less than b? */
	sltu	t0, a0, t9
	subu	t1, a0, t9
	subu	t2, a1, t4
	sltu	t5, a1, t4
	bnez	t5, 1f
	sltu	t5, t2, t0
	bnez	t5, 1f
	move	v1, zero
	subu	a1, t2, t0
	move	a0, t1
	jr	ra
	addiu	v0, v0, 1
1:	jr	ra
	move	v1, zero
.Ldiv_less:
	jr	ra
	move	v0, zero
	.end	__udivdi3

/* unsigned long long __umoddi3(unsigned long long a, unsigned long long b) */
	.globl	__umoddi3
	.ent	__umoddi3
__umoddi3:
	move	t8, ra
	bal	.Ludivdi3
	nop
	move	v0, a0
	jr	t8
	move	v1, a1
	.end	__umoddi3

	/* Both numbers without their signs, then the unsigned division */
	.macro	divide_absolute_values
	bgez	a1, 1f
	move	t8, ra
	negu	a0, a0
	sltu	t0, zero, a0
	negu	a1, a1
	subu	a1, a1, t0
1:	bgez	a3, 2f
	nop
	negu	a2, a2
	sltu	t0, zero, a2
	negu	a3, a3
	subu	a3, a3, t0
2:	bal	.Ludivdi3
	nop
	.endm

/* long long __divdi3(long long a, long long b) */
	.globl	__divdi3
	.ent	__divdi3
__divdi3:
	xor	at, a1, a3
	divide_absolute_values
	bgez	at, 1f
	nop
	negu	v0, v0
	sltu	t0, zero, v0
	negu	v1, v1
	subu	v1, v1, t0
1:	jr	t8
	nop
	.end	__divdi3

/* long long __moddi3(long long a, long long b): the remainder has the sign of a */
	.globl	__moddi3
	.ent	__moddi3
__moddi3:
	move	at, a1
	divide_absolute_values
	bgez	at, 1f
	move	v1, a1
	negu	a0, a0
	sltu	t0, zero, a0
	negu	v1, v1
	subu	v1, v1, t0
1:	jr	t8
	move	v0, a0
	.end	__moddi3
