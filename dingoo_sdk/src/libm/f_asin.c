/* float asinf(float x), float acosf(float x) */
#include "f_bits.h"

extern const uint32_t _inverse_root[128]; /* from f_sqrt.c */

#define PI_30		0xc90fdaa2u	/* pi in 1/2^30 */
#define HALF_PI_30	0x6487ed51

/*
 * With |x| = m / 2^(32 + n):
 * - below 1/2, asin(|x|) = |x| * P(x^2);
 * - above, asin(|x|) = pi / 2 - 2 * asin(root) = pi / 2 - 2 * root * P(root^2), root being sqrt((1 - |x|) / 2).
 * The result is base + or - |x| * P(x^2), or base2 + or - 2 * root * P(root^2), with this sign. The bases are in 1/2^30: + if
 * they are even, - if they are odd.
 */
static float __attribute__((noinline)) arcsine(uint32_t ix, uint32_t sign, uint32_t base, uint32_t base2)
{
	uint32_t m = (ix << 8) | 0x80000000u, places = 127 - (ix >> 23), r, s, t, z;

	if (ix < 0x3f000000) {
		t = (places < 32) ? m >> (places - 1) : 0;
		z = f_mul_high(t, t);
	} else {
		/* The root of z, as in sqrtf(), but with 31 bits */
		uint32_t zeros, odd;
		int32_t rest;

		z = -m >> 1;
		zeros = __builtin_clz(-m);
		m = -m << zeros;
		odd = zeros & 1;
		t = _inverse_root[((odd ^ 1) << 6) | ((m >> 25) & 63)];
		r = t & 0xfff;
		t -= r;
		r = t - ((r * ((m >> 8) & 0x1ffff)) >> 4);
		m >>= odd ^ 1;
		s = f_mul_high(m, r) >> 15;
		rest = m - s * s;
		m = (s << 16) + (f_mul_high_signed(rest << 8, r >> 1) >> 7);
		places = (zeros + 1) >> 1;
		base = base2;
	}

	/* asin(sqrt(z)) / sqrt(z), in 1/2^31, z being in 1/2^32 */
	s = 0x1cf525c + (((z >> 14) * 39731) >> 7);
	s = F_PLUS_PRODUCT(0x415536d, s, z);
	s = F_PLUS_PRODUCT(0x5b246f0, s, z);
	s = F_PLUS_PRODUCT(0x999cc47, s, z);
	s = F_PLUS_PRODUCT(0x15555485, s, z);
	s = F_PLUS_PRODUCT(0x80000001, s, z);
	m = f_mul_high(m, s);

	if (base == 0)
		return f_pack(sign, m, -30 - (int)places);
	m = (places < 32) ? m >> places : 0;
	if (base & 1)
		m = -m;
	return f_pack(sign, base + m, -30);
}

float asinf(float x)
{
	f_bits v;
	uint32_t ix;

	v.f = x;
	ix = v.u & ~F_SIGN;
	if (ix - 0x39800000 >= F_ONE - 0x39800000) {
		if (ix < 0x39800000) /* 2^-12 */
			return x;
		if (ix > F_ONE)
			return (x - x) / (x - x);
		v.u += 0x3fc90fdb - F_ONE; /* pi / 2 */
		return v.f;
	}
	return arcsine(ix, v.u & F_SIGN, 0, HALF_PI_30);
}

float acosf(float x)
{
	f_bits v;
	uint32_t ix;

	v.f = x;
	ix = v.u & ~F_SIGN;
	if (ix >= F_ONE) {
		if (ix > F_ONE)
			return (x - x) / (x - x);
		v.u = (v.u & F_SIGN) ? 0x40490fdb : 0; /* pi */
		return v.f;
	}
	if (v.u & F_SIGN)
		return arcsine(ix, 0, HALF_PI_30 ^ 1, PI_30 | 1);
	return arcsine(ix, 0, HALF_PI_30, 0);
}
