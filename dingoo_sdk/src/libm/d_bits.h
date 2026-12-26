/*
 * Tools of the double functions. Without a floating point unit, these functions compute with integers of 32 and 64 bits,
 * which is much faster than adding and multiplying double numbers.
 */
#ifndef __d_bits_h__
#define __d_bits_h__

#include <stdint.h>
#include "math.h"

/* 64 bits in two registers. GCC 4.1 makes better code from this than from uint64_t. */
typedef struct {
	uint32_t high, low;
} d_fix;

/* In the first word of a double */
#define D_SIGN	0x80000000u
#define D_INF	0x7ff00000u

typedef union {
	double d;
	uint64_t u;
} d_bits;

/* The two words of a double. The old conventions of ARM store the first one before the last one. */
static __inline__ d_fix d_get(double x)
{
	d_bits v;
	d_fix r;

	v.d = x;
#if defined(__arm__) && !defined(__VFP_FP__)
	r.high = (uint32_t)v.u;
	r.low = (uint32_t)(v.u >> 32);
#else
	r.high = (uint32_t)(v.u >> 32);
	r.low = (uint32_t)v.u;
#endif
	return r;
}

static __inline__ double d_put(uint32_t high, uint32_t low)
{
#ifdef __mips__
	double x;

	/* GCC 4.1 needs more instructions for this */
	__asm__("move	%M0, %1\n\tmove	%L0, %2" : "=&d"(x) : "d"(high), "d"(low));
	return x;
#else
	d_bits v;

#if defined(__arm__) && !defined(__VFP_FP__)
	v.u = ((uint64_t)low << 32) | high;
#else
	v.u = ((uint64_t)high << 32) | low;
#endif
	return v.d;
#endif
}

/* a * b / 2^32 */
static __inline__ uint32_t d_mul_high32(uint32_t a, uint32_t b)
{
#ifdef __mips__
	uint32_t r;

	__asm__("multu	%1, %2\n\tmfhi	%0" : "=d"(r) : "d"(a), "d"(b) : "hi", "lo");
	return r;
#else
	return ((uint64_t)a * b) >> 32;
#endif
}

/* The 64 bits of a * b */
static __inline__ d_fix d_mul_full(uint32_t a, uint32_t b)
{
	d_fix r;
#ifdef __mips__
	__asm__("multu	%2, %3\n\tmflo	%1\n\tmfhi	%0" : "=&d"(r.high), "=&d"(r.low) : "d"(a), "d"(b) : "hi", "lo");
#else
	uint64_t p = (uint64_t)a * b;

	r.high = (uint32_t)(p >> 32);
	r.low = (uint32_t)p;
#endif
	return r;
}

/* v * 2^n and v / 2^n, n being less than 32 */
static __inline__ d_fix d_shift_left(d_fix v, uint32_t n)
{
	v.high = (v.high << n) | (v.low >> 1 >> (31 - n));
	v.low <<= n;
	return v;
}

static __inline__ d_fix d_shift_right(d_fix v, uint32_t n)
{
	v.low = (v.low >> n) | (v.high << 1 << (31 - n));
	v.high >>= n;
	return v;
}

static __inline__ d_fix d_sub(d_fix a, d_fix b)
{
	d_fix r;

	r.low = a.low - b.low;
	r.high = a.high - b.high - (a.low < b.low);
	return r;
}

static __inline__ d_fix d_add(d_fix a, d_fix b)
{
	d_fix r;

	r.low = a.low + b.low;
	r.high = a.high + b.high + (r.low < b.low);
	return r;
}

/*
 * Most numbers below are fractions: v stands for v / 2^64. The smallest part of the products is left out: they are 0 to
 * 3 / 2^64 too low. The multiplier of the JZ4740 needs 4 cycles, and 4 more to give its result: the assembly is written so
 * that the processor does something else meanwhile.
 */

/* a * b */
static __inline__ d_fix d_mul(d_fix a, d_fix b)
{
	d_fix r;
#ifdef __mips__
	uint32_t x, y;

	__asm__(
		"multu	%4, %6\n\t"
		"mflo	%1\n\t"
		"mfhi	%0\n\t"
		"multu	%5, %6\n\t"
		"mfhi	%2\n\t"
		"multu	%4, %7\n\t"
		"addu	%1, %1, %2\n\t"
		"mfhi	%3\n\t"
		"sltu	%2, %1, %2\n\t"
		"addu	%0, %0, %2\n\t"
		"addu	%1, %1, %3\n\t"
		"sltu	%3, %1, %3\n\t"
		"addu	%0, %0, %3"
		: "=&r"(r.high), "=&r"(r.low), "=&r"(x), "=&r"(y)
		: "r"(a.high), "r"(a.low), "r"(b.high), "r"(b.low) : "hi", "lo");
#else
	uint64_t p = (uint64_t)a.high * b.high + d_mul_high32(a.high, b.low) + d_mul_high32(a.low, b.high);

	r.high = (uint32_t)(p >> 32);
	r.low = (uint32_t)p;
#endif
	return r;
}

/* a * a */
static __inline__ d_fix d_square(d_fix a)
{
	d_fix r;
#ifdef __mips__
	uint32_t x, y;

	__asm__(
		"multu	%4, %5\n\t"
		"mfhi	%2\n\t"
		"multu	%4, %4\n\t"
		"srl	%3, %2, 31\n\t"
		"mflo	%1\n\t"
		"mfhi	%0\n\t"
		"sll	%2, %2, 1\n\t"
		"addu	%1, %1, %2\n\t"
		"sltu	%2, %1, %2\n\t"
		"addu	%0, %0, %3\n\t"
		"addu	%0, %0, %2"
		: "=&r"(r.high), "=&r"(r.low), "=&r"(x), "=&r"(y) : "r"(a.high), "r"(a.low) : "hi", "lo");
#else
	uint64_t p = (uint64_t)a.high * a.high + ((uint64_t)d_mul_high32(a.high, a.low) << 1);

	r.high = (uint32_t)(p >> 32);
	r.low = (uint32_t)p;
#endif
	return r;
}

/*
 * Goes on with a polynomial: t = c - t * z for each c, end being the address that follows the last one. t.low * z.high +
 * t.high * z.low must stay below 2^64, which is always true if t + z is less than 1.
 */
static __inline__ d_fix d_series(const d_fix *c, const d_fix *end, d_fix t, d_fix z)
{
#ifdef __mips__
	uint32_t x, y, m, borrow;

	__asm__(
		".set	noreorder\n\t"
		"multu	%1, %8\n"
	"1:	maddu	%0, %9\n\t"
		"lw	%3, 4(%2)\n\t"
		"lw	%4, 0(%2)\n\t"
		"addiu	%2, %2, 8\n\t"
		"mfhi	%5\n\t"
		"multu	%0, %8\n\t"
		"sltu	%6, %3, %5\n\t"
		"mflo	%1\n\t"
		"mfhi	%0\n\t"
		"subu	%3, %3, %5\n\t"
		"subu	%4, %4, %6\n\t"
		"sltu	%6, %3, %1\n\t"
		"subu	%1, %3, %1\n\t"
		"multu	%1, %8\n\t"	/* for the next term */
		"subu	%4, %4, %6\n\t"
		"bne	%2, %7, 1b\n\t"
		" subu	%0, %4, %0\n\t"
		".set	reorder"
		: "=&r"(t.high), "=&r"(t.low), "=&r"(c), "=&r"(x), "=&r"(y), "=&r"(m), "=&r"(borrow)
		: "r"(end), "r"(z.high), "r"(z.low), "0"(t.high), "1"(t.low), "2"(c) : "hi", "lo", "memory");
#else
	do {
		uint64_t p = ((uint64_t)c->high << 32) | c->low;

		p -= (uint64_t)t.high * z.high + (((uint64_t)t.low * z.high + (uint64_t)t.high * z.low) >> 32);
		t.high = (uint32_t)(p >> 32);
		t.low = (uint32_t)p;
	} while (++c != end);
#endif
	return t;
}

/* The same with t = c + t * z. No result may reach 2^64. */
static __inline__ d_fix d_series_plus(const d_fix *c, const d_fix *end, d_fix t, d_fix z)
{
#ifdef __mips__
	uint32_t x, y, m, carry;

	__asm__(
		".set	noreorder\n\t"
		"multu	%1, %8\n"
	"1:	maddu	%0, %9\n\t"
		"lw	%3, 4(%2)\n\t"
		"lw	%4, 0(%2)\n\t"
		"addiu	%2, %2, 8\n\t"
		"mfhi	%5\n\t"
		"multu	%0, %8\n\t"
		"addu	%3, %3, %5\n\t"
		"mflo	%1\n\t"
		"mfhi	%0\n\t"
		"sltu	%6, %3, %5\n\t"
		"addu	%4, %4, %6\n\t"
		"addu	%1, %3, %1\n\t"
		"multu	%1, %8\n\t"	/* for the next term */
		"sltu	%6, %1, %3\n\t"
		"addu	%4, %4, %6\n\t"
		"bne	%2, %7, 1b\n\t"
		" addu	%0, %4, %0\n\t"
		".set	reorder"
		: "=&r"(t.high), "=&r"(t.low), "=&r"(c), "=&r"(x), "=&r"(y), "=&r"(m), "=&r"(carry)
		: "r"(end), "r"(z.high), "r"(z.low), "0"(t.high), "1"(t.low), "2"(c) : "hi", "lo", "memory");
#else
	do {
		uint64_t p = ((uint64_t)c->high << 32) | c->low;

		p += (uint64_t)t.high * z.high + (((uint64_t)t.low * z.high + (uint64_t)t.high * z.low) >> 32);
		t.high = (uint32_t)(p >> 32);
		t.low = (uint32_t)p;
	} while (++c != end);
#endif
	return t;
}

/*
 * a / (2 * b), the first bits of a and b being set. The error is less than 2^-57, and most often than 2^-59.
 */
static __inline__ d_fix d_div(d_fix a, d_fix b)
{
	uint32_t t = 0xffffffffu / ((b.high >> 16) + 1), e, r;
	d_fix p, q, rest;

	/* r is 2^63 / b.high, first right to 14 bits and never too large. e is the error in 1/2^46: r * (1 + e + e^2) follows. */
	r = t << 15;
	p = d_mul_full(b.high, r);
	e = ((0x80000000u - p.high - (p.low != 0)) << 15) | (-p.low >> 17);
	e += d_mul_high32(e, e) >> 14;
	p = d_mul_full(t, e);
	r += ((p.high << 1) | (p.low >> 31)) - 2;

	/* The first 32 bits, at most 6 units too low, then the others from the remainder */
	q.high = d_mul_high32(a.high, r);
	rest = d_sub(d_shift_right(a, 1), d_mul_full(q.high, b.high));
	t = d_mul_high32(q.high, b.low);
	rest.high -= rest.low < t;
	rest.low -= t;
	t = d_mul_high32((rest.high << 28) | (rest.low >> 4), r);
	q.low = (t << 5) | 31;
	q.high += t >> 27;
	return q;
}

/*
 * v * 2^(exponent - 1086), rounded to the nearest. The first bit of v is set, and exponent is the one of the result, between
 * 1 and 2046.
 */
static __inline__ double d_pack(uint32_t sign, d_fix v, uint32_t exponent)
{
	uint32_t low = (v.low >> 11) | (v.high << 21), half = (v.low >> 10) & 1;

	low += half;
	return d_put(sign + (exponent << 20) - 0x100000 + (v.high >> 11) + (low < half), low);
}

#endif
