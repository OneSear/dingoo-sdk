/* double sin(double x), double cos(double x), double tan(double x) */
#include "d_bits.h"

/* The first bits of 2/pi */
static const uint32_t two_over_pi[40] = {
	0, 0, 0xa2f9836e, 0x4e441529, 0xfc2757d1, 0xf534ddc0, 0xdb629599, 0x3c439041, 0xfe5163ab, 0xdebbc561,
	0xb7246e3a, 0x424dd2e0, 0x06492eea, 0x09d1921c, 0xfe1deb1c, 0xb129a73e, 0xe88235f5, 0x2ebb4484, 0xe99c7026, 0xb45f7e41,
	0x3991d639, 0x835339f4, 0x9c845f8b, 0xbdf9283b, 0x1ff897ff, 0xde05980f, 0xef2f118b, 0x5a0a6d1f, 0x6d367ecf, 0x27cb09b7,
	0x4f463f66, 0x9e5fea2d, 0x7527bac7, 0xebe5f17b, 0x3d0739f7, 0x8a5292ea, 0x6bfb5fb1, 0x1f8d5d08, 0x56033046, 0xfc7b6bab
};

/*
 * What is left of |x| when n * pi/2 is removed, n being the closest whole number. r is this rest without its sign, shifted
 * so that its first bit is set, exponent is that of the same number stored as a double, and z is the square of the rest.
 */
typedef struct {
	d_fix r, z;
	uint32_t exponent, sign;
} rest;

/*
 * The rest of any number above pi/4, high and low being its bits. Returns n, or at least its last two bits.
 * This takes the 192 bits of 2/pi from which the number makes these two bits and what follows them, so that the rest is
 * precise even if x is very large, or very close to a multiple of pi/2.
 */
static uint32_t __attribute__((noinline)) reduce_any(uint32_t high, uint32_t low, rest *result)
{
	static const d_fix quarter_pi = { 0xc90fdaa2, 0x2168c235 };
	uint32_t position = (high >> 20) - 1013, shift = position & 31, product[6], n, word;
	const uint32_t *bits = two_over_pi + (position >> 5);
	uint64_t t;
	d_fix r;
	int i;

	high = (high & 0xfffff) | 0x100000;
	t = 0;
	for (i = 5; i >= 0; i--) {
		word = (bits[i] << shift) | (bits[i + 1] >> 1 >> (31 - shift));
		t = (uint64_t)low * word + (uint32_t)(t >> 32);
		product[i] = (uint32_t)t;
	}
	t = 0;
	for (i = 5; i > 0; i--) {
		word = (bits[i] << shift) | (bits[i + 1] >> 1 >> (31 - shift));
		t = (uint64_t)high * word + product[i - 1] + (uint32_t)(t >> 32);
		product[i - 1] = (uint32_t)t;
	}

	/* The product is a number of quadrants, whose first two bits are the last ones before the point */
	n = (product[0] + 0x20000000) >> 30;
	product[0] -= n << 30;
	result->sign = 0;
	if ((int32_t)product[0] < 0) {
		result->sign = D_SIGN;
		for (i = 0; i < 4; i++)
			product[i] = ~product[i];
	}
	i = product[0] ? 0 : product[1] ? 1 : 2;
	shift = __builtin_clz(product[i]);
	r.high = (product[i] << shift) | (product[i + 1] >> 1 >> (31 - shift));
	r.low = (product[i + 1] << shift) | (product[i + 2] >> 1 >> (31 - shift));
	shift += i * 32 - 3;
	r = d_mul(r, quarter_pi);
	if ((int32_t)r.high >= 0) {
		r = d_shift_left(r, 1);
		shift++;
	}
	result->r = r;
	result->exponent = 1022 - shift;
	if (shift >= 32) {
		result->z.high = 0;
		result->z.low = 0;
	} else
		result->z = d_square(d_shift_right(r, shift));
	return n;
}

/*
 * The same for |x| below 1024, unless it is very close to a multiple of pi/2: the result is then negative, and reduce_any()
 * is needed.
 */
static __inline__ int reduce(uint32_t high, uint32_t low, rest *result)
{
	uint32_t exponent = high >> 20, shift = exponent - 1012, n, r0, r1, r2, t, u, v, w;
	d_fix r;

	r.high = (high << 11) | (low >> 21) | 0x80000000u;
	r.low = low << 11;
	if (high <= 0x3fe921fb) { /* pi/4 */
		result->r = r;
		result->exponent = exponent;
		result->sign = 0;
		result->z = d_square(d_shift_right(r, 1022 - exponent));
		return 0;
	}
	if (high >= 0x40900000) /* 1024 */
		return -1;

	/* r2:r1:r0 = |x| - n * pi/2, in 1/2^95. What is above these bits does not matter, as the rest is less than one. */
	n = ((d_mul_high32(r.high, 0xa2f9836e) >> (1053 - exponent)) + 1) >> 1;
	r1 = low << shift;
	r2 = (((high & 0xfffff) | 0x100000) << shift) | (low >> (32 - shift));
#ifdef __mips__
	__asm__(
		"multu	%7, %8\n\t"
		"mflo	%2\n\t"
		"mfhi	%4\n\t"
		"multu	%7, %9\n\t"
		"negu	%2, %2\n\t"
		"sltu	%3, $0, %2\n\t"
		"mflo	%5\n\t"
		"mfhi	%6\n\t"
		"addu	%4, %4, %3\n\t"
		"mul	%3, %7, %10\n\t"
		"addu	%5, %5, %4\n\t"
		"sltu	%4, %5, %4\n\t"
		"addu	%6, %6, %4\n\t"
		"sltu	%4, %1, %5\n\t"
		"subu	%1, %1, %5\n\t"
		"subu	%0, %0, %6\n\t"
		"subu	%0, %0, %4\n\t"
		"subu	%0, %0, %3"
		: "=&r"(r2), "=&r"(r1), "=&r"(r0), "=&r"(t), "=&r"(u), "=&r"(v), "=&r"(w)
		: "r"(n), "r"(0xc4c6628b), "r"(0x2168c234), "r"(0xc90fdaa2), "0"(r2), "1"(r1) : "hi", "lo");
#else
	r0 = -(n * 0xc4c6628b);
	t = d_mul_high32(n, 0xc4c6628b) + (r0 != 0);
	u = n * 0x2168c234 + t;
	v = d_mul_high32(n, 0x2168c234) + (u < t);
	w = r1 < u;
	r1 -= u;
	r2 -= v + w + n * 0xc90fdaa2;
#endif
	t = (int32_t)r2 >> 31;
	r0 ^= t;
	r1 ^= t;
	r2 ^= t;
	if (r2 < 128)
		return -1;
	r.high = (r2 << 1) | (r1 >> 31);
	r.low = (r1 << 1) | (r0 >> 31);
	result->z = d_square(r);
	shift = __builtin_clz(r.high);
	r = d_shift_left(r, shift);
	r.low |= (r0 & 0x7fffffff) >> (31 - shift);
	result->r = r;
	result->exponent = 1022 - shift;
	result->sign = t & D_SIGN;
	return n;
}

/*
 * The first line makes the sine: r * (c0 - z * (c1 - z * (c2 - ... z * c7))), the second one half of the cosine. c7 and c6
 * come first, in 1/2^60. The error is less than 2^-64.
 */
static const d_fix terms[2][7] = {
	{
		{ 0xd5512, 0xb090462 }, { 0x0000006b, 0x9914a35f }, { 0x00002e3b, 0xc74a6611 }, { 0x000d00d0, 0x0d00c536 },
		{ 0x02222222, 0x2222215a }, { 0x2aaaaaaa, 0xaaaaaaa6 }, { 0xffffffff, 0xffffffff }
	}, {
		{ 0x63e01b, 0x47ba612b }, { 0x0000024f, 0xc9eea6f5 }, { 0x0000d00d, 0x00cdb7c5 }, { 0x002d82d8, 0x2d827e30 },
		{ 0x05555555, 0x55554ee7 }, { 0x3fffffff, 0xffffffd8 }, { 0x7fffffff, 0xffffffff }
	}
};

/* The sine divided by the rest, or half of the cosine if odd is not zero */
static __inline__ d_fix compute(uint32_t odd, d_fix z)
{
	const d_fix *c = terms[odd];
	uint32_t s;
	d_fix t;

	s = c[0].low - d_mul_high32(c[0].high, z.high);
	s = d_mul_high32(s, z.high);
	t.low = c[1].low - (s << 4);
	t.high = c[1].high - (s >> 28) - (c[1].low < (s << 4));
	return d_series(c + 2, c + 7, t, z);
}

/* Sine of the rest of a number and of some quadrants, with a sign */
static __inline__ double sine(const rest *x, uint32_t quadrants, uint32_t sign)
{
	d_fix t = compute(quadrants & 1, x->z);
	uint32_t exponent = 1023;

	sign ^= (quadrants & 2) << 30;
	if (!(quadrants & 1)) {
		t = d_mul(t, x->r);
		exponent = x->exponent;
		sign ^= x->sign;
	}
	if ((int32_t)t.high >= 0) {
		t = d_shift_left(t, 1);
		exponent--;
	}
	return d_pack(sign, t, exponent);
}

static double __attribute__((noinline)) sine_any(uint32_t high, uint32_t low, uint32_t quadrants, uint32_t sign)
{
	rest x;

	quadrants += reduce_any(high, low, &x);
	return sine(&x, quadrants, sign);
}

/* Sine of |x| and of some quadrants, with a sign. high and low are the bits of |x|, which is finite. */
static double __attribute__((noinline)) sine_of(uint32_t high, uint32_t low, uint32_t quadrants, uint32_t sign)
{
	rest x;
	int n = reduce(high, low, &x);

	if (n < 0)
		return sine_any(high, low, quadrants, sign);
	return sine(&x, quadrants + n, sign);
}

double sin(double x)
{
	d_fix v = d_get(x);
	uint32_t high = v.high & ~D_SIGN;

	if (high - 0x3e400000 >= D_INF - 0x3e400000)
		return high < D_INF ? x : x - x; /* less than 2^-27, or not a number */
	return sine_of(high, v.low, 0, v.high & D_SIGN);
}

double cos(double x)
{
	d_fix v = d_get(x);
	uint32_t high = v.high & ~D_SIGN;

	if (high - 0x3e400000 >= D_INF - 0x3e400000)
		return high < D_INF ? 1.0 : x - x;
	return sine_of(high, v.low, 1, 0);
}

double tan(double x)
{
	d_fix v = d_get(x), s, c, t;
	uint32_t high = v.high & ~D_SIGN, sign = v.high & D_SIGN, exponent;
	rest y;
	int n;

	if (high - 0x3e400000 >= D_INF - 0x3e400000)
		return high < D_INF ? x : x - x;
	n = reduce(high, v.low, &y);
	if (n < 0)
		n = reduce_any(high, v.low, &y);
	sign ^= y.sign;
	exponent = y.exponent;
	s = d_mul(compute(0, y.z), y.r);
	c = d_shift_left(compute(1, y.z), 1);
	if ((int32_t)s.high >= 0) {
		s = d_shift_left(s, 1);
		exponent--;
	}
	if (n & 1) {
		t = s;
		s = c;
		c = t;
		sign ^= D_SIGN;
		exponent = 2044 - exponent;
	}
	exponent++;
	t = d_div(s, c);
	if ((int32_t)t.high >= 0) {
		t = d_shift_left(t, 1);
		exponent--;
	}
	return d_pack(sign, t, exponent);
}
