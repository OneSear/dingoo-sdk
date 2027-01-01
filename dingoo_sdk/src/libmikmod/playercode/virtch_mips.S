/*	MikMod sound library
	This file can be redistributed and modified under the same terms as
	virtch.c.

	The most used loops of virtch.c, for MIPS32: they add an interpolated
	sample to the mixing buffer, and return the next index.

	The multiplier of the JZ4740 can only start again after 4 cycles. What it
	computes, or what is read from memory, can be used after 4 cycles too: two
	values are made at a time, so that there is always something else to do.
*/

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
#define t8	$24
#define t9	$25
#define sp	$29
#define ra	$31

#define FRACBITS	15
#define FRACMASK	0x7fff

	.text
	.set	noreorder
	.set	noat

/*	SLONG VC1_AddStereo(SWORD* srce,SLONG* dest,SLONG index,SLONG increment,
	                    SLONG pairs,SLONG lvolsel,SLONG rvolsel)
	"pairs" is half the number of values, 1 or more. */
	.globl	VC1_AddStereo
	.ent	VC1_AddStereo
VC1_AddStereo:
	lw	at, 16(sp)
	lw	t8, 20(sp)
	lw	t9, 24(sp)
	sra	v0, a2, FRACBITS
	sll	at, at, 4
	addu	at, a1, at		/* where the loop ends */
	andi	v1, a2, FRACMASK
1:
	addu	a2, a2, a3
	sll	v0, v0, 1
	addu	v0, v0, a0
	lh	t0, 2(v0)
	lh	t1, 0(v0)
	sra	t2, a2, FRACBITS
	andi	t3, a2, FRACMASK
	sll	t2, t2, 1
	subu	t0, t0, t1
	mul	t0, t0, v1
	addu	t2, t2, a0
	lh	t4, 2(t2)
	lh	t5, 0(t2)
	sra	t0, t0, FRACBITS
	addu	t1, t1, t0		/* first value */
	mul	t6, t1, t8
	subu	t4, t4, t5
	lw	v0, 0(a1)
	lw	v1, 4(a1)
	mul	t1, t1, t9
	lw	t0, 8(a1)
	addu	v0, v0, t6
	sw	v0, 0(a1)
	mul	t4, t4, t3
	addu	v1, v1, t1
	sw	v1, 4(a1)
	lw	t1, 12(a1)
	sra	t4, t4, FRACBITS
	addu	t5, t5, t4		/* second value */
	mul	t6, t5, t8
	addu	a2, a2, a3
	addiu	a1, a1, 16
	sra	v0, a2, FRACBITS	/* of the next pair */
	mul	t5, t5, t9
	addu	t0, t0, t6
	sw	t0, -8(a1)
	andi	v1, a2, FRACMASK
	addu	t1, t1, t5
	bne	a1, at, 1b
	sw	t1, -4(a1)

	jr	ra
	move	v0, a2
	.end	VC1_AddStereo

/*	SLONG VC1_AddMono(SWORD* srce,SLONG* dest,SLONG index,SLONG increment,
	                  SLONG pairs,SLONG lvolsel) */
	.globl	VC1_AddMono
	.ent	VC1_AddMono
VC1_AddMono:
	lw	at, 16(sp)
	lw	t8, 20(sp)
	sra	v0, a2, FRACBITS
	andi	v1, a2, FRACMASK
	sll	at, at, 3
	addu	at, a1, at
1:
	addu	a2, a2, a3
	sll	v0, v0, 1
	addu	v0, v0, a0
	lh	t0, 2(v0)
	lh	t1, 0(v0)
	sra	t2, a2, FRACBITS
	andi	t3, a2, FRACMASK
	sll	t2, t2, 1
	subu	t0, t0, t1
	mul	t0, t0, v1
	addu	t2, t2, a0
	lh	t4, 2(t2)
	lh	t5, 0(t2)
	sra	t0, t0, FRACBITS
	addu	t1, t1, t0
	mul	t1, t1, t8
	subu	t4, t4, t5
	lw	v0, 0(a1)
	lw	t0, 4(a1)
	mul	t4, t4, t3
	addu	a2, a2, a3
	addu	v0, v0, t1
	sw	v0, 0(a1)
	sra	t4, t4, FRACBITS
	addu	t5, t5, t4
	mul	t5, t5, t8
	sra	v0, a2, FRACBITS
	andi	v1, a2, FRACMASK
	addiu	a1, a1, 8
	addu	t0, t0, t5
	bne	a1, at, 1b
	sw	t0, -4(a1)

	jr	ra
	move	v0, a2
	.end	VC1_AddMono
