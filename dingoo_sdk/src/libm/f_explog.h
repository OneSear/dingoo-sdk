/* Tools shared by expf(), logf(), log10f() and powf(), in fixed point */
#ifndef __f_explog_h__
#define __f_explog_h__

#include "f_bits.h"

/* a * b / 2^32, signed */
static __inline__ int32_t f_mul_high_signed(int32_t a, int32_t b)
{
	return (int32_t)(((int64_t)a * b) >> 32);
}

/* 2^(n + fraction / 2^32), with the sign bit */
static __inline__ float f_exp2(uint32_t sign, int n, uint32_t fraction)
{
	uint32_t s;
	f_bits v;

	/* (2^f - 1) / f, right to 2^-32 */
	s = 0x99317 + f_mul_high(0x15bd3, fraction);
	s = 0x57bf1a + f_mul_high(s, fraction);
	s = 0x2763464 + f_mul_high(s, fraction);
	s = 0xe3589f8 + f_mul_high(s, fraction);
	s = 0x3d7f7ba6 + f_mul_high(s, fraction);
	s = 0xb17217f9u + f_mul_high(s, fraction);
	s = f_mul_high(s, fraction);
	s = 0x80000000u + (s >> 1); /* 2^f, in 1/2^31 */

	if (n < -126) {
		if (n < -150)
			n = -150;
		/* denormal */
		v.u = sign | 0x00800000;
		return f_pack(0, s, n + 126 - 31) * v.f;
	}
	if (n > 127) {
		v.u = sign | F_INF;
		return v.f;
	}
	v.u = sign + ((uint32_t)(n + 126) << 23) + (s >> 8) + ((s >> 7) & 1);
	return v.f;
}

/*
 * Splits a positive number into 2^k * z, z being between 0.7 and 1.4, then z into (1 + r) / c. The 16 values of c are such
 * that |r| < 1/32, and that 1 is exactly 2^0 * (1 + 0) / 1: the logarithm of a number close to 1 loses no precision.
 * Returns r in 1/2^33, which is exact.
 */
static __inline__ int32_t f_split(uint32_t ix, int *k, uint32_t *i)
{
	static const uint16_t inverse[16] = {
		716, 686, 659, 633, 610, 588, 567, 548, 531, 512, 485, 458, 434, 412, 392, 374
	}; /* in 1/2^9 */
	uint32_t t = ix - 0x3f330000;
	uint32_t z = ix - (t & 0xff800000u);

	*k = (int32_t)t >> 23;
	*i = (t >> 19) & 15;
	return ((((z & 0x7fffff) | 0x800000) << ((z >> 23) - 126)) * inverse[*i]);
}

/* A positive denormal, written with an exponent below 1 */
static __inline__ uint32_t f_normalize(uint32_t ix)
{
	int zeros = __builtin_clz(ix) - 8;

	return (ix << zeros) - ((uint32_t)zeros << 23);
}

extern float _logf_times(float x, uint32_t factor);

/* The first 32 bits of a number that is not zero, and how many places it moved to the left */
static __inline__ uint32_t f_first_bits(uint64_t x, int *zeros)
{
	uint32_t high = (uint32_t)(x >> 32), low = (uint32_t)x;
	int n;

	if (high == 0) {
		n = __builtin_clz(low);
		*zeros = n + 32;
		return low << n;
	}
	n = __builtin_clz(high);
	*zeros = n;
	return (high << n) | (low >> 1 >> (31 - n));
}

#endif
