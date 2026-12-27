/* double round(double x) */
#include "d_bits.h"

/* The bits of x after the point: 52 if x is between 1 and 2, 0 or less from 2^52 */
#define FRACTION_BITS(high)	(1075 - (int)(((high) >> 20) & 0x7ff))

/* To the nearest integer. The one away from zero if x is halfway, where rint() gives the even one. */
double round(double x)
{
	d_fix v = d_get(x);
	int n = FRACTION_BITS(v.high);
	uint32_t half, t;

	if ((uint32_t)(n - 33) <= 19) {
		/* |x| is at least 1 and less than 2^20: one half is a bit of the first word. A carry goes up to the exponent. */
		half = 1u << (n - 33);
		return d_put((v.high + half) & -(half * 2), 0);
	}
	if (n > 0) {
		if (n > 52) {
			/* |x| is less than 1: 1 from one half, with the sign of x */
			return d_put((v.high & D_SIGN) | ((v.high << 1) >= (0x3fe00000u << 1) ? 0x3ff00000 : 0), 0);
		}
		half = 1u << (n - 1);
		t = v.low + half;
		v.high += (t < half);
		return d_put(v.high, t & -(half * 2));	/* half * 2 is 0 if n is 32: the integer is in the first word */
	}
	/* An integer, infinity, or not a number */
	if ((v.high & D_INF) == D_INF && ((v.high & 0x000fffff) | v.low))
		v.high |= 0x00080000; /* what x + x gives */
	return d_put(v.high, v.low);
}
