/* float atan2f(float y, float x), float atanf(float x) */
#include "f_bits.h"

/*
 * On each of the 64 parts of [0, 1), but the first 4: atan((i + d) / 64) = a0 + d * (a1 - d * (a2 - d * a3)), d being between
 * 0 and 1. a0 is in 1/2^32, a1 and a2 in 1/2^36, and a3 in 1/2^34. The error is less than 2^-32.
 */
static const struct {
	uint32_t a0, a1, a2;
	int32_t a3;
} arctangent[60] = {
	{ 0x0ffaaddc, 0x3fc04006, 0x0fe187, -21204 },
	{ 0x13f59f0f, 0x3f9c9ba1, 0x13c3b1, -20894 },
	{ 0x17ee1826, 0x3f71418f, 0x17974f, -20527 },
	{ 0x1be39ebf, 0x3f3e5197, 0x1b59b1, -20105 },
	{ 0x1fd5ba9b, 0x3f03f0bb, 0x1f0849, -19631 },
	{ 0x23c3f5f6, 0x3ec248f9, 0x22a0ac, -19109 },
	{ 0x27adddd2, 0x3e7988fe, 0x262095, -18543 },
	{ 0x2b93023d, 0x3e29e3d6, 0x2985e9, -17935 },
	{ 0x2f72f698, 0x3dd39096, 0x2ccebc, -17290 },
	{ 0x334d51d3, 0x3d76c9ff, 0x2ff94d, -16611 },
	{ 0x3721aea5, 0x3d13ce1f, 0x33040e, -15904 },
	{ 0x3aefabbe, 0x3caaddf3, 0x35eda3, -15172 },
	{ 0x3eb6ebf2, 0x3c3c3cfb, 0x38b4e0, -14419 },
	{ 0x42771660, 0x3bc830dd, 0x3b58cc, -13649 },
	{ 0x462fd68c, 0x3b4f0100, 0x3dd8a2, -12867 },
	{ 0x49e0dc81, 0x3ad0f626, 0x4033ca, -12076 },
	{ 0x4d89dcdc, 0x3a4e5a0f, 0x4269de, -11281 },
	{ 0x512a90db, 0x39c7771a, 0x447aa5, -10484 },
	{ 0x54c2b665, 0x393c97ea, 0x466614, -9690 },
	{ 0x5852100c, 0x38ae0714, 0x482c46, -8902 },
	{ 0x5bd86508, 0x381c0ec9, 0x49cd81, -8122 },
	{ 0x5f55812e, 0x3786f88e, 0x4b4a2d, -7354 },
	{ 0x62c934e5, 0x36ef0cf6, 0x4ca2d5, -6600 },
	{ 0x66335515, 0x3654935d, 0x4dd824, -5862 },
	{ 0x6993bb0f, 0x35b7d1b1, 0x4eeadd, -5143 },
	{ 0x6cea4477, 0x35190c3c, 0x4fdbe0, -4445 },
	{ 0x7036d325, 0x34788578, 0x50ac21, -3768 },
	{ 0x73794d0d, 0x33d67dde, 0x515ca8, -3114 },
	{ 0x76b19c16, 0x333333ce, 0x51ee8b, -2485 },
	{ 0x79dfadfd, 0x328ee366, 0x5262f1, -1881 },
	{ 0x7d03742e, 0x31e9c673, 0x52bb09, -1304 },
	{ 0x801ce39e, 0x31441459, 0x52f80b, -752 },
	{ 0x832bf4a7, 0x309e0205, 0x531b35, -228 },
	{ 0x8630a2db, 0x2ff7c1e4, 0x5325ca, 270 },
	{ 0x892aece0, 0x2f5183de, 0x53190d, 740 },
	{ 0x8c1ad446, 0x2eab7553, 0x52f642, 1184 },
	{ 0x8f005d5f, 0x2e05c11d, 0x52beaa, 1601 },
	{ 0x91db8f17, 0x2d608f98, 0x527386, 1992 },
	{ 0x94ac72ca, 0x2cbc06a3, 0x52160d, 2357 },
	{ 0x97731421, 0x2c1849b3, 0x51a775, 2698 },
	{ 0x9a2f80e7, 0x2b7579d9, 0x5128eb, 3013 },
	{ 0x9ce1c8e7, 0x2ad3b5d4, 0x509b95, 3305 },
	{ 0x9f89fdc5, 0x2a331a22, 0x50008e, 3574 },
	{ 0xa22832dc, 0x2993c10e, 0x4f58ec, 3821 },
	{ 0xa4bc7d1a, 0x28f5c2c5, 0x4ea5b9, 4047 },
	{ 0xa746f2de, 0x2859356d, 0x4de7f3, 4252 },
	{ 0xa9c7abdd, 0x27be2d32, 0x4d2092, 4437 },
	{ 0xac3ec0fc, 0x2724bc61, 0x4c5080, 4604 },
	{ 0xaeac4c39, 0x268cf37d, 0x4b789e, 4753 },
	{ 0xb110688b, 0x25f6e150, 0x4a99c1, 4885 },
	{ 0xb36b31ca, 0x25629305, 0x49b4b5, 5001 },
	{ 0xb5bcc491, 0x24d01439, 0x48ca3a, 5102 },
	{ 0xb8053e2c, 0x243f6f16, 0x47db07, 5188 },
	{ 0xba44bc7e, 0x23b0ac62, 0x46e7c6, 5261 },
	{ 0xbc7b5deb, 0x2323d394, 0x45f11a, 5322 },
	{ 0xbea94145, 0x2298eaed, 0x44f79b, 5370 },
	{ 0xc0ce85b9, 0x220ff784, 0x43fbd7, 5407 },
	{ 0xc2eb4abc, 0x2188fd5f, 0x42fe53, 5434 },
	{ 0xc4ffaffb, 0x2103ff7f, 0x41ff8c, 5452 },
	{ 0xc70bd54d, 0x2080fff9, 0x40fff6, 5460 }
};

#define PI_30		0xc90fdaa2u	/* pi in 1/2^30 */
#define HALF_PI_30	0x6487ed51

/* base + or - atan(q / 2^(31 + e)), with this sign. q is less than 2^31 if e is 0. base is in 1/2^30: - if it is odd. */
static float __attribute__((noinline)) arc(uint32_t q, uint32_t e, uint32_t base, uint32_t sign)
{
	uint32_t t, d, s, angle;
	f_bits v;

	if (e < 5 && (t = q >> e) >= 0x08000000) {
		uint32_t i = (t >> 25) - 4;

		d = q << (7 - e);
		s = arctangent[i].a2 - ((arctangent[i].a3 * (int32_t)(d >> 16)) >> 14);
		s = arctangent[i].a1 - f_mul_high(s, d);
		angle = arctangent[i].a0 + (f_mul_high(s, d) >> 4);
		if (base == 0)
			return f_pack(sign, angle, -32);
		angle >>= 2;
	} else {
		/* less than 1/16 */
		t = 0;
		if (e < 32)
			t = q >> e;
		else if (e >= 126 && base == 0) {
			/* less than 2^-125, where all the numbers are multiples of 2^-149 */
			v.u = sign | ((e > 150) ? 0 : ((q >> (e - 119)) + 1) >> 1);
			return v.f;
		}
		d = f_mul_high(t, t) << 2;
		s = F_MINUS_PRODUCT(0x2aaaa06f, 0x197e4592, d);
		s = F_MINUS_PRODUCT(0x7fffffff, s, d);
		q = f_mul_high(q, s);
		if (base == 0)
			return f_pack(sign, q, -30 - (int)e);
		angle = (e < 32) ? q >> e : 0;
	}
	if (base & 1)
		angle = -angle;
	return f_pack(sign, base + angle, -30);
}

/* x or y is zero, a denormal, infinite or not a number */
static float __attribute__((noinline)) special(float y, float x)
{
	f_bits vx, vy;
	uint32_t ix, iy, angle;

	vx.f = x;
	vy.f = y;
	ix = vx.u & ~F_SIGN;
	iy = vy.u & ~F_SIGN;
	if (ix > F_INF || iy > F_INF)
		return x + y;
	if (ix != 0 && iy != 0 && ix != F_INF && iy != F_INF) {
		/* 2^24 times more. The angle does not change if the other one is large. */
		if (ix < 0x72000000 && iy < 0x72000000) {
			x *= 16777216.0f;
			y *= 16777216.0f;
		} else if (ix < iy)
			x *= 16777216.0f;
		else
			y *= 16777216.0f;
		return atan2f(y, x);
	}

	if (ix == iy && ix != 0)
		angle = (vx.u & F_SIGN) ? 0x4016cbe4 : 0x3f490fdb; /* 3 * pi / 4, pi / 4 */
	else if (iy == 0 || ix == F_INF)
		angle = (vx.u & F_SIGN) ? 0x40490fdb : 0; /* pi */
	else
		angle = 0x3fc90fdb; /* pi / 2 */
	vy.u = (vy.u & F_SIGN) | angle;
	return vy.f;
}

float atan2f(float y, float x)
{
	f_bits vx, vy;
	uint32_t ix, iy, e, q, base;

	vx.f = x;
	vy.f = y;
	ix = vx.u & ~F_SIGN;
	iy = vy.u & ~F_SIGN;
	if (ix - 0x00800000 >= F_INF - 0x00800000 || iy - 0x00800000 >= F_INF - 0x00800000)
		return special(y, x);

	/* The angle is from the nearest half axis: base, pi in 1/2^30. The last bit tells which side of it. */
	base = (vx.u & F_SIGN) ? PI_30 | 1 : 0;
	if (iy > ix) {
		uint32_t t = ix;

		ix = iy;
		iy = t;
		base = HALF_PI_30 ^ (base >> 31);
	}
	e = (ix >> 23) - (iy >> 23);
	q = f_mul_high((iy << 8) | 0x80000000u, f_inverse((ix << 8) | 0x80000000u));
	return arc(q, e, base, vy.u & F_SIGN);
}

float atanf(float x)
{
	f_bits v;
	uint32_t ix, m;

	v.f = x;
	ix = v.u & ~F_SIGN;
	if (ix - 0x39800000 >= 0x4c800000 - 0x39800000) {
		/* |x| < 2^-12 or |x| >= 2^26 */
		if (ix < 0x39800000 || ix > F_INF)
			return x;
		v.u = (v.u & F_SIGN) | 0x3fc90fdb;
		return v.f;
	}
	m = (ix << 8) | 0x80000000u;
	if (ix < F_ONE)
		return arc(m, 127 - (ix >> 23), 0, v.u & F_SIGN);
	return arc(f_inverse(m) >> 1, (ix >> 23) - 127, HALF_PI_30, v.u & F_SIGN);
}
