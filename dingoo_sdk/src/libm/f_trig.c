/* float sinf(float x), float cosf(float x), float tanf(float x) */
#include "f_bits.h"

/* The first 200 bits of 2/pi, the last ones coming first, then 40 zeros */
static const uint8_t two_over_pi[30] = {
	0xfe, 0x41, 0x90, 0x43, 0x3c, 0x99, 0x95, 0x62, 0xdb, 0xc0, 0xdd, 0x34, 0xf5, 0xd1, 0x57, 0x27, 0xfc, 0x29, 0x15, 0x44, 0x4e, 0x6e, 0x83, 0xf9, 0xa2,
	0, 0, 0, 0, 0
};

struct unaligned_word {
	uint32_t word;
} __attribute__((packed));

#define word_at(ptr)	(((const struct unaligned_word *)(ptr))->word)

/*
 * |x| is made of n quadrants and r / 2^62 more, r being between -2^61 and 2^61. Only the last two bits of n matter.
 * This takes the 96 bits of 2/pi from which x makes the last bits of n and those of r, so that r is as precise for a
 * very large x as for a small one.
 */
static __inline__ uint32_t reduce(uint32_t ix, int64_t *r)
{
	uint32_t position = (ix >> 23) - 112;
	const uint8_t *bits = two_over_pi + 18 - (position >> 3);
	uint32_t x = ((ix & 0x7fffff) | 0x800000) << (position & 7);
	uint64_t product = (uint64_t)x * word_at(bits + 4) + f_mul_high(x, word_at(bits));
	uint32_t high = (uint32_t)(product >> 32) + x * word_at(bits + 8);
	uint32_t n = (high + 0x20000000) >> 30;

	*r = ((int64_t)(int32_t)(high - (n << 30)) << 32) | (uint32_t)product;
	return n;
}

/* Sine of n quadrants and r / 2^62 more */
static float __attribute__((noinline)) sine(uint32_t n, int64_t r, uint32_t sign)
{
	int32_t r30 = (int32_t)(r >> 32);
	uint32_t square = (uint64_t)((int64_t)r30 * r30) >> 27; /* in 1/2^33 */
	uint32_t s, high, low;
	int exponent;

	sign ^= (n & 2) << 30;
	if (n & 1) {
		/* cosine, in 1/2^31 */
		s = 0x557155 - f_mul_high(0x1d9b3, square);
		s = 0x81e0edf - f_mul_high(s, square);
		s = 0x4ef4f31d - f_mul_high(s, square);
		s = 0x80000000u - f_mul_high(s, square);
		return f_pack(sign, s, -31);
	}

	/* sine / r, in 1/2^31 */
	s = 0x132ca9 - f_mul_high(0x52f0, square);
	s = 0x28cd775 - f_mul_high(s, square);
	s = 0x295779cb - f_mul_high(s, square);
	s = 0xc90fdaa2u - f_mul_high(s, square);

	if (r < 0) {
		r = -r;
		sign ^= F_SIGN;
	}
	high = (uint32_t)(r >> 32);
	low = (uint32_t)r;
	exponent = -29;
	if (high == 0) {
		high = low;
		low = 0;
		exponent -= 32;
	}
	if (high == 0)
		return 0.0f;
	n = __builtin_clz(high);
	high = (high << n) | (low >> 1 >> (31 - n));
	return f_pack(sign, f_mul_high(high, s), exponent - (int)n);
}

float sinf(float x)
{
	f_bits v;
	uint32_t ix, n;
	int64_t r;

	v.f = x;
	ix = v.u & ~F_SIGN;
	if (ix < 0x39800000) /* |x| < 2^-12 */
		return x;
	if (ix >= F_INF)
		return x - x;
	n = reduce(ix, &r);
	return sine(n, r, v.u & F_SIGN);
}

float cosf(float x)
{
	f_bits v;
	uint32_t ix, n;
	int64_t r;

	v.f = x;
	ix = v.u & ~F_SIGN;
	if (ix < 0x39800000)
		return 1.0f;
	if (ix >= F_INF)
		return x - x;
	n = reduce(ix, &r);
	return sine(n + 1, r, 0);
}

float tanf(float x)
{
	f_bits v;
	uint32_t ix, n;
	int64_t r;

	v.f = x;
	ix = v.u & ~F_SIGN;
	if (ix < 0x39800000)
		return x;
	if (ix >= F_INF)
		return x - x;
	n = reduce(ix, &r);
	return sine(n, r, v.u & F_SIGN) / sine(n + 1, r, 0);
}
