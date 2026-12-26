/* Tools shared by expf(), logf(), log10f() and powf(), in fixed point */
#ifndef __f_explog_h__
#define __f_explog_h__

#include "d_bits.h"
#include "f_bits.h"

/* 2^(n + fraction / 2^32), with this sign: from f_exp.c */
extern float _exp2f(uint32_t fraction, int n, uint32_t sign);

/*
 * -log2(c / 2^10), in 1/2^55, for 32 values of c. The last 11 bits of low are c, and do not matter in the logarithm.
 * From f_log2.c
 */
extern const struct f_log2_row {
	int32_t high;
	uint32_t low;
} _log2_table[32];

/* The 64 bits of a * b, signed */
static __inline__ d_fix f_mul_full_signed(int32_t a, int32_t b)
{
	d_fix r;
#ifdef __mips__
	__asm__("mult	%2, %3\n\tmflo	%1\n\tmfhi	%0" : "=&d"(r.high), "=&d"(r.low) : "d"(a), "d"(b) : "hi", "lo");
#else
	int64_t p = (int64_t)a * b;

	r.high = (uint32_t)(p >> 32);
	r.low = (uint32_t)p;
#endif
	return r;
}

/*
 * The base 2 logarithm of a positive number: the signed result / 2^places. ix is 2^k * z, z being between sqrt(1/2) and
 * sqrt(2), and z is (1 + r) / c. The 32 values of c are such that |r| < 1/63, and that c is 1 around 1, where the logarithm
 * is very small: it loses no precision.
 * The relative error of log2(1 + r) is 2^-29, or 2^-35 if precise is set.
 */
static __inline__ d_fix f_log2(uint32_t ix, int precise, int *places)
{
	uint32_t t = ix - 0x3f3504f4, i = (t >> 18) & 31, z, low, high;
	int32_t k = (int32_t)t >> 23, r, w, s;
	d_fix l;

	low = _log2_table[i].low;
	high = (uint32_t)_log2_table[i].high + ((uint32_t)k << 23);
	z = ix - ((uint32_t)k << 23);
	z = ((z & 0x7fffff) | 0x800000) << ((z >> 23) & 1);	/* in 1/2^24 */
	r = (int32_t)(z * (low & 0x7ff));			/* in 1/2^34. This is exact. */

	/* s = log2(1 + r) / r - 1.5, in 1/2^34 */
	w = r << 2;
	if (precise) {
		s = -1513072 + ((75752 * (w >> 16)) >> 16);
		s = F_PLUS_SIGNED(32272537, s, w);
		s = F_PLUS_SIGNED(-774540998, s, w);
		s = F_PLUS_SIGNED(-984491701, s, w);
	} else {
		s = 32277102 + ((-94657 * (w >> 16)) >> 12);
		s = F_PLUS_SIGNED(-774540954, s, w);
		s = F_PLUS_SIGNED(-984491736, s, w);
	}
	l = f_mul_full_signed(r, s);
	l.high += 6 * r;

	*places = 68;
	if ((k | (i ^ 18)) != 0) {
		l.low = (l.low >> 13) | (l.high << 19);
		l.high = (uint32_t)((int32_t)l.high >> 13) + high;
		l.low += low;
		l.high += (l.low < low);
		*places = 55;
	}
	return l;
}

/* A positive denormal, written with an exponent below 1 */
static __inline__ uint32_t f_normalize(uint32_t ix)
{
	int zeros = __builtin_clz(ix) - 8;

	return (ix << zeros) - ((uint32_t)zeros << 23);
}

#endif
