/*
 * void png_read_paeth3_mips(png_bytep row, png_bytep end, png_bytep prev_row)
 * void png_read_paeth4_mips(png_bytep row, png_bytep end, png_bytep prev_row)
 *
 * The Paeth filter of png_read_filter_row() for MIPS32, with three or four bytes per pixel. The rows may have any
 * alignment.
 *
 * a is the pixel on the left, b the one above, c the one above a. The filter adds a to the pixel if b is equal to c,
 * and b if a is equal to b or to c: words do it as long as it lasts. The other pixels are done byte by byte, by a loop
 * that is there twice, as b becomes c for the next pixel.
 */

#if defined(__mips__)

#define zero	$0
#define at	$1
#define sp	$29
#define ra	$31

#define rp	$4	/* a0: end of the pixel */
#define rowend	$5	/* a1 */
#define pp	$6	/* a2: end of the pixel above */

/* Bytes of the pixels; x is the filtered one */
#define a0	$8
#define a1	$9
#define a2	$10
#define a3	$11
#define b0	$12
#define b1	$13
#define b2	$14
#define b3	$15
#define c0	$16
#define c1	$17
#define c2	$18
#define c3	$19
#define x0	$20
#define x1	$21
#define x2	$22
#define x3	$2

/* The same in words. With three bytes per pixel, these are the high ones. */
#define X	$20
#define A	$21
#define B	$23
#define C	$30

#define mask	$31	/* 0xffffff00 */
#define low7	$7	/* 0x7f7f7f7f */
#define high1	$3	/* 0x80808080 */
#define sum	$22
#define t1	$2
#define t2	$24
#define t3	$25

	.text
	.set	noreorder
	.set	noat

/*
 * Filters a byte. t = 3 * c - a - b selects min(a, b) if it is max(a, b) at least, max(a, b) if it is min(a, b) at
 * most, and c otherwise. The result is in a, c is lost.
 */
	.macro	byte xk, ak, bk, ck
	sll	t2, \ck, 1
	addu	t2, t2, \ck
	subu	t2, t2, \ak
	slt	at, \ak, \bk
	move	t3, \bk
	movn	t3, \ak, at
	movn	\ak, \bk, at
	subu	t2, t2, \bk
	slt	at, t2, \ak
	movz	\ck, t3, at
	slt	at, t3, t2
	movz	\ck, \ak, at
	addu	\ak, \xk, \ck
	andi	\ak, \ak, 255
	.endm

/* Filters a pixel, then reads the next one */
	.macro	pixel bpp, b0, b1, b2, b3, b, c0, c1, c2, c3, c
	byte	x0, a0, \b0, \c0
	byte	x1, a1, \b1, \c1
	byte	x2, a2, \b2, \c2
	sb	a0, -\bpp(rp)
	sb	a1, 1-\bpp(rp)
	.if	\bpp == 4
	beq	\b3, \c3, 1f		/* the opacity does not often change */
	addu	t2, a3, x3
	byte	x3, a3, \b3, \c3
	move	t2, a3
1:	andi	a3, t2, 255
	sb	a3, -1(rp)
	.endif
	beq	rp, rowend, .Lend\bpp
	sb	a2, 2-\bpp(rp)
	lwl	\c, \bpp-1(pp)
	lbu	\c0, 0(pp)
	lbu	\c1, 1(pp)
	lbu	\c2, 2(pp)
	lwr	\c, \bpp-4(pp)
	lbu	x0, 0(rp)
	lbu	x1, 1(rp)
	lbu	x2, 2(rp)
	.if	\bpp == 4
	lbu	\c3, 3(pp)
	lbu	x3, 3(rp)
	.else
	and	\c, \c, mask
	.endif
	addiu	rp, rp, \bpp
	.endm

	.macro	paeth name, bpp
	.globl	\name
	.ent	\name
\name:
	addiu	sp, sp, -40
	sw	$16, 0(sp)
	sw	$17, 4(sp)
	sw	$18, 8(sp)
	sw	$19, 12(sp)
	sw	$20, 16(sp)
	sw	$21, 20(sp)
	sw	$22, 24(sp)
	sw	$23, 28(sp)
	sw	$30, 32(sp)
	sw	ra, 36(sp)
	li	mask, 0xffffff00
	li	low7, 0x7f7f7f7f
	nor	high1, low7, zero

	/* First pixel: a and c are zero */
	move	a0, zero
	move	a1, zero
	move	a2, zero
	move	c0, zero
	move	c1, zero
	move	c2, zero
	lbu	b0, 0(pp)
	lbu	b1, 1(pp)
	lbu	b2, 2(pp)
	lbu	x0, 0(rp)
	lbu	x1, 1(rp)
	lbu	x2, 2(rp)
	.if	\bpp == 4
	move	a3, zero
	move	c3, zero
	lbu	b3, 3(pp)
	lbu	x3, 3(rp)
	lwl	B, 3(pp)
	lwr	B, 0(pp)
	.else
	li	B, 1			/* not a pixel: the second one is done by bytes */
	.endif
	addiu	rp, rp, \bpp
	b	.Lbytes\bpp
	addiu	pp, pp, \bpp

.Lwords\bpp:
	lwl	X, \bpp-1(rp)
	lwl	B, \bpp-1(pp)
	addiu	rp, rp, \bpp
	addiu	pp, pp, \bpp
	lwr	X, -4(rp)
	lwr	B, -4(pp)
	.if	\bpp == 4
	nop
	.else
	and	A, A, mask
	.endif
	and	sum, A, low7
	and	t1, X, low7
	.if	\bpp == 3
	and	B, B, mask
	.endif
	bne	B, C, .Ldifferent\bpp
	xor	t2, X, A
.Ladd\bpp:
	addu	sum, sum, t1
	and	t2, t2, high1
	xor	A, sum, t2
	swr	A, -4(rp)
	bne	rp, rowend, .Lwords\bpp
	swl	A, -1(rp)
	b	.Lend\bpp
	nop

.Ldifferent\bpp:
	beq	A, C, 2f
	and	sum, B, low7
	bne	A, B, 3f
	lbu	a0, -2*\bpp(rp)
2:	xor	t2, X, B
	b	.Ladd\bpp
	move	C, B
3:	lbu	a1, 1-2*\bpp(rp)
	lbu	a2, 2-2*\bpp(rp)
	lbu	c0, -2*\bpp(pp)
	lbu	c1, 1-2*\bpp(pp)
	lbu	c2, 2-2*\bpp(pp)
	lbu	b0, -\bpp(pp)
	lbu	b1, 1-\bpp(pp)
	lbu	b2, 2-\bpp(pp)
	lbu	x0, -\bpp(rp)
	lbu	x1, 1-\bpp(rp)
	lbu	x2, 2-\bpp(rp)
	.if	\bpp == 4
	lbu	a3, -5(rp)
	lbu	c3, -5(pp)
	lbu	b3, -1(pp)
	lbu	x3, -1(rp)
	.endif

.Lbytes\bpp:
	pixel	\bpp, b0, b1, b2, b3, B, c0, c1, c2, c3, C
	beq	C, B, .Lsame\bpp
	addiu	pp, pp, \bpp
	pixel	\bpp, c0, c1, c2, c3, C, b0, b1, b2, b3, B
	bne	B, C, .Lbytes\bpp
	addiu	pp, pp, \bpp

.Lsame\bpp:
	addu	a0, a0, x0
	addu	a1, a1, x1
	addu	a2, a2, x2
	sb	a0, -\bpp(rp)
	sb	a1, 1-\bpp(rp)
	sb	a2, 2-\bpp(rp)
	andi	a0, a0, 255
	andi	a1, a1, 255
	andi	a2, a2, 255
	.if	\bpp == 4
	addu	a3, a3, x3
	sb	a3, -1(rp)
	sll	A, a3, 8
	or	A, A, a2
	sll	A, A, 8
	or	A, A, a1
	sll	A, A, 8
	bne	rp, rowend, .Lwords4
	or	A, A, a0
	.else
	sll	A, a2, 8
	or	A, A, a1
	sll	A, A, 8
	or	A, A, a0
	bne	rp, rowend, .Lwords3
	sll	A, A, 8
	.endif

.Lend\bpp:
	lw	$16, 0(sp)
	lw	$17, 4(sp)
	lw	$18, 8(sp)
	lw	$19, 12(sp)
	lw	$20, 16(sp)
	lw	$21, 20(sp)
	lw	$22, 24(sp)
	lw	$23, 28(sp)
	lw	$30, 32(sp)
	lw	ra, 36(sp)
	jr	ra
	addiu	sp, sp, 40
	.end	\name
	.endm

	paeth	png_read_paeth3_mips, 3
	paeth	png_read_paeth4_mips, 4

#endif
