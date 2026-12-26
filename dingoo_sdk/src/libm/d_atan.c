/* double atan(double x), double atan2(double y, double x), double asin(double x), double acos(double x) */
#include "d_sqrt.h"

/* atan(i / 16) */
static const d_fix arcs[17] = {
	{ 0x00000000, 0x00000000 }, { 0x0ffaaddb, 0x967ef4e3 }, { 0x1fd5ba9a, 0xac2f6dc6 }, { 0x2f72f697, 0x9cb6044d },
	{ 0x3eb6ebf2, 0x5901bac5 }, { 0x4d89dcdc, 0x1faf2f35 }, { 0x5bd86507, 0x937bc23a }, { 0x6993bb0f, 0x308ff2db },
	{ 0x76b19c15, 0x86ed3da3 }, { 0x832bf4a6, 0xd9867e2a }, { 0x8f005d5e, 0xf7f59f9b }, { 0x9a2f80e6, 0x71bdda20 },
	{ 0xa4bc7d19, 0x34f70924 }, { 0xaeac4c38, 0xb4d8c080 }, { 0xb8053e2b, 0xc2319e74 }, { 0xc0ce85b8, 0xac526641 },
	{ 0xc90fdaa2, 0x2168c235 }
};

#define NEGATIVE_X	1 /* the angle is on the left side */

/*
 * Angle of the point (x, y * 2^n), with a sign. The first bits of x and y are set. x is negative if NEGATIVE_X is set in
 * sign, whose first bit is the one of the result. If x is positive, y * 2^n / x is at least 2^-31.
 */
static double __attribute__((noinline)) arc(d_fix y, d_fix x, int n, uint32_t sign)
{
	/* atan(q) / q = c0 - z * (c1 - z * (c2 - z * (c3 - z * c4))), z being (16 * q)^2 and |q| at most 1/32 */
	static const d_fix terms[2] = { { 0x00555555, 0x555553b0 }, { 0xffffffff, 0xffffffff } };
	int swapped = n > 0 || (n == 0 && (y.high > x.high || (y.high == x.high && y.low > x.low)));
	int exponent, negative = 0;
	uint32_t i = 0, s, t;
	d_fix q, z, u, base;

	if (swapped) {
		q = y;
		y = x;
		x = q;
	} else
		n = -n;

	/* y is y / 2^n now. q = (y - i/16 * x) / (x + i/16 * y), i being the whole number closest to 16 * y / x. */
	if (n < 6) {
		t = x.high >> 12;
		i = ((y.high >> n >> 8) + (t >> 1)) / t;
	}
	if (i) {
		z = d_shift_right(x, 5 - n);
		q = d_mul_full(z.low, i);
		q.high += z.high * i;
		q = d_sub(d_shift_right(y, 1), q);
		y = d_shift_right(y, n + 5);
		z = d_mul_full(y.low, i);
		z.high += y.high * i;
		x = d_add(d_shift_right(x, 1), z);
		if ((int32_t)q.high < 0) {
			negative = 1;
			q.low = -q.low;
			q.high = ~q.high + (q.low == 0);
		}
		if (q.high == 0) {
			q.high = q.low;
			q.low = 0;
			n += 32;
		}
		if (q.high) {
			t = __builtin_clz(q.high);
			q = d_shift_left(q, t);
			n += t;
		} else
			n = 64;
		y = q;
		if ((int32_t)x.high >= 0) {
			x = d_shift_left(x, 1);
			n--;
		}
	}
	exponent = -n;
	if (n < 64) {
		/* q * 2^exponent */
		q = d_div(y, x);
		exponent++;
		if ((int32_t)q.high >= 0) {
			q = d_shift_left(q, 1);
			exponent--;
		}
		t = -4 - exponent;
		z = d_square(d_shift_right(q, t < 32 ? t : 31));
		s = 0x92491896u - d_mul_high32(0x718e3f, z.high); /* in 1/2^58 */
		s = d_mul_high32(s, z.high);
		u.low = 0x3332f378 - (s << 6);
		u.high = 0x3333 - (s >> 26) - (0x3332f378 < (s << 6));
		q = d_mul(q, d_series(terms, terms + 2, u, z));
	}
	if (i == 0 && !swapped && !(sign & NEGATIVE_X)) {
		if ((int32_t)q.high >= 0) {
			q = d_shift_left(q, 1);
			exponent--;
		}
		return d_pack(sign, q, 1022 + exponent);
	}

	/* base is the angle between 0 and pi/4, then the final one in 1/2^62 */
	n = -exponent;
	if (n >= 32) {
		q.low = n < 64 ? q.high : 0;
		q.high = 0;
	}
	q = d_shift_right(q, n & 31);
	base = negative ? d_sub(arcs[i], q) : d_add(arcs[i], q);
	exponent = 1022;
	if (swapped || (sign & NEGATIVE_X)) {
		q.high = swapped ? 0x6487ed51 : 0xc90fdaa2;
		q.low = swapped ? 0x10b4611a : 0x2168c235;
		base = d_shift_right(base, 2);
		base = swapped && (sign & NEGATIVE_X) ? d_add(q, base) : d_sub(q, base);
		exponent = 1024;
	}
	t = __builtin_clz(base.high);
	return d_pack(sign & D_SIGN, d_shift_left(base, t), exponent - t);
}

static __inline__ d_fix significand(uint32_t high, uint32_t low)
{
	d_fix r;

	r.high = (high << 11) | (low >> 21) | 0x80000000u;
	r.low = low << 11;
	return r;
}

double atan(double x)
{
	static const d_fix one = { 0x80000000, 0 };
	d_fix v = d_get(x);
	uint32_t high = v.high & ~D_SIGN;

	if (high < 0x3e400000) /* 2^-27 */
		return x;
	if (high >= D_INF && ((high - D_INF) | v.low))
		return x + x;
	return arc(significand(high, v.low), one, (int)(high >> 20) - 1023, v.high & D_SIGN);
}

/* 0, denormals, infinities, or not numbers */
static double __attribute__((noinline)) special_angle(double y, double x)
{
	d_fix vy = d_get(y), vx = d_get(x);
	uint32_t hy = vy.high & ~D_SIGN, hx = vx.high & ~D_SIGN, sign = vy.high & D_SIGN;
	int n = 0;

	if (x != x || y != y)
		return x + y;
	if (hy == D_INF) {
		if (hx != D_INF)
			return d_put(sign | 0x3ff921fb, 0x54442d18); /* pi/2 */
		if (vx.high & D_SIGN)
			return d_put(sign | 0x4002d97c, 0x7f3321d2); /* 3 * pi/4 */
		return d_put(sign | 0x3fe921fb, 0x54442d18); /* pi/4 */
	}
	if ((hy | vy.low) == 0 || hx == D_INF) {
		if (vx.high & D_SIGN)
			return d_put(sign | 0x400921fb, 0x54442d18); /* pi */
		return d_put(sign, 0);
	}
	if ((hx | vx.low) == 0)
		return d_put(sign | 0x3ff921fb, 0x54442d18);
	if (hy < 0x00100000) {
		vy = d_get(y * 18014398509481984.0); /* 2^54 */
		hy = vy.high & ~D_SIGN;
		n = -54;
	}
	if (hx < 0x00100000) {
		vx = d_get(x * 18014398509481984.0);
		hx = vx.high & ~D_SIGN;
		n += 54;
	}
	n += (int)(hy >> 20) - (int)(hx >> 20);
	if (n < -30 && !(vx.high & D_SIGN))
		return y / x;
	return arc(significand(hy, vy.low), significand(hx, vx.low), n, sign | (vx.high >> 31));
}

double atan2(double y, double x)
{
	d_fix vy = d_get(y), vx = d_get(x);
	uint32_t hy = vy.high & ~D_SIGN, hx = vx.high & ~D_SIGN;
	int n = (int)(hy >> 20) - (int)(hx >> 20);

	if (hy - 0x00100000 >= D_INF - 0x00100000 || hx - 0x00100000 >= D_INF - 0x00100000)
		return special_angle(y, x);
	if (n < -30 && !(vx.high & D_SIGN))
		return y / x;
	return arc(significand(hy, vy.low), significand(hx, vx.low), n, (vy.high & D_SIGN) | (vx.high >> 31));
}

/* r = sqrt(1 - x^2) * 2^n, high and low being the bits of |x|, which is less than 1. The first bit of r is set. */
static __inline__ int other_side(uint32_t high, uint32_t low, d_fix *r)
{
	uint32_t shift = 1022 - (high >> 20), t, n = 0;
	d_fix a, b;

	if (shift >= 32) {
		r->high = 0xffffffff;
		r->low = 0xffffffff;
		return 0;
	}
	a = d_shift_right(significand(high, low), shift);
	b = d_shift_right(a, 1); /* (1 + |x|) / 2 */
	b.high |= 0x80000000u;
	a.low = -a.low; /* 1 - |x| */
	a.high = ~a.high + (a.low == 0);
	if (a.high == 0) {
		a.high = a.low;
		a.low = 0;
		n = 32;
	}
	t = __builtin_clz(a.high);
	n += t;
	a = d_mul(d_shift_left(a, t), b);

	/* 1 - x^2 = 2 * a / 2^n. a has to be between 1/4 and 1, and n odd. */
	if (n & 1) {
		/* a is between 1/4 and 1 */
		t = (int32_t)a.high < 0 ? (a.high >> 25) & 63 : 64 + ((a.high >> 24) & 63);
	} else if ((int32_t)a.high < 0) {
		a = d_shift_right(a, 1);
		n--;
		t = 64 + ((a.high >> 24) & 63);
	} else {
		a = d_shift_left(a, 1);
		n++;
		t = (a.high >> 25) & 63;
	}
	*r = d_root(a, t);
	if ((int32_t)r->high >= 0) {
		r->high = 0x80000000u;
		r->low = 0;
	}
	return ((int)n - 1) >> 1;
}

double asin(double x)
{
	d_fix v = d_get(x), r;
	uint32_t high = v.high & ~D_SIGN;
	int n;

	if (high - 0x3e400000 >= 0x3ff00000 - 0x3e400000) {
		if (high < 0x3e400000)
			return x;
		if (((high - 0x3ff00000) | v.low) == 0)
			return d_put((v.high & D_SIGN) | 0x3ff921fb, 0x54442d18);
		return (x - x) / (x - x);
	}
	n = other_side(high, v.low, &r);
	return arc(significand(high, v.low), r, (int)(high >> 20) - 1022 + n, v.high & D_SIGN);
}

double acos(double x)
{
	d_fix v = d_get(x), r;
	uint32_t high = v.high & ~D_SIGN;
	int n;

	if (high - 0x3c600000 >= 0x3ff00000 - 0x3c600000) {
		if (high < 0x3c600000) /* 2^-57 */
			return d_put(0x3ff921fb, 0x54442d18);
		if (((high - 0x3ff00000) | v.low) == 0)
			return (v.high & D_SIGN) ? d_put(0x400921fb, 0x54442d18) : 0.0;
		return (x - x) / (x - x);
	}
	n = other_side(high, v.low, &r);
	return arc(r, significand(high, v.low), 1022 - (int)(high >> 20) - n, v.high >> 31);
}
