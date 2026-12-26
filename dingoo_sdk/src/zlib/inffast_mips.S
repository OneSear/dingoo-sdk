/*
 * int inflate_fast_mips(z_streamp strm, unsigned start, unsigned length)
 *
 * The loop of inflate_fast() for MIPS32, see inffast.c. length is what is left of a match, or zero. Returns why it
 * stopped:
 *   0  not enough input
 *   1  end of block
 *   2  no room for the end of a match, that is in the state
 *   3  invalid literal/length code
 *   4  invalid distance code
 *   5  distance too far back
 *   6  no room for a literal, that is in the state
 *
 * A value read from memory can only be used after four cycles: something else is done meanwhile, often for the next
 * symbol.
 */

#if defined(__mips__)

#define zero	$0
#define at	$1
#define v0	$2
#define v1	$3
#define a0	$4
#define a1	$5
#define a2	$6
#define a3	$7
#define sp	$29
#define ra	$31

#define in	$8	/* t0: next byte of the input to put in hold */
#define out	$9	/* t1 */
#define hold	$10	/* t2: next bits of the input, */
#define bits	$11	/* t3: how many of them, only right in its low five bits, */
#define more	$12	/* t4: or how many after getting some bytes, 24 to 31 */
#define next	$13	/* t5: the four bytes at in */
#define here	$14	/* t6: entry of the table of the literals and lengths */
#define limit	$15	/* t7: below it, two literals fit, and there is enough input for any symbol */
#define lcode	$24	/* t8 */
#define lmask	$25	/* t9 */
#define dcode	$16	/* s0 */
#define dmask	$17	/* s1 */
#define len	$18	/* s2 */
#define dist	$19	/* s3 */
#define from	$20	/* s4 */
#define beg	$21	/* s5: start of the output */
#define outend	$22	/* s6: end of the output */
#define window	$23	/* s7 */
#define towin	$30	/* s8: added to an address before the start of the output, gives the one in the window */
#define whave	$31	/* ra */
#define wsize	$4	/* a0 */

/* Offsets, checked in inffast.c */
#define NEXT_IN		0
#define AVAIL_IN	4
#define NEXT_OUT	12
#define AVAIL_OUT	16
#define STATE		28
#define WSIZE		40
#define WHAVE		44
#define WNEXT		48
#define WINDOW		52
#define HOLD		56
#define BITS		60
#define LENGTH		64
#define OFFSET		68
#define LENCODE		76
#define DISTCODE	80
#define LENBITS		84
#define DISTBITS	88
#define BACK		7108
#define WAS		7112

#ifndef NO_PREF4
#define FETCH(address)	pref	4, address
#else
#define FETCH(address)	nop
#endif

	.text
	.set	noreorder
	.set	noat

	.globl	inflate_fast_mips
	.ent	inflate_fast_mips
inflate_fast_mips:
	lw	v1, STATE(a0)
	addiu	sp, sp, -56
	sw	ra, 52(sp)
	sw	$30, 48(sp)
	sw	$23, 44(sp)
	sw	$22, 40(sp)
	sw	$21, 36(sp)
	sw	$20, 32(sp)
	sw	$19, 28(sp)
	sw	$18, 24(sp)
	sw	$17, 20(sp)
	sw	$16, 16(sp)
	sw	a0, 12(sp)
	sw	zero, 0(sp)		/* the result, when everything is right */
	move	len, a2
	lw	in, NEXT_IN(a0)
	lw	v0, AVAIL_IN(a0)
	lw	out, NEXT_OUT(a0)
	lw	outend, AVAIL_OUT(a0)
	lwl	next, 3(in)
	addu	v0, in, v0
	addiu	v0, v0, -11
	sw	v0, 8(sp)		/* there is enough input for any symbol while in is below */
	lwr	next, 0(in)
	subu	a1, a1, outend
	subu	beg, out, a1
	addu	outend, out, outend
	lw	towin, WNEXT(v1)
	lw	window, WINDOW(v1)
	lw	wsize, WSIZE(v1)
	lw	whave, WHAVE(v1)
	lw	lmask, LENBITS(v1)
	lw	dmask, DISTBITS(v1)
	movz	window, beg, window	/* no window yet: any address, whave is null */
	addu	towin, towin, window
	subu	towin, towin, beg
	li	a2, 1
	sllv	lmask, a2, lmask
	addiu	lmask, lmask, -1
	sllv	dmask, a2, dmask
	addiu	dmask, dmask, -1
	lw	lcode, LENCODE(v1)
	lw	dcode, DISTCODE(v1)
	lw	bits, BITS(v1)
	lw	hold, HOLD(v1)
	bnez	len, .Lpending
	move	limit, zero

	/* Bytes for hold, then the entry of the next symbol */
.Lrefill:
	sllv	v1, next, bits
	ori	more, bits, 24
	or	hold, hold, v1
	subu	v0, more, bits
	srl	v0, v0, 3
	addu	in, in, v0
	lwl	next, 3(in)
	and	v1, hold, lmask
	sll	v1, v1, 2
	addu	v1, v1, lcode
	lw	here, 0(v1)
	lwr	next, 0(in)
.Lcheck:
	sltu	at, out, limit
	bnez	at, .Lliterals
	lw	v0, 8(sp)

	/* A symbol takes two bytes of input at most for each byte of output */
	subu	v0, v0, in
	blez	v0, .Lstop
	addiu	v0, v0, 1
	srl	v0, v0, 1
	addu	limit, out, v0
	addiu	v1, outend, -1
	sltu	at, v1, limit
	movn	limit, v1, at
	sltu	at, out, limit
	bnez	at, .Lliterals
	nop
	lw	v1, 0(sp)
	beq	out, outend, .Lfull
	nop
	srlv	hold, hold, here
	bgez	here, .Llength		/* one byte left */
	subu	bits, more, here
	srl	v0, here, 16
	sb	v0, 0(out)
	b	.Lrefill
	addiu	out, out, 1

	/* No room: one symbol more goes in the state */
.Lfull:
	bnez	v1, .Lstop
	nop
	srlv	hold, hold, here
	bgez	here, .Llength
	subu	bits, more, here
.Lfull_literal:
	lw	a3, 12(sp)
	srl	v0, here, 16
	andi	here, here, 0xff
	nop
	lw	a3, STATE(a3)
	nop
	nop
	nop
	sw	v0, LENGTH(a3)
	sw	here, BACK(a3)
	b	.Lreturn
	li	v0, 6

	/* Two literals */
	.align	3
.Lliterals:
	srlv	hold, hold, here
	bgez	here, .Llength
	subu	bits, more, here
	srl	v0, here, 16
	and	v1, hold, lmask
	sll	v1, v1, 2
	addu	v1, v1, lcode
	lw	here, 0(v1)
	sb	v0, 0(out)
	addiu	out, out, 2
	sltu	at, out, limit
	FETCH(11(in))
	srlv	hold, hold, here
	bgez	here, .Llength_second
	subu	bits, bits, here
	sllv	v1, next, bits
	ori	more, bits, 24
	or	hold, hold, v1
	subu	v0, more, bits
	srl	v0, v0, 3
	addu	in, in, v0
	lwl	next, 3(in)
	and	v1, hold, lmask
	sll	v1, v1, 2
	addu	v1, v1, lcode
	srl	v0, here, 16
	lw	here, 0(v1)
	lwr	next, 0(in)
	bnez	at, .Lliterals
	sb	v0, -1(out)
	b	.Lcheck
	nop

.Llength_second:
	addiu	out, out, -1
.Llength:
	andi	v0, here, 0xef00
	bnez	v0, .Llength_other	/* more than a length without extra bits */
	srl	len, here, 16
.Ldistance:
	FETCH(8(in))
	sllv	v1, next, bits
	ori	more, bits, 24
	or	hold, hold, v1
	subu	v0, more, bits
	and	v1, hold, dmask
	srl	v0, v0, 3
	sll	v1, v1, 2
	addu	in, in, v0
	addu	v1, v1, dcode
	lw	a2, 0(v1)
	lwl	next, 3(in)
	subu	v0, outend, out
	sltu	a3, v0, len
	srl	dist, a2, 16
	lwr	next, 0(in)
	andi	v0, a2, 0x1000
	beqz	v0, .Ldistance_other
	srlv	hold, hold, a2
	subu	bits, more, a2
	srl	v0, a2, 8
.Ldistance_extra:
	andi	v0, v0, 15
	srlv	v1, hold, v0
	subu	bits, bits, v0
	sllv	v0, v1, v0
	xor	v0, v0, hold		/* value of the extra bits */
	addu	dist, dist, v0
	subu	from, out, dist
	bnez	a3, .Lleave
	sltu	at, from, beg
.Lsource:
	bnez	at, .Lwindow
	sllv	v0, next, bits

	/* From the output */
	or	hold, v1, v0
	ori	more, bits, 24
	and	v1, hold, lmask
	subu	v0, more, bits
	sll	v1, v1, 2
	srl	v0, v0, 3
	addu	v1, v1, lcode
	addu	in, in, v0
	lwl	next, 3(in)
	lw	here, 0(v1)
	sltiu	at, dist, 8
	bnez	at, .Lnear
	lwr	next, 0(in)

	/* from is eight bytes before out at least, or anywhere after it in inflateBack() */
.Lcopy:
	sltiu	at, len, 9
	beqz	at, .Lcopy_long
	addu	v1, from, len
	sltiu	at, len, 4
	bnez	at, .Lcopy_three
	addu	a3, out, len
	lwl	v0, 3(from)
	lwl	a2, -1(v1)
	sltu	at, a3, limit
	nop
	lwr	v0, 0(from)
	lwr	a2, -4(v1)
	nop
	nop
	swl	v0, 3(out)
	swr	v0, 0(out)
	swl	a2, -1(a3)
	swr	a2, -4(a3)
	bnez	at, .Lliterals
	move	out, a3
	b	.Lcheck
	nop

.Lcopy_three:
	lbu	v0, 0(from)
	lbu	v1, 1(from)
	lbu	a2, 2(from)
	sltu	at, a3, limit
	sb	v0, 0(out)
	sb	v1, 1(out)
	sb	a2, 2(out)
	bnez	at, .Lliterals
	move	out, a3
	b	.Lcheck
	nop

.Lcopy_long:
	subu	at, from, out
	sltiu	at, at, 8
	bnez	at, .Lbytes
	addu	a3, out, len
	FETCH(-1(v1))
	addiu	len, a3, -8
1:	lwl	v0, 3(from)
	lwl	a2, 7(from)
	addiu	out, out, 8
	addiu	from, from, 8
	lwr	v0, -8(from)
	lwr	a2, -4(from)
	sltu	at, out, len
	nop
	swl	v0, -5(out)
	swr	v0, -8(out)
	swl	a2, -1(out)
	bnez	at, 1b
	swr	a2, -4(out)
	lwl	v0, -5(v1)
	lwl	a2, -1(v1)
	move	out, a3
	sltu	at, out, limit
	lwr	v0, -8(v1)
	lwr	a2, -4(v1)
	nop
	nop
	swl	v0, -5(out)
	swr	v0, -8(out)
	swl	a2, -1(out)
	bnez	at, .Lliterals
	swr	a2, -4(out)
	b	.Lcheck
	nop

	/* Distance below eight */
.Lnear:
	addiu	at, dist, -1
	bnez	at, 3f
	lbu	v0, 0(from)
	sltiu	at, len, 8
	bnez	at, .Lbytes
	addu	a3, out, len
	sll	v1, v0, 8		/* the same byte again */
	or	v0, v0, v1
	sll	v1, v0, 16
	or	v0, v0, v1
	swl	v0, 3(out)
	swr	v0, 0(out)
	li	v1, -4
	addiu	out, out, 4
	and	out, out, v1
	addiu	len, a3, -8
	sltu	at, out, len
	beqz	at, 2f
	nop
1:	sw	v0, 0(out)
	addiu	out, out, 8
	sltu	at, out, len
	bnez	at, 1b
	sw	v0, -4(out)
2:	swl	v0, -5(a3)
	swr	v0, -8(a3)
	swl	v0, -1(a3)
	swr	v0, -4(a3)
	b	.Lcheck
	move	out, a3
3:	sltiu	at, len, 16
	bnez	at, .Lbytes
	sltiu	at, dist, 4
	li	v1, 6			/* after these bytes, the same data is eight bytes before at least */
	move	a2, dist
	movn	a2, v1, at
	subu	len, len, a2
	move	a3, from
1:	lbu	v0, 0(a3)
	addiu	a3, a3, 1
	addiu	a2, a2, -1
	addiu	out, out, 1
	bnez	a2, 1b
	sb	v0, -1(out)
	b	.Lcopy_long
	addu	v1, from, len

.Lbytes:
	lbu	v0, 0(from)
	addiu	from, from, 1
	addiu	len, len, -1
	addiu	out, out, 1
	bnez	len, .Lbytes
	sb	v0, -1(out)
	b	.Lcheck
	nop

.Lwindow:
	subu	a2, beg, from		/* distance back in the window */
	addu	from, from, towin
	sltu	at, from, window
	bnez	at, .Lwindow_end
	or	hold, v1, v0
.Lwindow_copy:
	FETCH(0(from))
	ori	more, bits, 24
	and	v1, hold, lmask
	subu	v0, more, bits
	sll	v1, v1, 2
	srl	v0, v0, 3
	addu	v1, v1, lcode
	addu	in, in, v0
	lwl	next, 3(in)
	lw	here, 0(v1)
	sltu	at, a2, len
	beqz	at, .Lcopy
	lwr	next, 0(in)

	/* Only a2 bytes are there */
.Lsplit:
	subu	len, len, a2
1:	lbu	v1, 0(from)
	addiu	from, from, 1
	addiu	a2, a2, -1
	addiu	out, out, 1
	bnez	a2, 1b
	sb	v1, -1(out)
	addu	v0, window, wsize
	bne	from, v0, 2f
	addu	v0, towin, beg
	subu	a2, v0, window		/* wnext */
	beqz	a2, 2f
	sltu	at, a2, len
	bnez	at, .Lsplit
	move	from, window
	b	3f
	sltiu	at, len, 9
2:	subu	from, out, dist
	sltiu	at, dist, 8
	bnez	at, .Lbytes
	sltiu	at, len, 9
3:	beqz	at, .Lcopy_long
	addu	v1, from, len
	b	.Lbytes
	nop

	/* In the end of the window */
.Lwindow_end:
	sltu	at, whave, a2
	bnez	at, .Ltoo_far
	subu	a2, window, from
	b	.Lwindow_copy
	addu	from, from, wsize

.Llength_other:
	andi	v0, here, 0x1000
	beqz	v0, 1f
	srl	v0, here, 8
	andi	v0, v0, 15
	srlv	v1, hold, v0
	sllv	a2, v1, v0
	xor	a2, a2, hold
	addu	len, len, a2
	subu	bits, bits, v0
	b	.Ldistance
	move	hold, v1
1:	andi	v1, here, 0x6000
	bnez	v1, .Lend_block
	srlv	v1, hold, v0		/* second level */
	sllv	v1, v1, v0
	xor	v1, v1, hold
	addu	v1, v1, len
	sll	v1, v1, 2
	addu	v1, v1, lcode
	andi	a2, here, 0xff
	lw	here, 0(v1)
	addiu	at, out, 1
	sltu	at, at, limit
	nop
	srlv	hold, hold, here
	bgez	here, 2f
	subu	bits, bits, here
	beq	out, outend, 3f
	sllv	v1, next, bits
	ori	more, bits, 24
	or	hold, hold, v1
	subu	v0, more, bits
	srl	v0, v0, 3
	addu	in, in, v0
	lwl	next, 3(in)
	srl	v0, here, 16
	and	v1, hold, lmask
	sll	v1, v1, 2
	addu	v1, v1, lcode
	lw	here, 0(v1)
	addiu	out, out, 1
	sb	v0, -1(out)
	bnez	at, .Lliterals
	lwr	next, 0(in)
	b	.Lcheck
	nop
2:	sllv	v1, next, bits
	ori	more, bits, 24
	or	hold, hold, v1
	subu	v0, more, bits
	srl	v0, v0, 3
	addu	in, in, v0
	lwl	next, 3(in)
	move	bits, more
	addu	here, here, a2		/* bits of the whole code, for BACK */
	nop
	b	.Llength
	lwr	next, 0(in)
3:	b	.Lfull_literal
	addu	here, here, a2

.Ldistance_other:
	andi	v0, a2, 0x4000
	bnez	v0, .Lbad_distance
	subu	bits, more, a2
	andi	v0, a2, 0xff
	sw	v0, 4(sp)
	srl	v0, a2, 8		/* second level */
	srlv	v1, hold, v0
	sllv	v1, v1, v0
	xor	v1, v1, hold
	addu	v1, v1, dist
	sll	v1, v1, 2
	addu	v1, v1, dcode
	lw	a2, 0(v1)
	nop
	nop
	nop
	srlv	hold, hold, a2
	andi	v0, a2, 0x4000
	bnez	v0, .Lbad_distance
	subu	bits, bits, a2
	sllv	v1, next, bits
	ori	more, bits, 24
	or	hold, hold, v1
	subu	v0, more, bits
	srl	v0, v0, 3
	addu	in, in, v0
	lwl	next, 3(in)
	move	bits, more
	srl	dist, a2, 16
	lw	v1, 4(sp)
	lwr	next, 0(in)
	srl	v0, a2, 8
	b	.Ldistance_extra
	addu	a2, a2, v1		/* bits of the whole code, for BACK */

	/* A match that another call has begun */
.Lpending:
	lw	dist, OFFSET(v1)
	subu	a2, outend, out
	sltu	at, a2, len
	move	a3, v1
	subu	from, out, dist
	bnez	at, .Lpart
	move	v1, hold
	b	.Lsource
	sltu	at, from, beg

	/* The match goes past the end of the output: this is only for its beginning */
.Lleave:
	move	hold, v1
	lw	a3, 12(sp)
	andi	v0, here, 0xff
	srl	here, here, 8
	andi	here, here, 15
	lw	a3, STATE(a3)
	addu	v0, v0, here
	andi	at, a2, 0xff
	addu	v0, v0, at
	srl	a2, a2, 8
	andi	a2, a2, 15
	addu	v0, v0, a2
	sw	v0, BACK(a3)
	sw	len, WAS(a3)
	sw	len, LENGTH(a3)
	sw	dist, OFFSET(a3)
	subu	a2, outend, out
	sltiu	at, a2, 3
	bnez	at, .Lreturn
	li	v0, 2
.Lpart:
	li	v0, 2
	subu	len, len, a2
	sw	len, LENGTH(a3)
	move	len, a2
	sw	v0, 0(sp)
	b	.Lsource
	sltu	at, from, beg

.Ltoo_far:
	b	.Lreturn
	li	v0, 5
.Lbad_distance:
	b	.Lreturn
	li	v0, 4
.Lend_block:
	andi	v0, here, 0x2000
	bnez	v0, .Lreturn
	li	v0, 1
	b	.Lreturn
	li	v0, 3
.Lstop:
	move	bits, more
	lw	v0, 0(sp)

	/* Give back the bytes that are still whole in hold */
.Lreturn:
	lw	a0, 12(sp)
	lw	v1, 8(sp)
	andi	bits, bits, 31
	srl	a2, bits, 3
	subu	in, in, a2
	andi	bits, bits, 7
	li	a2, 1
	sllv	a2, a2, bits
	addiu	a2, a2, -1
	and	hold, hold, a2
	addiu	v1, v1, 11
	subu	v1, v1, in
	subu	outend, outend, out
	sw	in, NEXT_IN(a0)
	sw	v1, AVAIL_IN(a0)
	sw	out, NEXT_OUT(a0)
	sw	outend, AVAIL_OUT(a0)
	lw	v1, STATE(a0)
	lw	ra, 52(sp)
	lw	$30, 48(sp)
	lw	$23, 44(sp)
	lw	$22, 40(sp)
	lw	$21, 36(sp)
	lw	$20, 32(sp)
	lw	$19, 28(sp)
	lw	$18, 24(sp)
	lw	$17, 20(sp)
	lw	$16, 16(sp)
	sw	hold, HOLD(v1)
	sw	bits, BITS(v1)
	jr	ra
	addiu	sp, sp, 56
	.end	inflate_fast_mips

#endif
