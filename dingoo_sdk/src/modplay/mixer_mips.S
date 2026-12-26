/*
 * The loops of mixer.c, for MIPS32. They add pairs of samples to the mixing
 * buffer, and return the next position:
 *
 * u32 modplay_add_{mono,stereo}{8,16}(s32 *dest, const void *data, u32 playpos,
 *                         u32 step, int pairs, s32 lvolume, s32 rvolume)
 *
 * On the JZ4740, a multiplication can only start 4 cycles after the previous
 * one, and what it computes, or what is read from memory, can be used after
 * 4 cycles. In this order, no instruction has to wait.
 */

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
#define t7	$15
#define t8	$24
#define t9	$25
#define sp	$29
#define ra	$31

#define MIXER_SHIFT	10

	.text
	.set	noreorder

/* address = the sample at the position a2 */
	.macro	sample_address address, bits
	srl	\address, a2, MIXER_SHIFT
	.if	\bits == 16
	sll	\address, \address, 1
	.endif
	addu	\address, \address, a1
	.endm

	.macro	load value, address, bits
	.if	\bits == 16
	lh	\value, 0(\address)
	.else
	lb	\value, 0(\address)
	.endif
	.endm

	.macro	add_mono bits
	.globl	modplay_add_mono\bits
	.ent	modplay_add_mono\bits
modplay_add_mono\bits:
	lw	t7, 16(sp)
	lw	t8, 20(sp)
	sll	t7, t7, 3
	addu	t7, a0, t7		/* where the loop ends */
1:
	sample_address t0, \bits
	load	t0, t0, \bits
	addu	a2, a2, a3
	sample_address t1, \bits
	load	t1, t1, \bits
	mul	t0, t0, t8
	lw	t2, 0(a0)
	addu	a2, a2, a3
	lw	t3, 4(a0)
	mul	t1, t1, t8
	addu	t2, t2, t0
	addiu	a0, a0, 8
	sw	t2, -8(a0)
	addu	t3, t3, t1
	bne	a0, t7, 1b
	sw	t3, -4(a0)

	jr	ra
	move	v0, a2
	.end	modplay_add_mono\bits
	.endm

	.macro	add_stereo bits
	.globl	modplay_add_stereo\bits
	.ent	modplay_add_stereo\bits
modplay_add_stereo\bits:
	lw	t7, 16(sp)
	lw	t8, 20(sp)
	lw	t9, 24(sp)
	sll	t7, t7, 4
	addu	t7, a0, t7
1:
	sample_address t0, \bits
	load	t0, t0, \bits
	addu	a2, a2, a3
	srl	t1, a2, MIXER_SHIFT
	.if	\bits == 16
	sll	t1, t1, 1
	.endif
	lw	t3, 4(a0)
	mul	v1, t0, t9
	addu	t1, t1, a1
	addu	a2, a2, a3
	load	t1, t1, \bits
	mul	t0, t0, t8
	lw	t5, 12(a0)
	lw	t2, 0(a0)
	addu	t3, t3, v1
	mul	v1, t1, t9
	addiu	a0, a0, 16
	lw	t4, -8(a0)
	addu	t2, t2, t0
	mul	t1, t1, t8
	addu	t5, t5, v1
	sw	t2, -16(a0)
	sw	t3, -12(a0)
	sw	t5, -4(a0)
	addu	t4, t4, t1
	bne	a0, t7, 1b
	sw	t4, -8(a0)

	jr	ra
	move	v0, a2
	.end	modplay_add_stereo\bits
	.endm

	add_mono	8
	add_mono	16
	add_stereo	8
	add_stereo	16
