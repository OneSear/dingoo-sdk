/*
 * unsigned long adler32_mips(unsigned long adler, const Bytef *buf, unsigned len)
 * unsigned long adler32_copy(unsigned long adler, const Bytef *buf, unsigned len, Bytef *copy)
 *
 * adler32() for MIPS32, see adler32.c. The second one also copies the bytes: this fills the time that is lost waiting
 * for the memory. The two zones must not overlap.
 *
 * sum1 is the sum of the bytes and sum2 the sum of the values that sum1 takes after each byte. Four bytes are added at
 * a time, in two pairs: low has the sums of the bytes 0 and 2 of the words, high the ones of the bytes 1 and 3, lows and
 * highs the sums of the values that low and high take after each word. A byte 0 counts in sum2 four times for each value
 * of low that has it, a byte 1 once less, a byte 2 twice less and a byte 3 three times less.
 */

#if defined(__mips__) && !defined(NO_ASMADLER)

#define zero	$0
#define at	$1
#define sum1	$2	/* v0 */
#define sum2	$3	/* v1 */
#define line	$4	/* a0: next line to reserve for the copy */
#define buf	$5	/* a1 */
#define len	$6	/* a2 */
#define copy	$7	/* a3 */
#define low	$8	/* t0: bytes 0 and 2 */
#define high	$9	/* t1: bytes 1 and 3 */
#define lows	$10	/* t2: sums of the values of low, for 22 words at most */
#define highs	$11	/* t3 */
#define word0	$12	/* t4 */
#define word1	$13	/* t5 */
#define t6	$14
#define t7	$15
#define rest	$24	/* t8 */
#define mask	$25	/* t9: 0x00ff00ff */
#define ra	$31

#if defined(MPU_JZ4740) && !defined(NO_PREF4)
#define FETCH(address)	pref	4, address
#else
#define FETCH(address)	nop
#endif
#if defined(MPU_JZ4740) && !defined(NO_PREF30)
#define RESERVE(address)	pref	30, address
#else
#define RESERVE(address)	nop
#endif

	.text
	.set	noreorder
	.set	noat

/* Adds the word that is in \word, at \n in the block, and loads the next one */
	.macro	add n, word, next, iscopy
	.if	\iscopy
	.if	\n < 28
	lwl	\next, \n+7(buf)
	.endif
	and	t6, \word, mask
	srl	t7, \word, 8
	sw	\word, \n(copy)
	.if	\n < 28
	lwr	\next, \n+4(buf)
	.endif
	.else
	.if	\n < 28
	lw	\next, \n+4(buf)
	.endif
	and	t6, \word, mask
	srl	t7, \word, 8
	.endif
	and	t7, t7, mask
	addu	low, low, t6
	addu	high, high, t7
	addu	lows, lows, low
	addu	highs, highs, high
	.endm

/* \x modulo 65521, for the most part: 65536 is 15 more */
	.macro	fold x
	srl	t6, \x, 16
	andi	\x, \x, 0xffff
	sll	t7, t6, 4
	subu	t7, t7, t6
	addu	\x, \x, t7
	.endm

	.macro	adler name, iscopy
	.globl	\name
	.ent	\name
\name:
	andi	sum1, $4, 0xffff
	srl	sum2, $4, 16
	li	mask, 0x00ff00ff
	.if	\iscopy
	addiu	line, copy, 31
	srl	line, line, 5
	sll	line, line, 5
	.endif

	/* Bytes, up to a multiple of four */
1:	.if	\iscopy
	andi	at, copy, 3
	.else
	andi	at, buf, 3
	.endif
	beqz	at, .Lchunk\@
	nop
	beqz	len, .Lchunk\@
	nop
	lbu	word0, 0(buf)
	addiu	buf, buf, 1
	addiu	len, len, -1
	.if	\iscopy
	addiu	copy, copy, 1
	addu	sum1, sum1, word0
	sb	word0, -1(copy)
	.else
	nop
	addu	sum1, sum1, word0
	.endif
	b	1b
	addu	sum2, sum2, sum1

	/* 5120 bytes at most, for sum2 to hold in 32 bits */
.Lchunk\@:
	li	at, 5120
	subu	rest, len, at
	sltu	t6, len, at
	movn	rest, zero, t6
	subu	len, len, rest
	sltiu	at, len, 32
	bnez	at, .Ltail\@
	nop

	/* One block of 32 bytes if their number is odd, then two at a time */
.Lblocks\@:
	move	low, zero
	move	high, zero
	move	lows, zero
	move	highs, zero
.Lblock\@:
	.if	\iscopy
	lwl	word0, 3(buf)
	addiu	len, len, -32
	sltiu	at, len, 32
	sll	t6, sum1, 5
	lwr	word0, 0(buf)
	bnez	at, 1f
	addu	sum2, sum2, t6
	FETCH(32(buf))
	RESERVE(0(line))
1:	addiu	line, line, 32
	.else
	lw	word0, 0(buf)
	addiu	len, len, -32
	sltiu	at, len, 32
	sll	t6, sum1, 5
	bnez	at, 1f
	addu	sum2, sum2, t6
	FETCH(32(buf))
1:
	.endif
	add	0, word0, word1, \iscopy
	add	4, word1, word0, \iscopy
	add	8, word0, word1, \iscopy
	add	12, word1, word0, \iscopy
	add	16, word0, word1, \iscopy
	add	20, word1, word0, \iscopy
	add	24, word0, word1, \iscopy
	add	28, word1, word0, \iscopy
	andi	at, len, 32
	.if	\iscopy
	addiu	copy, copy, 32
	.endif
	bnez	at, .Lblock\@
	addiu	buf, buf, 32

	/* sum2 += 4 * (lows + highs) - (bytes 1) - 2 * (bytes 2) - 3 * (bytes 3) */
	andi	t6, lows, 0xffff
	srl	t7, lows, 16
	addu	t6, t6, t7
	andi	t7, highs, 0xffff
	addu	t6, t6, t7
	srl	t7, highs, 16
	addu	t6, t6, t7
	sll	t6, t6, 2
	addu	sum2, sum2, t6
	andi	t6, low, 0xffff
	srl	low, low, 16
	andi	t7, high, 0xffff
	srl	high, high, 16
	addu	sum1, sum1, t6
	addu	sum1, sum1, low
	addu	t7, t7, high
	addu	sum1, sum1, t7
	subu	sum2, sum2, t7
	addu	low, low, high
	sll	low, low, 1
	sltiu	at, len, 32
	beqz	at, .Lblocks\@
	subu	sum2, sum2, low

.Ltail\@:
	addiu	len, len, -4
	bltz	len, 2f
	nop
1:	lbu	word0, 0(buf)
	lbu	word1, 1(buf)
	lbu	t6, 2(buf)
	lbu	t7, 3(buf)
	addiu	len, len, -4
	addu	sum1, sum1, word0
	addu	sum2, sum2, sum1
	addu	sum1, sum1, word1
	addu	sum2, sum2, sum1
	addu	sum1, sum1, t6
	addu	sum2, sum2, sum1
	addu	sum1, sum1, t7
	addu	sum2, sum2, sum1
	.if	\iscopy
	addiu	copy, copy, 4
	sb	word0, -4(copy)
	sb	word1, -3(copy)
	sb	t6, -2(copy)
	sb	t7, -1(copy)
	.endif
	bgez	len, 1b
	addiu	buf, buf, 4
2:	addiu	len, len, 4
	beqz	len, 3f
	nop
1:	lbu	word0, 0(buf)
	addiu	buf, buf, 1
	addiu	len, len, -1
	.if	\iscopy
	addiu	copy, copy, 1
	addu	sum1, sum1, word0
	sb	word0, -1(copy)
	.else
	nop
	addu	sum1, sum1, word0
	.endif
	bnez	len, 1b
	addu	sum2, sum2, sum1

3:	fold	sum1
	fold	sum2
	fold	sum2
	li	at, 65521
	subu	t6, sum1, at
	sltu	t7, sum1, at
	movz	sum1, t6, t7
	subu	t6, sum2, at
	sltu	t7, sum2, at
	movz	sum2, t6, t7
	bnez	rest, .Lchunk\@
	move	len, rest
	sll	sum2, sum2, 16
	jr	ra
	or	sum1, sum1, sum2
	.end	\name
	.endm

	adler	adler32_mips, 0
	adler	adler32_copy, 1

#endif
