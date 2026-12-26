/* double ldexp(double x, int n), double scalbn(double x, int n) */
#include <errno.h>
#include "d_bits.h"

/* x or the result is 0, a denormal, infinity, or not a number */
static double __attribute__((noinline)) special_scale(double x, int n)
{
	d_fix v = d_get(x);
	int e = (v.high >> 20) & 0x7ff;

	if (e == 0x7ff || ((v.high << 1) | v.low) == 0)
		return x + x;
	if (e == 0) {
		v = d_get(x * 18014398509481984.0); /* 2^54 */
		e = (int)((v.high >> 20) & 0x7ff) - 54;
	}
	if (n > 5000)
		n = 5000;
	if (n < -5000)
		n = -5000;
	n += e;
	v.high &= 0x800fffff;
	if (n > 0x7fe)
		return d_put((v.high & D_SIGN) | D_INF, 0);
	if (n > 0)
		return d_put(v.high | (uint32_t)n << 20, v.low);
	if (n <= -54)
		return d_put(v.high & D_SIGN, 0);
	return d_put(v.high | (uint32_t)(n + 54) << 20, v.low) * (1.0 / 18014398509481984.0); /* a denormal */
}

static double __attribute__((noinline)) checked_scale(double x, int n)
{
	double r = special_scale(x, n);

	/* the result is 0 or infinity, but not x */
	if (r != x && (r == 0 || r - r != 0))
		errno = ERANGE;
	return r;
}

double scalbn(double x, int n)
{
	d_fix v = d_get(x);
	uint32_t e = (v.high >> 20) & 0x7ff;

	if (e - 1 < 0x7fe && e + n - 1 < 0x7fe)
		return d_put(v.high + ((uint32_t)n << 20), v.low);
	return special_scale(x, n);
}

double ldexp(double x, int n)
{
	d_fix v = d_get(x);
	uint32_t e = (v.high >> 20) & 0x7ff;

	if (e - 1 < 0x7fe && e + n - 1 < 0x7fe)
		return d_put(v.high + ((uint32_t)n << 20), v.low);
	return checked_scale(x, n);
}
