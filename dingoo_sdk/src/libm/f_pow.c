/* float powf(float x, float y) */
#include "f_explog.h"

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

/* x^y, with this sign. x is positive, and iy has the sign of y. */
static float __attribute__((noinline)) power(uint32_t ix, uint32_t iy, uint32_t sign)
{
	uint32_t s, m, fraction, n;
	int zeros, places, e;
	d_fix l, p;
	f_bits v;

	l = f_log2(ix, 1, &places);
	s = (uint32_t)((int32_t)l.high >> 31);
	l.high ^= s;
	l.low ^= s;
	if (l.high == 0) {
		/* x is 1 */
		v.u = sign | F_ONE;
		return v.f;
	}
	zeros = __builtin_clz(l.high);
	l.high = (l.high << zeros) | (l.low >> (32 - zeros));
	l.low <<= zeros;

	/* |y * log2(x)| = p / 2^64 * 2^e = n + fraction / 2^32 */
	m = (iy << 8) | 0x80000000u;
	n = (m >> 16) * (l.low >> 16);
	p = d_mul_full(m, l.high);
	p.low += n;
	p.high += (p.low < n);
	e = (int)((iy >> 23) & 0xff) - 62 - places - zeros;
	if (e > 0) {
		if (e > 9) {
			e = 9;
			p.high = 0xffffffffu;
		}
		n = p.high >> (32 - e);
		fraction = (p.high << e) | (p.low >> (32 - e));
	} else {
		n = 0;
		fraction = (e > -32) ? p.high >> -e : 0;
	}

	/* The opposite if one of them is negative, but for 1/2^32 */
	s ^= (uint32_t)((int32_t)iy >> 31);
	return _exp2f(fraction ^ s, n ^ s, sign);
}

/* x is not an ordinary positive number, or y is zero, a denormal, infinite or not a number */
static float __attribute__((noinline)) special(float x, float y)
{
	f_bits vx, vy;
	uint32_t ix, iy, sign = 0;
	int p;

	vx.f = x;
	vy.f = y;
	ix = vx.u & ~F_SIGN;
	iy = vy.u & ~F_SIGN;
	if (iy == 0 || vx.u == F_ONE)
		return 1.0f;
	if (ix > F_INF || iy > F_INF)
		return x + y;
	if (iy == F_INF) {
		if (ix == F_ONE)
			return 1.0f;
		vx.u = ((ix > F_ONE) == !(vy.u & F_SIGN)) ? F_INF : 0;
		return vx.f;
	}

	p = parity(iy);
	if (p == 1)
		sign = vx.u & F_SIGN;
	if (ix == 0 || ix == F_INF) {
		vx.u = sign | (((ix != 0) == !(vy.u & F_SIGN)) ? F_INF : 0);
		return vx.f;
	}
	if ((vx.u & F_SIGN) && p == 0)
		return (x - x) / (x - x);
	if (iy < 0x00800000)
		return 1.0f;
	if (ix < 0x00800000)
		ix = f_normalize(ix);
	return power(ix, vy.u, sign);
}

float powf(float x, float y)
{
	f_bits vx, vy;

	vx.f = x;
	vy.f = y;
	if (vx.u - 0x00800000 >= F_INF - 0x00800000 || (vy.u & ~F_SIGN) - 0x00800000 >= F_INF - 0x00800000)
		return special(x, y);
	return power(vx.u, vy.u, 0);
}
