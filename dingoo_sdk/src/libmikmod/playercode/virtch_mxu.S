/*	MikMod sound library
	This file can be redistributed and modified under the same terms as
	virtch.c.

	The most used loop of virtch.c, for the MXU of the JZ4740: see
	dingoo/mxu.h for the macros, and VC1_AddStereo() in virtch_mips.S.

	Two positions are kept in xr1, one in each half: the 15 bits of their
	fraction are the highest ones, and go forward together. A sample is
	(b * f) - (a * (f - 32768)), divided by 32768.
*/
#ifdef MPU_JZ4740

#include <dingoo/mxu.h>

#define FRACBITS	15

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
#define t6	$14
#define t7	$15
#define t8	$24
#define t9	$25
#define sp	$29
#define ra	$31

/* Starts to read a line from memory */
	.macro	fetch address
#ifndef NO_PREF4
	pref	4, \address
#endif
	.endm

	.text
	.set	noreorder

/*	SLONG VC1_AddStereoMXU(SWORD* srce,SLONG* dest,SLONG index,SLONG increment,
	                       SLONG loops,SLONG lvolsel,SLONG rvolsel)
	Each loop makes 4 values, and there is at least one. The mixing buffer is
	32 values larger than what is mixed: the last loops read ahead there. */
	.globl	VC1_AddStereoMXU
	.ent	VC1_AddStereoMXU
	.align	5
VC1_AddStereoMXU:
	lw	t0, 16(sp)
	lw	t1, 20(sp)
	lw	t2, 24(sp)
	sll	t2, t2, 16
	andi	t1, t1, 0xffff
	or	t2, t2, t1
	S32I2M	xr6, t2					// rvolsel, lvolsel
	lui	t2, 0x8000
	ori	t2, t2, 0x8000
	S32I2M	xr5, t2					// -32768
	addu	t2, a2, a3
	sll	t2, t2, 32 - FRACBITS
	sll	t3, a2, 16 - FRACBITS
	andi	t3, t3, 0xffff
	or	t2, t2, t3
	S32I2M	xr1, t2					// fractions of the second and the first value
	sll	t2, a3, 17 - FRACBITS
	andi	t3, t2, 0xffff
	sll	t2, t2, 16
	or	t2, t2, t3
	S32I2M	xr4, t2					// what to add to them
1:
	sra	t4, a2, FRACBITS
	addu	a2, a2, a3
	sra	t5, a2, FRACBITS
	sll	t4, t4, 1
	sll	t5, t5, 1
	addu	t4, t4, a0
	addu	t5, t5, a0
	lwl	t2, 3(t4)
	addu	a2, a2, a3
	lwl	t3, 3(t5)
	sra	t6, a2, FRACBITS
	addu	a2, a2, a3
	sra	t7, a2, FRACBITS
	lwr	t2, 0(t4)
	lwr	t3, 0(t5)
	sll	t6, t6, 1
	sll	t7, t7, 1
	addu	t6, t6, a0
	addu	t7, t7, a0
	lwl	t8, 3(t6)
	lwl	t9, 3(t7)
	S32I2M	xr7, t2
	S32I2M	xr8, t3
	Q16SLR	xr2, xr1, xr0, xr0, 16 - FRACBITS
	S32SFL	xr8, xr8, xr7, xr7, ptn3
	lwr	t8, 0(t6)
	lwr	t9, 0(t7)
	D16MUL	xr10, xr8, xr2, xr9, WW
	Q16ADD	xr3, xr2, xr5, xr0, AA, WW
	S32I2M	xr11, t8
	D16MAC	xr10, xr7, xr3, xr9, SS, WW
	S32I2M	xr12, t9
	Q16ADD	xr1, xr1, xr4, xr0, AA, WW
	Q16SLR	xr2, xr1, xr0, xr0, 16 - FRACBITS
	S32SFL	xr12, xr12, xr11, xr11, ptn3
	D32SARL	xr10, xr10, xr9, FRACBITS
	D16MUL	xr14, xr12, xr2, xr13, WW
	S32LDD	xr9, a1, 8
	S32LDD	xr15, a1, 12
	Q16ADD	xr3, xr2, xr5, xr0, AA, WW
	D16MAC	xr15, xr10, xr6, xr9, AA, HW
	D16MAC	xr14, xr11, xr3, xr13, SS, WW
	S32LDD	xr7, a1, 0
	S32STD	xr15, a1, 12
	D32SARL	xr14, xr14, xr13, FRACBITS
	S32LDD	xr8, a1, 4
	S32LDD	xr11, a1, 16
	S32LDD	xr12, a1, 20
	S32LDD	xr13, a1, 24
	S32LDD	xr15, a1, 28
	D16MAC	xr8, xr10, xr6, xr7, AA, LW
	D16MAC	xr12, xr14, xr6, xr11, AA, LW
	D16MAC	xr15, xr14, xr6, xr13, AA, HW
	S32STD	xr7, a1, 0
	S32STD	xr8, a1, 4
	S32STD	xr9, a1, 8
	Q16ADD	xr1, xr1, xr4, xr0, AA, WW
	addu	a2, a2, a3
	S32STD	xr11, a1, 16
	S32STD	xr12, a1, 20
	S32STD	xr13, a1, 24
	S32STD	xr15, a1, 28
	addiu	t0, t0, -1
	fetch	64(a1)
	bnez	t0, 1b
	addiu	a1, a1, 32
	jr	ra
	move	v0, a2
	.end	VC1_AddStereoMXU

#endif
