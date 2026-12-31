/*
 * The memory and string functions that the applications call the most, for MIPS32. string.c has the same ones in C, for the
 * other processors.
 *
 * On the JZ4740, a value read from memory can only be used 4 cycles later: these functions read several ones, then use them.
 * They never read outside of the words that hold a part of the buffers or strings.
 */
#ifdef __mips__

#include <dingoo/cache.h>

#define zero	$0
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

	.set	noreorder

	.macro	function name
	.section .text.\name, "ax", @progbits
	.align	4
	.globl	\name
	.type	\name, @function
\name:
	.endm

	.macro	end name
	.size	\name, . - \name
	.endm

/* Reads 32 bytes at a1 */
	.macro	read_words
	lw	t0, 0(a1)
	lw	t1, 4(a1)
	lw	t2, 8(a1)
	lw	t3, 12(a1)
	lw	t4, 16(a1)
	lw	t5, 20(a1)
	lw	t6, 24(a1)
	lw	t7, 28(a1)
	.endm

/* The same thing when a1 is not a multiple of 4 */
	.macro	read_anywhere
	lwl	t0, 3(a1)
	lwl	t1, 7(a1)
	lwl	t2, 11(a1)
	lwl	t3, 15(a1)
	lwl	t4, 19(a1)
	lwl	t5, 23(a1)
	lwl	t6, 27(a1)
	lwl	t7, 31(a1)
	lwr	t0, 0(a1)
	lwr	t1, 4(a1)
	lwr	t2, 8(a1)
	lwr	t3, 12(a1)
	lwr	t4, 16(a1)
	lwr	t5, 20(a1)
	lwr	t6, 24(a1)
	lwr	t7, 28(a1)
	.endm

/* Writes the first 28 bytes at a0 */
	.macro	write_words
	sw	t0, 0(a0)
	sw	t1, 4(a0)
	sw	t2, 8(a0)
	sw	t3, 12(a0)
	sw	t4, 16(a0)
	sw	t5, 20(a0)
	sw	t6, 24(a0)
	.endm

/* Copies blocks of 32 bytes until a1 is t9 */
	.macro	copy_blocks read, prepare=0, fetch=0
1:
#ifndef NO_PREF4
	.if	\fetch
	pref	4, DCACHE_FETCH_AHEAD(a1)
	.endif
#endif
	\read
	addiu	a1, a1, 32
	.if	\prepare
	pref	30, 0(a0)
	.endif
	write_words
	addiu	a0, a0, 32
	bne	a1, t9, 1b
	sw	t7, -4(a0)
	.endm

/*
 * Large copies: the lines of the destination are reserved in the cache, not read from memory, and those of the source are
 * asked for in advance. Goes to the label "small" if a line that would be reserved could still hold bytes to copy.
 * Reserving a line often sends an older one to memory, which keeps only the last row used open in each of its 4 banks of 8 MB:
 * going back and forth between two rows of the same bank would lose time for every line. When the source is too large to be in
 * the cache, the lines are therefore reserved 8 at a time.
 * The number of bytes is in a2, whose last 5 bits then tell how many are left.
 */
	.macro	copy_large read, small
	subu	t8, a1, a0
	sltiu	t8, t8, DCACHE_LINE_SIZE
	bnez	t8, \small
	nop
	\read				/* writes up to 31 bytes twice, to go on from the next line */
	write_words
	sw	t7, 28(a0)
	andi	t8, a0, DCACHE_LINE_SIZE - 1
	addiu	t8, t8, -DCACHE_LINE_SIZE
	subu	a0, a0, t8
	subu	a1, a1, t8
	addu	a2, a2, t8
	srl	t8, a2, 13		/* from half the size of the cache, by groups of 8 lines */
	beqz	t8, 3f
	subu	t8, a1, a0
	sltiu	t8, t8, 8 * DCACHE_LINE_SIZE
	bnez	t8, 3f
	srl	t8, a2, 8
	sll	t8, t8, 8
	addu	t8, a1, t8
	addiu	t8, t8, -256		/* t8 = end of the groups: 256 to 511 bytes are left */
2:	pref	30, 0(a0)
	pref	30, 32(a0)
	pref	30, 64(a0)
	pref	30, 96(a0)
	pref	30, 128(a0)
	pref	30, 160(a0)
	pref	30, 192(a0)
	pref	30, 224(a0)
	addiu	t9, a1, 256
	copy_blocks \read, 0, 1
	bne	a1, t8, 2b
	andi	t9, a2, 255
	addiu	a2, t9, 256
3:	addiu	t9, a2, -DCACHE_FETCH_AHEAD
	srl	t9, t9, 5
	sll	t9, t9, 5
	addu	t9, a1, t9
	copy_blocks \read, 1, 1
	addiu	t9, a1, DCACHE_FETCH_AHEAD
	copy_blocks \read, 1
	.endm

/*
 * void* _memcpy(void* dest, const void* src, size_t length)
 * Returns NULL if one of them is NULL. The copy always goes forwards, and nothing is written over the bytes that are still to
 * be copied when dest is before src: memmove() relies on it.
 */
	function _memcpy
	beqz	a1, .Lcopy_end
	move	v0, a1
	beqz	a0, .Lcopy_end
	move	v0, a0
	sltiu	t8, a2, 16
	beqz	t8, .Lcopy_16
	addu	a3, a1, a2

/* Up to 32 bytes at any addresses: the first ones and the last ones, which may be partly the same. All are read before any is
 * written. */
	sltiu	t8, a2, 8
	bnez	t8, 1f
	addu	t9, a0, a2
	lwl	t0, 3(a1)
	lwl	t1, 7(a1)
	lwl	t2, -5(a3)
	lwl	t3, -1(a3)
	lwr	t0, 0(a1)
	lwr	t1, 4(a1)
	lwr	t2, -8(a3)
	lwr	t3, -4(a3)
	swl	t0, 3(a0)
	swr	t0, 0(a0)
	swl	t1, 7(a0)
	swr	t1, 4(a0)
	swl	t2, -5(t9)
	swr	t2, -8(t9)
	swl	t3, -1(t9)
	jr	ra
	swr	t3, -4(t9)
1:	sltiu	t8, a2, 4
	bnez	t8, 2f
	srl	t8, a2, 1
	lwl	t0, 3(a1)
	lwl	t1, -1(a3)
	lwr	t0, 0(a1)
	lwr	t1, -4(a3)
	swl	t0, 3(a0)
	swr	t0, 0(a0)
	swl	t1, -1(t9)
	jr	ra
	swr	t1, -4(t9)
2:	beqz	a2, .Lcopy_end
	addu	t8, a1, t8
	lbu	t0, 0(a1)
	lbu	t1, 0(t8)
	lbu	t2, -1(a3)
	subu	t8, t8, a1
	addu	t8, a0, t8
	sb	t0, 0(a0)
	sb	t1, 0(t8)
	jr	ra
	sb	t2, -1(t9)
.Lcopy_few:
	lwl	t0, 3(a1)
	lwl	t1, 7(a1)
	lwl	t2, 11(a1)
	lwl	t3, 15(a1)
	lwl	t4, -13(a3)
	lwl	t5, -9(a3)
	lwl	t6, -5(a3)
	lwl	t7, -1(a3)
	lwr	t0, 0(a1)
	lwr	t1, 4(a1)
	lwr	t2, 8(a1)
	lwr	t3, 12(a1)
	lwr	t4, -16(a3)
	lwr	t5, -12(a3)
	lwr	t6, -8(a3)
	lwr	t7, -4(a3)
	swl	t0, 3(a0)
	swr	t0, 0(a0)
	swl	t1, 7(a0)
	swr	t1, 4(a0)
	swl	t2, 11(a0)
	swr	t2, 8(a0)
	swl	t3, 15(a0)
	swr	t3, 12(a0)
	swl	t4, -13(t9)
	swr	t4, -16(t9)
	swl	t5, -9(t9)
	swr	t5, -12(t9)
	swl	t6, -5(t9)
	swr	t6, -8(t9)
	swl	t7, -1(t9)
	jr	ra
	swr	t7, -4(t9)

.Lcopy_16:				/* at least 16 bytes */
	or	t8, a0, a1
	andi	t8, t8, 3
	bnez	t8, .Lcopy_unaligned
	sltiu	t9, a2, 32

.Lcopy_words:				/* t9 = (length < 32) */
	bnez	t9, .Lcopy_rest
	andi	t8, a2, 16
#if DCACHE_PREPARE_MIN < 0x8000
	sltiu	t9, a2, DCACHE_PREPARE_MIN
	beqz	t9, .Lcopy_large
#endif
.Lcopy_small:
	srl	t9, a2, 5
	sll	t9, t9, 5
	addu	t9, a1, t9
	copy_blocks read_words
	andi	t8, a2, 16
.Lcopy_rest:				/* the last 31 bytes at most, t8 = (length & 16) */
	beqz	t8, 1f
	andi	t8, a2, 8
	lw	t0, 0(a1)
	lw	t1, 4(a1)
	lw	t2, 8(a1)
	lw	t3, 12(a1)
	addiu	a1, a1, 16
	sw	t0, 0(a0)
	sw	t1, 4(a0)
	sw	t2, 8(a0)
	sw	t3, 12(a0)
	addiu	a0, a0, 16
1:	beqz	t8, 2f
	andi	t8, a2, 4
	lw	t0, 0(a1)
	lw	t1, 4(a1)
	addiu	a1, a1, 8
	addiu	a0, a0, 8
	sw	t0, -8(a0)
	sw	t1, -4(a0)
2:	beqz	t8, 3f
	andi	a2, a2, 3
	lw	t0, 0(a1)
	addiu	a1, a1, 4
	addiu	a0, a0, 4
	sw	t0, -4(a0)
3:	beqz	a2, .Lcopy_end
	addu	a1, a1, a2		/* only the first bytes of these words are read and written */
	addu	a0, a0, a2
	lwl	t0, -1(a1)
	jr	ra
	swl	t0, -1(a0)
.Lcopy_end:
	jr	ra
	nop

.Lcopy_unaligned:
	sltiu	t9, a2, 33
	bnez	t9, .Lcopy_few
	addu	t9, a0, a2
	xor	t8, a0, a1
	andi	t8, t8, 3
	subu	t3, zero, a0
	beqz	t8, .Lcopy_same
	andi	t3, t3, 3		/* bytes before the first whole word of the destination */
	beqz	t3, 1f
	lwl	t0, 3(a1)
	subu	a2, a2, t3
	lwr	t0, 0(a1)
	addu	a1, a1, t3
	swr	t0, 0(a0)
	addu	a0, a0, t3
1:	sltiu	t9, a2, 32
	bnez	t9, .Lcopy_rest_anywhere
	andi	t8, a2, 16
#if DCACHE_PREPARE_MIN < 0x8000
	sltiu	t9, a2, DCACHE_PREPARE_MIN
	beqz	t9, .Lcopy_large_anywhere
#endif
.Lcopy_small_anywhere:
	srl	t9, a2, 5
	sll	t9, t9, 5
	addu	t9, a1, t9
	copy_blocks read_anywhere
	andi	t8, a2, 16
.Lcopy_rest_anywhere:
	beqz	t8, 1f
	andi	t8, a2, 8
	lwl	t0, 3(a1)
	lwl	t1, 7(a1)
	lwl	t2, 11(a1)
	lwl	t3, 15(a1)
	lwr	t0, 0(a1)
	lwr	t1, 4(a1)
	lwr	t2, 8(a1)
	lwr	t3, 12(a1)
	addiu	a1, a1, 16
	sw	t0, 0(a0)
	sw	t1, 4(a0)
	sw	t2, 8(a0)
	sw	t3, 12(a0)
	addiu	a0, a0, 16
1:	beqz	t8, 2f
	andi	t8, a2, 4
	lwl	t0, 3(a1)
	lwl	t1, 7(a1)
	addiu	a0, a0, 8
	lwr	t0, 0(a1)
	lwr	t1, 4(a1)
	addiu	a1, a1, 8
	sw	t0, -8(a0)
	sw	t1, -4(a0)
2:	beqz	t8, 3f
	andi	a2, a2, 3
	lwl	t0, 3(a1)
	addiu	a0, a0, 4
	lwr	t0, 0(a1)
	addiu	a1, a1, 4
	sw	t0, -4(a0)
3:	beqz	a2, .Lcopy_end
	addu	a1, a1, a2
	addu	a0, a0, a2
	lwl	t0, -1(a1)
	lwr	t0, -4(a1)
	jr	ra
	swl	t0, -1(a0)

.Lcopy_same:				/* both are at the same place in a word */
	lwr	t0, 0(a1)
	subu	a2, a2, t3
	addu	a1, a1, t3
	sltiu	t9, a2, 32
	swr	t0, 0(a0)
	b	.Lcopy_words
	addu	a0, a0, t3

#if DCACHE_PREPARE_MIN < 0x8000
.Lcopy_large:
	copy_large read_words, .Lcopy_small
	b	.Lcopy_rest
	andi	t8, a2, 16
.Lcopy_large_anywhere:
	copy_large read_anywhere, .Lcopy_small_anywhere
	b	.Lcopy_rest_anywhere
	andi	t8, a2, 16
#endif
	end	_memcpy

/*
 * void* _memset(void* dest, int value, size_t length)
 *
 * From 160 bytes, the lines of the cache are reserved instead of being read from memory. Measured for a block which isn't
 * in the cache: 262 cycles instead of 332 for 160 bytes, 295 instead of 482 for 256 bytes and 383 instead of 882 for 512
 * bytes. A block which is in the cache takes 10 to 20 cycles more. Below 160 bytes, there is too little to win. This path
 * needs at least 64 bytes.
 */
#define SET_PREPARE_MIN 152		/* once the first and the last word are written */
	function _memset
	beqz	a0, .Lset_end
	move	v0, a0
	sltiu	t8, a2, 8
	bnez	t8, .Lset_few
	andi	a1, a1, 0xff
	beqz	a1, 1f
	addu	t9, a0, a2
	sll	t0, a1, 8
	or	a1, a1, t0
	sll	t0, a1, 16
	or	a1, a1, t0
1:	swr	a1, 0(a0)		/* up to the end of the first word */
	swl	a1, -1(t9)		/* and from the beginning of the last one */
	ori	a0, a0, 3
	addiu	a0, a0, 1
	addiu	t9, t9, -1
	srl	t9, t9, 2
	sll	t9, t9, 2
	subu	a2, t9, a0
#if DCACHE_PREPARE_MIN < 0x8000
	sltiu	t8, a2, SET_PREPARE_MIN
	beqz	t8, .Lset_large
#endif
	lui	t7, %hi(.Lset_words)
.Lset_rest:				/* 0 to 7 words, then blocks of 8 */
	andi	t8, a2, 28
	addiu	t7, t7, %lo(.Lset_words)
	subu	t7, t7, t8
	jr	t7
	addu	a0, a0, t8
	sw	a1, -28(a0)
	sw	a1, -24(a0)
	sw	a1, -20(a0)
	sw	a1, -16(a0)
	sw	a1, -12(a0)
	sw	a1, -8(a0)
	sw	a1, -4(a0)
.Lset_words:
	beq	a0, t9, .Lset_end
	nop
2:	sw	a1, 0(a0)
	sw	a1, 4(a0)
	sw	a1, 8(a0)
	sw	a1, 12(a0)
	sw	a1, 16(a0)
	sw	a1, 20(a0)
	sw	a1, 24(a0)
	addiu	a0, a0, 32
	bne	a0, t9, 2b
	sw	a1, -4(a0)
.Lset_end:
	jr	ra
	nop

.Lset_few:				/* less than 8 bytes */
	sltiu	t8, a2, 4
	bnez	t8, 3f
	addu	t9, a0, a2
	sll	t0, a1, 8
	or	a1, a1, t0
	sll	t0, a1, 16
	or	a1, a1, t0
	swl	a1, 3(a0)
	swr	a1, 0(a0)
	swl	a1, -1(t9)
	jr	ra
	swr	a1, -4(t9)
3:	beqz	a2, .Lset_end
	srl	t8, a2, 1
	addu	t8, a0, t8
	sb	a1, 0(a0)
	sb	a1, 0(t8)
	jr	ra
	sb	a1, -1(t9)

#if DCACHE_PREPARE_MIN < 0x8000
.Lset_large:				/* reserves the lines in the cache instead of reading them from memory */
	sw	a1, 0(a0)
	sw	a1, 4(a0)
	sw	a1, 8(a0)
	sw	a1, 12(a0)
	sw	a1, 16(a0)
	sw	a1, 20(a0)
	sw	a1, 24(a0)
	sw	a1, 28(a0)
	ori	a0, a0, DCACHE_LINE_SIZE - 1
	addiu	a0, a0, 1
	subu	t8, t9, a0
	srl	t8, t8, 5
	sll	t8, t8, 5
	addu	t8, a0, t8
4:	pref	30, 0(a0)
	sw	a1, 0(a0)
	sw	a1, 4(a0)
	sw	a1, 8(a0)
	sw	a1, 12(a0)
	sw	a1, 16(a0)
	sw	a1, 20(a0)
	sw	a1, 24(a0)
	addiu	a0, a0, 32
	bne	a0, t8, 4b
	sw	a1, -4(a0)
	b	.Lset_rest
	subu	a2, t9, a0
#endif
	end	_memset

/*
 * int memcmp(const void* a, const void* b, size_t length)
 * Returns the difference between the first two bytes that differ.
 */
	function memcmp
	sltiu	t7, a2, 8
	addu	t8, a0, a2
	bnez	t7, .Lcompare_few
	addu	t9, a1, a2
	or	t7, a0, a1
	andi	t7, t7, 3
	bnez	t7, .Lcompare_anywhere
	addiu	t6, t8, -8		/* where the last 8 bytes are */
1:	lw	t0, 0(a0)
	lw	t1, 0(a1)
	lw	t2, 4(a0)
	lw	t3, 4(a1)
	addiu	a0, a0, 8
	bne	t0, t1, .Lcompare_different
	addiu	a1, a1, 8
	bne	t2, t3, .Lcompare_second
	sltu	t7, t6, a0
	beqz	t7, 1b
	nop
.Lcompare_last:
	beq	a0, t8, .Lcompare_end
	move	v0, zero
	move	a0, t6
	addiu	a1, t9, -8
.Lcompare_anywhere:
	lwl	t0, 3(a0)
	lwl	t1, 3(a1)
	lwl	t2, 7(a0)
	lwl	t3, 7(a1)
	lwr	t0, 0(a0)
	lwr	t1, 0(a1)
	lwr	t2, 4(a0)
	lwr	t3, 4(a1)
	addiu	a0, a0, 8
	bne	t0, t1, .Lcompare_different
	addiu	a1, a1, 8
	bne	t2, t3, .Lcompare_second
	sltu	t7, t6, a0
	beqz	t7, .Lcompare_anywhere
	nop
	b	.Lcompare_last
	nop

.Lcompare_second:
	move	t0, t2
	move	t1, t3
.Lcompare_different:			/* two words: the lowest bit that differs is in the first byte that differs */
	xor	t2, t0, t1
	subu	t3, zero, t2
	and	t2, t2, t3
	clz	t2, t2
	andi	t2, t2, 24
	xori	t2, t2, 24
	srlv	t0, t0, t2
	srlv	t1, t1, t2
	andi	t0, t0, 0xff
	andi	t1, t1, 0xff
	jr	ra
	subu	v0, t0, t1

.Lcompare_few:				/* less than 8 bytes */
	sltiu	t7, a2, 4
	bnez	t7, 1f
	move	v0, zero
	lwl	t0, 3(a0)
	lwl	t1, 3(a1)
	lwl	t2, -1(t8)
	lwl	t3, -1(t9)
	lwr	t0, 0(a0)
	lwr	t1, 0(a1)
	lwr	t2, -4(t8)
	lwr	t3, -4(t9)
	bne	t0, t1, .Lcompare_different
	nop
	bne	t2, t3, .Lcompare_second
	nop
	jr	ra
	nop
1:	beqz	a2, .Lcompare_end
	nop
2:	lbu	t0, 0(a0)
	lbu	t1, 0(a1)
	addiu	a0, a0, 1
	addiu	a1, a1, 1
	subu	v0, t0, t1
	bnez	v0, .Lcompare_end
	nop
	bne	a0, t8, 2b
	nop
.Lcompare_end:
	jr	ra
	nop
	end	memcmp

/*
 * The functions below look for a byte in a word x: (x - 0x01010101) & ~x & 0x80808080 has a bit for each byte that is 0. Above
 * a 0 it may also have the bit of a 1, but the lowest bit is always right. Without "& ~x" it is only a first test, that also
 * finds the bytes from 0x81 on.
 */
	.macro	constants		/* t8 = 0x01010101, t9 = 0x80808080 */
	lui	t8, 0x0101
	ori	t8, t8, 0x0101
	sll	t9, t8, 7
	.endm

/* size_t strlen(const char* string) */
	function strlen
	constants
	andi	t3, a0, 3
	bnez	t3, 4f
	move	a1, a0
	lw	t0, 0(a1)
1:	addiu	a1, a1, 4
2:	subu	t1, t0, t8
	and	t1, t1, t9
	beqzl	t1, 1b
	lw	t0, 0(a1)
	nor	t2, t0, zero
	and	t1, t1, t2
	beqzl	t1, 1b
	lw	t0, 0(a1)
	subu	t2, zero, t1
	and	t1, t1, t2
	clz	t1, t1			/* 24, 16, 8 or 0, from the first byte to the last one */
	srl	t1, t1, 3
	subu	v0, a1, a0
	addiu	v0, v0, -1
	jr	ra
	subu	v0, v0, t1
4:	subu	a1, a0, t3
	lw	t0, 0(a1)
	sll	t3, t3, 3
	li	t1, 1
	sllv	t1, t1, t3
	addiu	t1, t1, -1
	or	t0, t0, t1		/* the bytes that are before the string are not 0 */
	b	2b
	addiu	a1, a1, 4
	end	strlen

/* void* memchr(const void* buffer, int value, size_t length) */
	function memchr
	beqz	a0, .Lfind_none
	addu	a3, a0, a2
	beqz	a2, .Lfind_none
	sltu	t0, a3, a0
	beqz	t0, 1f
	andi	a1, a1, 0xff
	li	a3, -1
1:	constants
	mul	a1, a1, t8		/* looks for a 0 in the words xored with four times the value */
	andi	t3, a0, 3
	subu	a0, a0, t3
	lw	t0, 0(a0)
	sll	t3, t3, 3
	li	t4, 1
	sllv	t4, t4, t3
	addiu	t4, t4, -1
	xor	t0, t0, a1
	or	t0, t0, t4		/* the bytes that are before the buffer are not the right ones */
	addiu	a0, a0, 4
	b	3f
	sltu	t3, a0, a3
2:	lw	t0, 0(a0)
	addiu	a0, a0, 4
	sltu	t3, a0, a3
	xor	t0, t0, a1
3:	subu	t1, t0, t8
	and	t1, t1, t9
	bnez	t1, 5f
	nor	t2, t0, zero
4:	bnez	t3, 2b
	nop
.Lfind_none:
	jr	ra
	move	v0, zero
5:	and	t1, t1, t2
	beqz	t1, 4b
	subu	t2, zero, t1
	and	t1, t1, t2
	clz	t1, t1
	srl	t1, t1, 3
	addiu	v0, a0, -1
	subu	v0, v0, t1
	sltu	t1, v0, a3		/* it may be after the end of the buffer */
	jr	ra
	movz	v0, zero, t1
	end	memchr

/* char* strchr(const char* string, int value) : the end of the string if value is 0 */
	function strchr
	beqz	a0, .Lsearch_none
	andi	a1, a1, 0xff
	constants
	mul	a1, a1, t8
	andi	t3, a0, 3
	subu	a0, a0, t3
	lw	t0, 0(a0)
	sll	t3, t3, 3
	li	t4, 1
	sllv	t4, t4, t3
	addiu	t4, t4, -1
	or	t0, t0, t4
	xor	t1, t0, a1
	or	t1, t1, t4
	b	2f
	addiu	a0, a0, 4
1:	lw	t0, 0(a0)
	addiu	a0, a0, 4
	xor	t1, t0, a1
2:	subu	t2, t0, t8
	subu	t3, t1, t8
	or	t4, t2, t3
	and	t4, t4, t9
	beqz	t4, 1b
	nor	t5, t0, zero
	and	t2, t2, t5
	nor	t5, t1, zero
	and	t3, t3, t5
	or	t4, t2, t3
	and	t4, t4, t9
	beqz	t4, 1b
	subu	t5, zero, t4
	and	t4, t4, t5		/* the end of the string, or the value */
	and	t3, t3, t4
	beqz	t3, .Lsearch_none
	clz	t4, t4
	srl	t4, t4, 3
	addiu	v0, a0, -1
	jr	ra
	subu	v0, v0, t4
.Lsearch_none:
	jr	ra
	move	v0, zero
	end	strchr

/*
 * int strcmp(const char* a, const char* b)
 * NULL comes before any string. An application that has its own strcmp() keeps it.
 */
	.weak	strcmp
	.type	strcmp, @function
	function _strcmp
strcmp:
	beqz	a0, .Lstrings_null
	or	t7, a0, a1
	beqz	a1, .Lstrings_null
	andi	t7, t7, 3
	lbu	v0, 0(a0)		/* most of the strings that differ do from the first character */
	lbu	v1, 0(a1)
	constants
	bne	v0, v1, 3f
	nop
	bnez	t7, 4f
	nop
1:	lw	t0, 0(a0)
	lw	t1, 0(a1)
	addiu	a0, a0, 4
	addiu	a1, a1, 4
	subu	t2, t0, t8
	bne	t0, t1, 2f
	and	t2, t2, t9
	beqz	t2, 1b
	nor	t3, t0, zero
	and	t2, t2, t3
	beqz	t2, 1b
	nop
	jr	ra
	move	v0, zero
2:	andi	v0, t0, 0xff		/* two words that differ */
	andi	v1, t1, 0xff
	bne	v0, v1, 3f
	srl	t0, t0, 8
	bnez	v0, 2b
	srl	t1, t1, 8
	jr	ra
	nop
3:	jr	ra
	subu	v0, v0, v1
4:	lbu	v0, 0(a0)
	lbu	v1, 0(a1)
	addiu	a0, a0, 1
	addiu	a1, a1, 1
	beqz	v0, 3b
	nop
	beq	v0, v1, 4b
	nop
	jr	ra
	subu	v0, v0, v1
.Lstrings_null:
	bnezl	a0, 5f
	lbu	a0, 0(a0)
5:	bnezl	a1, 6f
	lbu	a1, 0(a1)
6:	jr	ra
	subu	v0, a0, a1
	end	_strcmp

/* char* strcpy(char* dest, const char* src) : NULL if one of them is NULL */
	function strcpy
	beqz	a1, .Lstring_end
	move	v0, a1
	beqz	a0, .Lstring_end
	move	v0, a0
	or	t7, a0, a1
	andi	t7, t7, 3
	bnez	t7, 4f
	nop
	lw	t0, 0(a1)
	constants
1:	subu	t1, t0, t8
	and	t1, t1, t9
	bnez	t1, 3f
	addiu	a1, a1, 4
2:	sw	t0, 0(a0)
	lw	t0, 0(a1)
	b	1b
	addiu	a0, a0, 4
3:	nor	t2, t0, zero
	and	t1, t1, t2
	beqz	t1, 2b
	subu	t2, zero, t1
	and	t1, t1, t2
	clz	t1, t1			/* writes 1 to 4 bytes */
	sllv	t0, t0, t1
	srl	t1, t1, 3
	subu	a0, a0, t1
	jr	ra
	swl	t0, 3(a0)
4:	lbu	t0, 0(a1)
	addiu	a1, a1, 1
	addiu	a0, a0, 1
	bnez	t0, 4b
	sb	t0, -1(a0)
.Lstring_end:
	jr	ra
	nop
	end	strcpy

#endif
