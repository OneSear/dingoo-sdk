/* float atan2f(float y, float x), float atanf(float x) */
#include "f_bits.h"

/* The significand of a positive float, whose first bit is bit 23, and its exponent */
static __inline__ uint32_t significand(uint32_t ix, int *exponent)
{
	*exponent = ix >> 23;
	if (ix < 0x00800000) {
		int zeros = __builtin_clz(ix) - 8;
		*exponent = 1 - zeros;
		return ix << zeros;
	}
	return (ix & 0x7fffff) | 0x800000;
}

/* 2^63 / x, for a number x whose first bit is set, by Newton's method */
static __inline__ uint32_t inverse(uint32_t x)
{
	uint32_t r = 0x7504f333 - x; /* 3/4 + sqrt(1/2) - x/2: right to 1/14 */
	int i;

	for (i = 0; i < 3; i++)
		r = ((uint64_t)r * -f_mul_high(r, x)) >> 31;
	return r - 2; /* for x = 2^31, r is 2^32, which does not fit */
}

float atan2f(float y, float x)
{
	f_bits vx, vy;
	uint32_t ix, iy, num, den, sign, angle = 0;
	int swap, negate = 0, exponent = 0;
	uint32_t eighths = 0; /* the result is this many times pi/4, plus or minus angle * 2^(exponent - 30) */

	vx.f = x;
	vy.f = y;
	ix = vx.u & ~F_SIGN;
	iy = vy.u & ~F_SIGN;
	sign = vy.u & F_SIGN;
	if (ix > F_INF || iy > F_INF)
		return x + y;
	if (iy == 0 && !(vx.u & F_SIGN))
		return y;

	swap = (iy > ix);
	num = swap ? ix : iy;
	den = swap ? iy : ix;
	if (num == den) {
		if (num != 0)
			eighths = 1;
	} else if (num != 0 && den != F_INF && den - num < (26 << 23)) {
		uint32_t n, d, t, square;
		int zeros;

		n = significand(num, &zeros) << 7;
		d = significand(den, &exponent) << 7;
		exponent = zeros - exponent;
		if (exponent >= -2 && (n >> -exponent) > f_mul_high(d, 0x6a09e667)) {
			/* Above tan(pi/8): atan(t) = pi/4 - atan((1 - t) / (1 + t)) */
			t = n >> -exponent;
			n = d - t;
			d += t;
			exponent = 0;
			eighths = 1;
			negate = 1;
		}
		zeros = __builtin_clz(n);
		n <<= zeros;
		exponent -= zeros;
		zeros = __builtin_clz(d);
		d <<= zeros;
		exponent += zeros;

		n = f_mul_high(n, inverse(d)); /* the tangent, times 2^(31 - exponent) */
		t = (exponent > -33) ? (n >> (-1 - exponent)) : 0;
		square = f_mul_high(t, t);
		t = 0xad2ecdf - f_mul_high(0x60680fc, square);
		t = 0xe21bf5d - f_mul_high(t, square);
		t = 0x1247ca80 - f_mul_high(t, square);
		t = 0x19998fdb - f_mul_high(t, square);
		t = 0x2aaaaa90 - f_mul_high(t, square);
		t = 0x80000000u - f_mul_high(t, square);
		angle = f_mul_high(n, t);
	}

	if (swap) {
		eighths = 2 - eighths;
		negate = !negate;
	}
	if (vx.u & F_SIGN) {
		eighths = 4 - eighths;
		negate = !negate;
	}
	if (eighths == 0)
		return angle ? f_pack(sign, angle, exponent - 30) : y / x;
	angle = (exponent > -31) ? (angle >> (1 - exponent)) : 0;
	angle = eighths * 0x1921fb54 + (negate ? -angle : angle);
	return f_pack(sign, angle, -29);
}

float atanf(float x)
{
	return atan2f(x, 1.0f);
}
