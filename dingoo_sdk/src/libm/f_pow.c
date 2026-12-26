/* float powf(float x, float y) */
#include "f_explog.h"

/* -log2(inverse[i] / 512), in 1/2^55 */
static const int64_t logarithm[16] = {
	-0x3dedace651c441LL, -0x360637dfc0c869LL, -0x2e9bf6e14cc710LL, -0x272d0789539d33LL,
	-0x205757449a0cc7LL, -0x198edd077e70dfLL, -0x12d79c6937efddLL, -0xc8c50b72319adLL,
	-0x6ba8cc58257dcLL, 0, 0xa011dbd93564fLL, 0x1494f863b8df35LL,
	0x1e857d3d361368LL, 0x2820c02f87d945LL, 0x315130157f7a65LL, 0x39ff5cc235a257LL
};

/* 0 if y is not an integer, 1 if it is odd, 2 if it is even */
static __inline__ int parity(uint32_t iy)
{
	int e = (int)(iy >> 23 & 0xff) - 127;

	if (e < 0)
		return 0;
	if (e > 23)
		return 2;
	if (iy & (0x7fffff >> e))
		return 0;
	return ((iy | 0x800000) >> (23 - e) & 1) ? 1 : 2;
}

/* Zeros, infinities and NaN */
static float __attribute__((noinline)) special(uint32_t ux, uint32_t uy, float x, float y)
{
	uint32_t ix = ux & ~F_SIGN, iy = uy & ~F_SIGN;
	f_bits v;

	if (iy == 0 || ux == F_ONE)
		return 1.0f;
	if (ix > F_INF || iy > F_INF)
		return x + y;
	if (iy == F_INF) {
		if (ix == F_ONE)
			return 1.0f;
		v.u = ((ix > F_ONE) == !(uy & F_SIGN)) ? F_INF : 0;
		return v.f;
	}
	/* x is 0 or infinite */
	v.u = ((ix != 0) == !(uy & F_SIGN)) ? F_INF : 0;
	if (parity(uy) == 1)
		v.u |= ux & F_SIGN;
	return v.f;
}

float powf(float x, float y)
{
	f_bits vx, vy;
	uint32_t ix, iy, i, s, sign = 0, high, low, fraction;
	int32_t r, w;
	int64_t l;
	uint64_t p;
	int k, zeros, exponent, n;

	vx.f = x;
	vy.f = y;
	ix = vx.u;
	iy = vy.u & ~F_SIGN;
	if (ix - 0x00800000 >= F_INF - 0x00800000 || iy - 1 >= F_INF - 1) {
		/* x is not an ordinary positive number, or y is zero, infinite or NaN */
		if (iy - 1 >= F_INF - 1 || (ix & ~F_SIGN) - 1 >= F_INF - 1)
			return special(vx.u, vy.u, x, y);
		if (ix & F_SIGN) {
			n = parity(iy);
			if (n == 0)
				return (x - x) / (x - x);
			sign = (uint32_t)n << 31;
			ix &= ~F_SIGN;
		}
		if (ix < 0x00800000)
			ix = f_normalize(ix);
	}

	r = f_split(ix, &k, &i);

	/* log2(1 + r) / r, in 1/2^31 */
	w = r << 3;
	s = 9464 + f_mul_high_signed(-493, w);
	s = -189097 + f_mul_high_signed(s, w);
	s = 4034067 + f_mul_high_signed(s, w);
	s = -96817625 + f_mul_high_signed(s, w);
	s = 0x38aa3b29 + f_mul_high_signed(s, w); /* without its first bit, 2^31 */

	/* log2(x) = l / 2^(32 - exponent) */
	l = (int64_t)r * (int32_t)s + ((int64_t)r << 31);
	exponent = -32;
	if ((k | (i ^ 9)) != 0) {
		l = (l >> 9) + logarithm[i] + ((int64_t)k << 55);
		exponent = -23;
	}
	if (l == 0) {
		vx.u = sign | F_ONE;
		return vx.f;
	}
	if (l < 0) {
		l = -l;
		vy.u ^= F_SIGN;
	}
	s = f_first_bits(l, &zeros);

	/* |y * log2(x)| = p / 2^(64 - exponent) */
	if (iy < 0x00800000)
		iy = f_normalize(iy);
	exponent += (((int32_t)iy >> 23) - 126) + 32 - zeros;
	p = (uint64_t)s * ((iy << 8) | 0x80000000u);
	high = (uint32_t)(p >> 32);
	low = (uint32_t)p;
	if (exponent > 9) {
		n = 1000;
		fraction = 0;
	} else if (exponent > 0) {
		n = high >> (32 - exponent);
		fraction = (high << exponent) | (low >> (32 - exponent));
	} else {
		n = 0;
		fraction = (exponent > -32) ? (high >> -exponent) : 0;
	}
	if (vy.u & F_SIGN) {
		n = (fraction != 0) ? -n - 1 : -n;
		fraction = -fraction;
	}
	return f_exp2(sign, n, fraction);
}
