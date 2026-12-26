/* double sqrt(double x) */
#include "d_sqrt.h"

static double __attribute__((noinline)) special_root(double x)
{
	d_fix v = d_get(x);

	if (((v.high << 1) | v.low) == 0 || (v.high == D_INF && v.low == 0))
		return x;
	if (v.high >= D_INF)
		return (x - x) / (x - x);
	return sqrt(x * 18014398509481984.0) * (1.0 / 134217728.0); /* a denormal: 2^54, then 2^-27 */
}

/* The result is exact, that is to say rounded to the nearest */
double sqrt(double x)
{
	d_fix v = d_get(x), m, p, t;
	uint32_t half;

	if (v.high - 0x00100000 >= D_INF - 0x00100000)
		return special_root(x);

	/* x = 4^n * m, m being between 1/4 and 1 */
	m.high = (v.high << 11) | (v.low >> 21) | 0x80000000u;
	m.low = v.low << 11;
	if (v.high & 0x00100000)
		m = d_shift_right(m, 1);
	p = d_root(m, (v.high >> 14) & 127);

	/* 53 bits of the root, then what follows. If this is almost one half, the remainder tells how to round. */
	half = (p.low >> 10) & 1;
	t = p;
	p = d_shift_right(p, 11);
	if (((t.low - 0x380) & 0x7ff) < 0xb0) {
		t = d_mul_full(p.low, p.low);
		t.high = (m.low << 10) - t.high - ((p.high * p.low) << 1) - (t.low != 0);
		t.low = -t.low;
		t = d_sub(p, t);
		half = t.high >> 31;
	}
	p.low += half;
	return d_put((((v.high >> 1) + (0x3ff00000 >> 1)) & 0x7ff00000) - 0x00100000 + p.high + (p.low < half), p.low);
}
