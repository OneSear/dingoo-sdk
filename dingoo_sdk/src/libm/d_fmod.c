/* double fmod(double x, double y) */
#include "d_bits.h"

/* The 53 bits of a number that may be a denormal. e is the first word divided by 2^20. */
static __inline__ d_fix integer_of(uint32_t high, uint32_t low, int *e)
{
	d_fix r;
	uint32_t n;

	*e = (int)(high >> 20);
	r.high = (high & 0x000fffff) | 0x00100000;
	r.low = low;
	if (*e == 0) {
		r.high &= 0x000fffff;
		if (r.high)
			n = __builtin_clz(r.high) - 11;
		else {
			n = __builtin_clz(low) + 21;
			if (n >= 32) {
				r.high = low;
				r.low = 0;
				*e = -32;
				n -= 32;
			}
		}
		r = d_shift_left(r, n);
		*e += 1 - (int)n;
	}
	return r;
}

static double __attribute__((noinline)) not_a_number(double x, double y)
{
	return (x * y) / (x * y);
}

/* The result is exact */
double fmod(double x, double y)
{
	d_fix vx = d_get(x), vy = d_get(y), rest, divisor, p;
	uint32_t sign = vx.high & D_SIGN, q, d;
	int ex, ey, n;

	vx.high &= ~D_SIGN;
	vy.high &= ~D_SIGN;
	if (vx.high >= D_INF || (vy.high | vy.low) == 0 || vy.high + (vy.low != 0) > D_INF)
		return not_a_number(x, y);
	if (vx.high < vy.high || (vx.high == vy.high && vx.low < vy.low))
		return x;

	rest = integer_of(vx.high, vx.low, &ex);
	divisor = integer_of(vy.high, vy.low, &ey);
	d = divisor.high + 1;
	ex -= ey;

	/* The first bit of the quotient, then 11 bits at a time */
	p = d_sub(rest, divisor);
	if ((int32_t)p.high >= 0)
		rest = p;
	while (ex > 0) {
		n = ex < 11 ? ex : 11;
		ex -= n;
		rest = d_shift_left(rest, n);
		q = rest.high / d; /* it can be 1 too low */
		p = d_mul_full(divisor.low, q);
		p.high += divisor.high * q;
		rest = d_sub(rest, p);
		p = d_sub(rest, divisor);
		if ((int32_t)p.high >= 0)
			rest = p;
	}

	/* rest * 2^ey, with 53 bits, or less if it is a denormal */
	if ((rest.high | rest.low) == 0)
		return d_put(sign, 0);
	n = rest.high ? __builtin_clz(rest.high) - 11 : __builtin_clz(rest.low) + 21;
	if (n >= ey)
		n = ey - 1;
	if (n >= 32) {
		rest.high = rest.low;
		rest.low = 0;
	} else if (n <= -32) {
		rest.low = rest.high;
		rest.high = 0;
	}
	rest = n < 0 ? d_shift_right(rest, -n & 31) : d_shift_left(rest, n & 31);
	if (rest.high & 0x00100000)
		rest.high += (uint32_t)(ey - n - 1) << 20;
	return d_put(sign | rest.high, rest.low);
}
