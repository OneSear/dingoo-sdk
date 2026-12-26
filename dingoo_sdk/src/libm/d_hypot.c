/* double hypot(double x, double y) */
#include "d_sqrt.h"

/* 0, denormals, infinities, or not numbers */
static double __attribute__((noinline)) special_length(double x, double y)
{
	d_fix vx = d_get(x), vy = d_get(y);

	vx.high &= ~D_SIGN;
	vy.high &= ~D_SIGN;
	if ((vx.high == D_INF && vx.low == 0) || (vy.high == D_INF && vy.low == 0))
		return d_put(D_INF, 0);
	if (vx.high >= D_INF || vy.high >= D_INF)
		return x + y;
	if ((vx.high | vx.low) == 0)
		return d_put(vy.high, vy.low);
	if ((vy.high | vy.low) == 0)
		return d_put(vx.high, vx.low);
	if (vx.high >= 0x04000000)
		return d_put(vx.high, vx.low);
	if (vy.high >= 0x04000000)
		return d_put(vy.high, vy.low);
	return hypot(x * 18014398509481984.0, y * 18014398509481984.0) * (1.0 / 18014398509481984.0); /* 2^54 */
}

double hypot(double x, double y)
{
	d_fix vx = d_get(x), vy = d_get(y), a, b;
	uint32_t t, carry;
	int ex, ey;

	vx.high &= ~D_SIGN;
	vy.high &= ~D_SIGN;
	if (vx.high - 0x00100000 >= D_INF - 0x00100000 || vy.high - 0x00100000 >= D_INF - 0x00100000)
		return special_length(x, y);
	if (vx.high < vy.high) {
		a = vx;
		vx = vy;
		vy = a;
	}
	ex = (int)(vx.high >> 20);
	ey = ex - (int)(vy.high >> 20);
	if (ey > 27)
		return d_put(vx.high, vx.low);

	/* x^2 + y^2, x being between 1/2 and 1 */
	a.high = (vx.high << 11) | (vx.low >> 21) | 0x80000000u;
	a.low = vx.low << 11;
	b.high = (vy.high << 11) | (vy.low >> 21) | 0x80000000u;
	b.low = vy.low << 11;
	a = d_square(a);
	b = d_square(d_shift_right(b, ey));
	a.low += b.low;
	t = a.high + b.high;
	carry = t < a.high;
	a.high = t + (a.low < b.low);
	carry |= a.high < t;
	if (carry) {
		a = d_shift_right(a, 2);
		a.high |= 0x40000000;
		if (++ex == 2047)
			return HUGE_VAL * 1.0;
	}
	a = d_root(a, (int32_t)a.high < 0 ? (a.high >> 25) & 63 : 64 + ((a.high >> 24) & 63));
	if ((int32_t)a.high >= 0) {
		/* just below 1/2 */
		a.high = 0x80000000u;
		a.low = 0;
	}
	return d_pack(0, a, ex);
}
