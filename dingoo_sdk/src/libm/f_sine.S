/*
 * float sinf(float x) and float cosf(float x) for MIPS32. f_trig.c has the same functions in C, for the other processors, and
 * explains the numbers.
 *
 * On the JZ4740 a multiplication takes 4 cycles, and its first 32 bits can only be used 4 cycles after mfhi: the
 * instructions are in the order that puts something useful there.
 */
#ifdef __mips__

#define zero	$0
#define v0	$2
#define v1	$3
#define a0	$4
#define a1	$5
#define a2	$6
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

	.section .text._sinef, "ax", @progbits
	.set	noreorder

/*
 * float _sinef(uint32_t high, uint32_t low, uint32_t sign)
 * Sine of an angle, which is a part of a turn in 1/2^64, with this sign
 */
	.globl	_sinef
	.ent	_sinef
_sinef:
	b	.Lsine_of
	lui	t9, 0x8000
	.end	_sinef

	.globl	cosf
	.ent	cosf
cosf:
	sll	a0, a0, 1
	srl	a0, a0, 1
	b	.Lsine
	lui	t7, 0x4000		/* a quarter of a turn */
	.end	cosf

	.globl	sinf
	.ent	sinf
sinf:
	move	t7, zero
.Lsine:
	/* |x| = m / 2^31 * 2^e. m * 2/pi / 8, in 1/2^61, has 64 bits. */
	lui	t9, 0x8000
	sll	t1, a0, 8
	or	t1, t1, t9
	lui	t3, 0xc9c8
	ori	t3, t3, 0x82a5
	multu	t1, t3
	lui	t2, 0x145f
	ori	t2, t2, 0x306d
	and	a2, a0, t9		/* the sign */
	mfhi	t3
	multu	t1, t2
	sll	a0, a0, 1
	srl	t0, a0, 24
	addiu	t0, t0, -126
	mflo	t4
	mfhi	t1
	sltiu	t5, t0, 8
	beqz	t5, .Lother		/* less than 1/2, or at least 128 */
	addiu	t0, t0, 1
	addu	t4, t4, t3
	sltu	t3, t4, t3
	addu	t1, t1, t3
	subu	t5, zero, t0
	srlv	t3, t4, t5
	sllv	t1, t1, t0
	sllv	a1, t4, t0
	or	a0, t1, t3
	addu	a0, a0, t7

	/* The angle is a0 and a1, and its sign is a2. t9 is 0x80000000. */
.Lsine_of:
	sll	t0, a0, 2		/* r, from the middle of the quadrant, in 1/2^32 quadrant */
	mult	t0, t0
	lui	t1, 0x2000
	addu	t1, a0, t1
	sll	t2, t1, 1		/* bit 31: is it an odd quadrant? */
	mfhi	t3			/* z = r * r, from 0 to 1/4 */
	lui	v0, 0x1
	sra	t4, t0, 31
	and	t1, t1, t9
	srl	t6, t3, 16
	bltz	t2, .Lcosine
	xor	a2, a2, t1

	/* v0 = sine / r, in 1/2^31. Meanwhile, v1 = |r|, with its first bit in bit 31. */
	li	v0, 21233
	mul	v0, t6, v0
	sra	v1, t0, 2
	xor	v1, v1, t4
	xor	a1, a1, t4
	srl	v0, v0, 12
	lui	t1, 0x99
	ori	t1, t1, 0x6543
	subu	v0, t1, v0
	multu	v0, t3
	clz	t8, v1
	sllv	v1, v1, t8
	subu	t5, zero, t8
	mfhi	v0
	srlv	a1, a1, t5
	lui	t1, 0xa33
	ori	t1, t1, 0x5dd4
	subu	v0, t1, v0
	multu	v0, t3
	or	v1, v1, a1
	and	t4, t4, t9
	xor	a2, a2, t4
	mfhi	v0
	lui	t1, 0x52ae
	ori	t1, t1, 0xf396
	li	t5, 128
	subu	v0, t1, v0
	multu	v0, t3
	lui	t1, 0xc90f
	ori	t1, t1, 0xdaa1
	subu	t5, t5, t8
	mfhi	v0
	subu	v0, t1, v0
	multu	v0, v1
	mfhi	v0

	/* v0 * 2^(-29 - t8), rounded to the nearest */
	clz	t0, v0
	sllv	v0, v0, t0
	subu	t5, t5, t0
	srl	v0, v0, 7
	sll	t5, t5, 23
	addiu	v0, v0, 1
	addu	t5, t5, a2
	srl	v0, v0, 1
	jr	ra
	addu	v0, v0, t5

.Lcosine:
	/* v0 = cosine, in 1/2^31 */
	ori	v0, v0, 0xd99f
	mul	v0, t6, v0
	lui	t1, 0x2ab
	ori	t1, t1, 0x89d4
	srl	v0, v0, 12
	subu	v0, t1, v0
	multu	v0, t3
	lui	t1, 0x2078
	ori	t1, t1, 0x3b56
	mfhi	v0
	subu	v0, t1, v0
	multu	v0, t3
	lui	t1, 0x9de9
	ori	t1, t1, 0xe637
	mfhi	v0
	subu	v0, t1, v0
	multu	v0, t3
	lui	t2, 0x3e80
	addu	a2, a2, t2
	addiu	t1, t9, -1
	mfhi	v0
	subu	v0, t1, v0
	srl	v0, v0, 6
	addiu	v0, v0, 1
	srl	v0, v0, 1
	jr	ra
	addu	v0, v0, a2

.Lother:
	/* t0 is the exponent of x - 125: from -10 to 0 if |x| is between 2^-12 and 1/2 */
	addiu	t5, t0, 10
	sltiu	t5, t5, 11
	beqz	t5, .Lcall
	addu	t4, t4, t3
	sltu	t3, t4, t3
	addu	t1, t1, t3
	subu	t2, zero, t0		/* places to the right */
	addiu	t5, t0, 31
	sll	t3, t1, 1
	sllv	t3, t3, t5
	srlv	a1, t4, t2
	srlv	a0, t1, t2
	or	a1, a1, t3
	b	.Lsine_of
	addu	a0, a0, t7

.Lcall:
	srl	a0, a0, 1
	move	a1, a2
	j	_other_sinef
	move	a2, t7
	.end	sinf

#endif
