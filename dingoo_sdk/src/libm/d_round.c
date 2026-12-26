/* double floor(double x), double ceil(double x), double rint(double x), double modf(double x, double *integer) */
#include "d_bits.h"

/* The bits of x after the point: 52 if x is between 1 and 2, 0 or less from 2^52 */
#define FRACTION_BITS(high)	(1075 - (int)(((high) >> 20) & 0x7ff))

/* An integer, infinity, or not a number */
static __inline__ double already_rounded(d_fix v)
{
	if ((v.high & D_INF) == D_INF && ((v.high & 0x000fffff) | v.low))
		v.high |= 0x00080000; /* what x + x gives */
	return d_put(v.high, v.low);
}

/* Rounds down, or up. away tells to go away from zero. */
static __inline__ double round_to(d_fix v, uint32_t away)
{
	int n = FRACTION_BITS(v.high);
	uint32_t mask, t;

	if ((uint32_t)(n - 32) <= 20) {
		/* |x| is at least 1 and less than 2^21: the first word has all the bits of the integer */
		mask = (1u << (n - 32)) - 1;
		if (away)
			v.high += mask + (v.low != 0);
		return d_put(v.high & ~mask, 0);
	}
	if (n > 0) {
		if (n > 52) {
			/* |x| is less than 1 */
			if (((v.high << 1) | v.low) == 0)
				return d_put(v.high, 0);
			return d_put((v.high & D_SIGN) | (away ? 0x3ff00000 : 0), 0);
		}
		mask = (1u << n) - 1;
		t = v.low;
		if (away) {
			t += mask;
			v.high += (t < mask);
		}
		return d_put(v.high, t & ~mask);
	}
	return already_rounded(v);
}

double floor(double x)
{
	d_fix v = d_get(x);

	return round_to(v, v.high >> 31);
}

double ceil(double x)
{
	d_fix v = d_get(x);

	return round_to(v, ~v.high >> 31);
}

/* To the nearest integer. The even one if x is halfway. */
double rint(double x)
{
	d_fix v = d_get(x);
	int n = FRACTION_BITS(v.high);
	uint32_t half, t;

	if ((uint32_t)(n - 33) <= 19) {
		/* |x| is at least 1 and less than 2^20 */
		half = 1u << (n - 33);
		v.high += half;
		t = v.high & (half * 2 - 1);
		v.high -= t;
		if ((t | v.low) == 0)
			v.high &= ~(half * 2);
		return d_put(v.high, 0);
	}
	if (n > 0) {
		if (n > 52) {
			t = v.high << 1;
			if ((t | v.low) == 0)
				return x;
			/* 1 if |x| is more than one half */
			return d_put((v.high & D_SIGN) | (t + (v.low != 0) > (0x3fe00000 << 1) ? 0x3ff00000 : 0), 0);
		}
		half = 1u << (n - 1);
		t = v.low + half;
		v.high += (t < half);
		half *= 2;		/* 0 if n is 32: the integer is even or odd in the first word */
		v.low = t & -half;
		if (v.low == t) {
			if (half)
				v.low &= ~half;
			else
				v.high &= ~1;
		}
		if (half == 0)
			v.low = 0;
		return d_put(v.high, v.low);
	}
	return already_rounded(v);
}

double modf(double x, double *integer)
{
	d_fix v = d_get(x), f;
	int n = FRACTION_BITS(v.high);
	uint32_t mask;

	if (n > 52) {
		*integer = d_put(v.high & D_SIGN, 0);
		return x;
	}
	if (n <= 0) {
		*integer = x = already_rounded(v);
		return (v.high & 0x7fffffff) + (v.low != 0) > D_INF ? x : d_put(v.high & D_SIGN, 0);
	}
	if (n >= 32) {
		mask = (1u << (n - 32)) - 1;
		*integer = d_put(v.high & ~mask, 0);
		f.high = v.high & mask;
		f.low = v.low;
	} else {
		mask = (1u << n) - 1;
		*integer = d_put(v.high, v.low & ~mask);
		f.high = 0;
		f.low = v.low & mask;
	}

	/* f / 2^n, with the 53 bits of a double */
	if (f.high) {
		mask = __builtin_clz(f.high) - 11;
		f = d_shift_left(f, mask);
	} else {
		if (f.low == 0)
			return d_put(v.high & D_SIGN, 0);
		mask = __builtin_clz(f.low) + 21;
		if (mask >= 32) {
			f.high = f.low << (mask - 32);
			f.low = 0;
		} else
			f = d_shift_left(f, mask);
	}
	return d_put((v.high & D_SIGN) + ((uint32_t)(1074 - n - (int)mask) << 20) + f.high, f.low);
}
