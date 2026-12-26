/*
 * Tools of the float functions. Without a floating point unit, these functions compute with 32-bit integers, which is
 * much faster than calling the double functions.
 */
#ifndef __f_bits_h__
#define __f_bits_h__

#include <stdint.h>
#include "math.h"

typedef union {
	float f;
	uint32_t u;
} f_bits;

#define F_SIGN	0x80000000u
#define F_ONE	0x3f800000u
#define F_INF	0x7f800000u

/* a * b / 2^32 */
static __inline__ uint32_t f_mul_high(uint32_t a, uint32_t b)
{
#ifdef __mips__
	uint32_t r;

	/* GCC 4.1 needs more instructions for this */
	__asm__("multu	%1, %2\n\tmfhi	%0" : "=d"(r) : "d"(a), "d"(b) : "hi", "lo");
	return r;
#else
	return ((uint64_t)a * b) >> 32;
#endif
}

/*
 * c + a * b / 2^32 and c - a * b / 2^32, c being a constant. The processor loads c while it multiplies.
 */
#ifdef __mips__
#define F_PRODUCT(multiply, add, c, a, b) __extension__ ({							\
	uint32_t _r, _c;											\
	__asm__(multiply "	%2, %3\n\tlui	%1, %4\n\tori	%1, %1, %5\n\tmfhi	%0\n\t" add "	%0, %1, %0"	\
		: "=&d"(_r), "=&d"(_c)										\
		: "d"(a), "d"(b), "i"((uint32_t)(c) >> 16), "i"((c) & 0xffff) : "hi", "lo");			\
	_r; })
#define F_PLUS_PRODUCT(c, a, b)		F_PRODUCT("multu", "addu", c, a, b)
#define F_MINUS_PRODUCT(c, a, b)	F_PRODUCT("multu", "subu", c, a, b)
#define F_PLUS_SIGNED(c, a, b)		(int32_t)F_PRODUCT("mult", "addu", c, a, b)
#else
#define F_PLUS_PRODUCT(c, a, b)		((uint32_t)(c) + f_mul_high(a, b))
#define F_MINUS_PRODUCT(c, a, b)	((uint32_t)(c) - f_mul_high(a, b))
#define F_PLUS_SIGNED(c, a, b)		((int32_t)(c) + f_mul_high_signed(a, b))
#endif

/* a * b / 2^32, signed */
static __inline__ int32_t f_mul_high_signed(int32_t a, int32_t b)
{
#ifdef __mips__
	int32_t r;

	__asm__("mult	%1, %2\n\tmfhi	%0" : "=d"(r) : "d"(a), "d"(b) : "hi", "lo");
	return r;
#else
	return (int32_t)(((int64_t)a * b) >> 32);
#endif
}

/* a * a / 2^32 */
static __inline__ uint32_t f_square_high(int32_t a)
{
#ifdef __mips__
	uint32_t r;

	__asm__("mult	%1, %1\n\tmfhi	%0" : "=d"(r) : "d"(a) : "hi", "lo");
	return r;
#else
	return (uint32_t)(((int64_t)a * a) >> 32);
#endif
}

/* 2^63 / x or at most 8 less, x having its first bit set: a division gives 16 bits, and one step of Newton the other ones */
static __inline__ uint32_t f_inverse(uint32_t x)
{
	uint32_t r = (0xffffffffu / (x >> 16)) << 15;

	return f_mul_high(r, ~f_mul_high(r, x)) << 1;
}

/* value * 2^exponent, rounded to the nearest. value is not zero, and the result is neither a denormal nor too large. */
static __inline__ float f_pack(uint32_t sign, uint32_t value, int exponent)
{
	int zeros = __builtin_clz(value);
	f_bits r;

	value <<= zeros;
	r.u = sign + ((uint32_t)(exponent - zeros + 157) << 23) + (((value >> 7) + 1) >> 1);
	return r.f;
}

#endif
