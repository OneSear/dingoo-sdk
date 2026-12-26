/* float fmodf(float x, float y) */
#include "f_bits.h"

/* The result is exact */
float fmodf(float x, float y)
{
	f_bits vx, vy;
	uint32_t ix, iy, sign, rest, divisor;
	int ex, ey, n;

	vx.f = x;
	vy.f = y;
	ix = vx.u & ~F_SIGN;
	iy = vy.u & ~F_SIGN;
	sign = vx.u & F_SIGN;
	if (iy - 1 >= F_INF || ix >= F_INF)
		return (x * y) / (x * y);
	if (ix < iy)
		return x;

	ex = ix >> 23;
	ey = iy >> 23;
	rest = ix;
	divisor = iy;
	if (ex != 0)
		rest = (ix & 0x7fffff) | 0x800000;
	else
		ex = 1;
	if (ey != 0)
		divisor = (iy & 0x7fffff) | 0x800000;
	else
		ey = 1;

	/* Eight bits of the quotient at a time */
	rest %= divisor;
	for (ex -= ey; ex > 0 && rest != 0; ex -= n) {
		n = (ex < 8) ? ex : 8;
		rest = (rest << n) % divisor;
	}

	if (rest != 0) {
		n = __builtin_clz(rest) - 8;
		if (n >= ey)
			n = ey - 1; /* denormal */
		rest <<= n;
		ey -= n;
		if (rest & 0x800000)
			rest += (uint32_t)(ey - 1) << 23;
	}
	vx.u = sign | rest;
	return vx.f;
}
