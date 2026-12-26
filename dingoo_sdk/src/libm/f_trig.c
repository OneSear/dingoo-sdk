/* float sinf(float x), float cosf(float x), float tanf(float x) */
#include "d_bits.h"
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
 * An angle is a part of a turn, in 1/2^64. Whole turns are left out.
 *
 * For a large |x|, this takes the 96 bits of 2/pi from which x makes the angle, so that it is as precise as for a small one.
 */
static __inline__ d_fix large_angle(uint32_t ix)
{
	uint32_t position = (ix >> 23) - 112;
	const uint8_t *bits = two_over_pi + 18 - (position >> 3);
	uint32_t x = ((ix & 0x7fffff) | 0x800000) << (position & 7);
	uint32_t s = f_mul_high(x, word_at(bits));
	d_fix p = d_mul_full(x, word_at(bits + 4));

	p.low += s;
	p.high += (p.low < s) + x * word_at(bits + 8);
	return p;
}

/* For |x| < 128, 61 bits of 2/pi are enough. This is the angle / 2^places, places being the exponent of x - 125. */
static __inline__ d_fix part_of_angle(uint32_t ix)
{
	uint32_t m = (ix << 8) | 0x80000000u, s;
	d_fix p;

	s = f_mul_high(m, 0xc9c882a5u);
	p = d_mul_full(m, 0x145f306d);
	p.low += s;
	p.high += (p.low < s);
	return p;
}

#define FIRST_ANGLE	0x3f000000	/* 1/2 */
#define LARGE_ANGLE	0x43000000	/* 128 */

static __inline__ d_fix ordinary_angle(uint32_t ix)
{
	return d_shift_left(part_of_angle(ix), (ix >> 23) - 125);
}

/* For the other ones, but not for |x| < 2^-12 */
static __inline__ d_fix other_angle(uint32_t ix)
{
	if (ix < FIRST_ANGLE)
		return d_shift_right(part_of_angle(ix), 125 - (ix >> 23));
	return large_angle(ix);
}

#define QUARTER	0x40000000u /* of a turn, in the first word of an angle */

/*
 * The angle is an even or odd number of quarters of a turn, and r more, r being between -1/2 and 1/2 quarter. z is r * r,
 * in 1/2^32. The results are sin(r) / r and cos(r), in 1/2^31. The last constants are 1 less than they should: this makes
 * up for the parts that the multiplications leave out.
 */
#ifdef __mips__
static __inline__ void sine_and_cosine(uint32_t z, uint32_t *sine, uint32_t *cosine)
{
	uint32_t s, c, t;

	__asm__(
		"srl	%2, %3, 16\n\t"
		"li	%0, 21233\n\t"
		"mul	%0, %2, %0\n\t"
		"lui	%1, 0x1\n\t"
		"ori	%1, %1, 0xd99f\n\t"
		"mul	%1, %2, %1\n\t"
		"srl	%0, %0, 12\n\t"
		"lui	%2, 0x99\n\t"
		"ori	%2, %2, 0x6543\n\t"
		"subu	%0, %2, %0\n\t"
		"multu	%0, %3\n\t"
		"srl	%1, %1, 12\n\t"
		"lui	%2, 0x2ab\n\t"
		"ori	%2, %2, 0x89d4\n\t"
		"subu	%1, %2, %1\n\t"
		"mfhi	%0\n\t"
		"multu	%1, %3\n\t"
		"lui	%2, 0xa33\n\t"
		"ori	%2, %2, 0x5dd4\n\t"
		"subu	%0, %2, %0\n\t"
		"mfhi	%1\n\t"
		"multu	%0, %3\n\t"
		"lui	%2, 0x2078\n\t"
		"ori	%2, %2, 0x3b56\n\t"
		"subu	%1, %2, %1\n\t"
		"mfhi	%0\n\t"
		"multu	%1, %3\n\t"
		"lui	%2, 0x52ae\n\t"
		"ori	%2, %2, 0xf396\n\t"
		"subu	%0, %2, %0\n\t"
		"mfhi	%1\n\t"
		"multu	%0, %3\n\t"
		"lui	%2, 0x9de9\n\t"
		"ori	%2, %2, 0xe637\n\t"
		"subu	%1, %2, %1\n\t"
		"mfhi	%0\n\t"
		"multu	%1, %3\n\t"
		"lui	%2, 0xc90f\n\t"
		"ori	%2, %2, 0xdaa1\n\t"
		"subu	%0, %2, %0\n\t"
		"mfhi	%1\n\t"
		"lui	%2, 0x7fff\n\t"
		"ori	%2, %2, 0xffff\n\t"
		"subu	%1, %2, %1"
		: "=&d"(s), "=&d"(c), "=&d"(t) : "d"(z) : "hi", "lo");
	*sine = s;
	*cosine = c;
}

/* f_sine.S has sinf(), cosf() and this function: the sine of an angle, with this sign */
float _sinef(uint32_t high, uint32_t low, uint32_t sign);

#else
static __inline__ uint32_t sine_series(uint32_t z)
{
	uint32_t s;

	s = 0x996543 - (((z >> 16) * 21233) >> 12);
	s = F_MINUS_PRODUCT(0xa335dd4, s, z);
	s = F_MINUS_PRODUCT(0x52aef396, s, z);
	return F_MINUS_PRODUCT(0xc90fdaa1, s, z);
}

static __inline__ uint32_t cosine_series(uint32_t z)
{
	uint32_t s;

	s = 0x2ab89d4 - (((z >> 16) * 121247) >> 12);
	s = F_MINUS_PRODUCT(0x20783b56, s, z);
	s = F_MINUS_PRODUCT(0x9de9e637, s, z);
	return F_MINUS_PRODUCT(0x7fffffff, s, z);
}

static __inline__ void sine_and_cosine(uint32_t z, uint32_t *sine, uint32_t *cosine)
{
	*sine = sine_series(z);
	*cosine = cosine_series(z);
}

static float _sinef(uint32_t high, uint32_t low, uint32_t sign)
{
	uint32_t quadrant = high + QUARTER / 2, z, s, zeros;
	int32_t r = (int32_t)(high << 2); /* in 1/2^32 */
	f_bits v;

	sign ^= quadrant & F_SIGN;
	z = f_square_high(r);
	if (quadrant & QUARTER) {
		v.u = sign + 0x3e800000 + (((cosine_series(z) >> 6) + 1) >> 1);
		return v.f;
	}
	s = r >> 31;
	high = (r >> 2) ^ s;
	low ^= s;
	sign ^= s & F_SIGN;
	zeros = __builtin_clz(high);
	s = (high << zeros) | (low >> (32 - zeros));
	return f_pack(sign, f_mul_high(s, sine_series(z)), -29 - zeros);
}
#endif

/* sin(|x| + turns), with this sign. |x| is less than 1/2, or at least 128. */
float __attribute__((noinline)) _other_sinef(uint32_t ix, uint32_t sign, uint32_t turns)
{
	f_bits v;
	d_fix a;

	if (ix < 0x39800000) { /* 2^-12 */
		v.u = sign | ix;
		return turns ? 1.0f : v.f;
	}
	if (ix >= F_INF) {
		v.u = ix;
		return v.f - v.f;
	}
	a = other_angle(ix);
	return _sinef(a.high + turns, a.low, sign);
}

#ifndef __mips__
static __inline__ float any_sine(uint32_t ix, uint32_t sign, uint32_t turns)
{
	d_fix a;

	if (ix - FIRST_ANGLE >= LARGE_ANGLE - FIRST_ANGLE)
		return _other_sinef(ix, sign, turns);
	a = ordinary_angle(ix);
	return _sinef(a.high + turns, a.low, sign);
}

float sinf(float x)
{
	f_bits v;

	v.f = x;
	return any_sine(v.u & ~F_SIGN, v.u & F_SIGN, 0);
}

float cosf(float x)
{
	f_bits v;

	v.f = x;
	return any_sine(v.u & ~F_SIGN, 0, QUARTER);
}
#endif

/* The tangent of an angle, with this sign */
static float __attribute__((noinline)) tangent(uint32_t high, uint32_t low, uint32_t sign)
{
	uint32_t odd = (high + QUARTER / 2) & QUARTER, s, c, zeros;
	int32_t r = (int32_t)(high << 2);
	int exponent;

	sine_and_cosine(f_square_high(r), &s, &c);
	r >>= 31;
	high = ((int32_t)(high << 2) >> 2) ^ r;
	low ^= r;
	sign ^= r & F_SIGN;
	zeros = __builtin_clz(high);
	s = f_mul_high(s, (high << zeros) | (low >> (32 - zeros)));
	exponent = 2 - zeros;

	/* The tangent is s / c * 2^exponent, or the opposite of the inverse */
	if (odd) {
		uint32_t t = s;

		s = c;
		c = t;
		exponent = -exponent;
		sign ^= F_SIGN;
	}
	zeros = __builtin_clz(c);
	return f_pack(sign, f_mul_high(s, f_inverse(c << zeros)), exponent + zeros - 31);
}

static float __attribute__((noinline)) other_tangent(uint32_t ix, uint32_t sign)
{
	f_bits v;
	d_fix a;

	if (ix < 0x39800000) {
		v.u = sign | ix;
		return v.f;
	}
	if (ix >= F_INF) {
		v.u = ix;
		return v.f - v.f;
	}
	a = other_angle(ix);
	return tangent(a.high, a.low, sign);
}

float tanf(float x)
{
	f_bits v;
	uint32_t ix;
	d_fix a;

	v.f = x;
	ix = v.u & ~F_SIGN;
	if (ix - FIRST_ANGLE >= LARGE_ANGLE - FIRST_ANGLE)
		return other_tangent(ix, v.u & F_SIGN);
	a = ordinary_angle(ix);
	return tangent(a.high, a.low, v.u & F_SIGN);
}
