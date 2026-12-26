/* float expf(float x) */
#include "d_bits.h"
#include "f_explog.h"

/* 2^(i / 16), in 1/2^31 */
static const uint32_t power[16] = {
	0x80000000, 0x85aac368, 0x8b95c1e4, 0x91c3d374, 0x9837f052, 0x9ef53261, 0xa5fed6aa, 0xad583eea,
	0xb504f334, 0xbd08a39f, 0xc5672a11, 0xce248c15, 0xd744fccb, 0xe0ccdeec, 0xeac0c6e8, 0xf5257d15
};

/* The result is too large, or less than 2^-126. value is in 1/2^31. */
static float __attribute__((noinline)) far(uint32_t value, int n, uint32_t sign)
{
	f_bits v;

	if (n > 0)
		v.u = sign | F_INF;
	else {
		/* a multiple of 2^-149 */
		n = -118 - n; /* at least 9 */
		v.u = sign | ((n > 32) ? 0 : ((value >> (n - 1)) + 1) >> 1);
	}
	return v.f;
}

/* powf() also calls this one */
float _exp2f(uint32_t fraction, int n, uint32_t sign)
{
	uint32_t t = fraction << 4, s, root = power[fraction >> 28];
	f_bits v;

	/* 2^(t / 16) - 1, in 1/2^32 */
	s = 0x3d7cb7 + (((t >> 16) * 0xe81f) >> 16);
	s = F_PLUS_PRODUCT(0xb1721f4, s, t);
	s = f_mul_high(s, t);

	s = root + f_mul_high(root, s);
	if ((uint32_t)(n + 126) >= 254)
		return far(s, n, sign);
	v.u = sign + ((uint32_t)(n + 126) << 23) + (((s >> 7) + 1) >> 1);
	return v.f;
}

/* |x| >= 104, |x| < 2^-25 or x is not a number */
static float __attribute__((noinline)) special(float x)
{
	f_bits v;
	uint32_t ix;

	v.f = x;
	ix = v.u & ~F_SIGN;
	if (ix < F_ONE)
		return 1.0f;
	if (ix > F_INF)
		return x + x;
	v.u = (v.u & F_SIGN) ? 0 : F_INF;
	return v.f;
}

float expf(float x)
{
	f_bits v;
	uint32_t ix, m, s, n, fraction, sign;
	d_fix p;

	v.f = x;
	ix = v.u & ~F_SIGN;
	if (ix - 0x33000000 >= 0x42d00000 - 0x33000000)
		return special(x);

	/* |x| = m / 2^31 * 2^e, so |x| * log2(e) = p / 2^62 * 2^e = n + fraction / 2^32 */
	m = (ix << 8) | 0x80000000u;
	s = (m >> 16) * 0x5c18;
	p = d_mul_full(m, 0xb8aa3b29u);
	p.low += s;
	p.high += (p.low < s);
	s = (ix >> 23) - 125; /* e + 2 */
	if (ix >= 0x3f000000) {
		fraction = (p.high << s) | (p.low >> (32 - s));
		n = p.high >> (32 - s);
	} else {
		fraction = p.high >> -s;
		n = 0;
	}

	/* The opposite, but for 1/2^32 */
	sign = (uint32_t)((int32_t)v.u >> 31);
	return _exp2f(fraction ^ sign, n ^ sign, 0);
}
