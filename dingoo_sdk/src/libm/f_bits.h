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
	return ((uint64_t)a * b) >> 32;
}

/* value * 2^exponent, rounded to the nearest. value is not zero, and the result is neither a denormal nor too large. */
static __inline__ float f_pack(uint32_t sign, uint32_t value, int exponent)
{
	int zeros = __builtin_clz(value);
	f_bits r;

	value <<= zeros;
	r.u = sign + ((uint32_t)(exponent - zeros + 157) << 23) + (value >> 8) + ((value >> 7) & 1);
	return r.f;
}

#endif
