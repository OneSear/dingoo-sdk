/* float sqrtf(float x) */
#include "f_bits.h"

/*
 * 1 / sqrt(m) at the start of each of the 64 parts of [2, 4), then of [1, 2): 20 bits, in 1/2^20. The other 12 bits tell how
 * much it decreases until the next part, in 1/2^19. The result between them is right to 2^-16. d_sqrt.h also uses this table.
 */
const uint32_t _inverse_root[128] = {
	0xb5047b2f, 0xb39eaaee, 0xb240faaf, 0xb0eb2a72, 0xaf9cea38, 0xae55fa00, 0xad1609c9, 0xabdce995,
	0xaaaa4962, 0xa97e0931, 0xa857e902, 0xa73798d4, 0xa61d18a9, 0xa508087e, 0xa3f85854, 0xa2edd82c,
	0xa1e85805, 0xa0e7b7e0, 0x9febc7bb, 0x9ef46798, 0x9e017775, 0x9d12d754, 0x9c285733, 0x9b41f714,
	0x9a5f76f5, 0x9980d6d7, 0x98a5e6ba, 0x97cea69f, 0x96fad683, 0x962a7668, 0x955d764e, 0x9493a635,
	0x93cd161d, 0x93098604, 0x9248f5ed, 0x918b65d6, 0x90d095c0, 0x9018a5aa, 0x8f635595, 0x8eb0b580,
	0x8e00b56c, 0x8d533559, 0x8ca82545, 0x8bff7532, 0x8b592520, 0x8ab5250e, 0x8a1364fd, 0x8973c4eb,
	0x88d654db, 0x883b04ca, 0x87a1b4ba, 0x870a64aa, 0x8675149b, 0x85e1b48c, 0x8550247e, 0x84c0746f,
	0x84329461, 0x83a66453, 0x831c0446, 0x82934438, 0x820c442c, 0x8186d41f, 0x8102f412, 0x8080b406,
	0xffff4fd1, 0xfe053f74, 0xfc16bf1b, 0xfa335ec6, 0xf85aae73, 0xf68c4e24, 0xf4c7ddd7, 0xf30d0d8d,
	0xf15b6d45, 0xefb2cd00, 0xee12ccbe, 0xec7b1c7d, 0xeaeb8c3f, 0xe963bc02, 0xe7e38bc8, 0xe66a9b8f,
	0xe4f8cb58, 0xe38ddb22, 0xe2298aef, 0xe0cbbabd, 0xdf742a8c, 0xde22aa5c, 0xdcd71a2f, 0xdb914a02,
	0xda50f9d7, 0xd91619ad, 0xd7e08984, 0xd6b0095c, 0xd5848935, 0xd45dd90f, 0xd33be8eb, 0xd21e98c7,
	0xd105a8a4, 0xcff12882, 0xcee0d861, 0xcdd4b841, 0xcccc9822, 0xcbc86803, 0xcac807e5, 0xc9cb67c7,
	0xc8d277ab, 0xc7dd178f, 0xc6eb2774, 0xc5fca75a, 0xc5117740, 0xc4298726, 0xc344b70d, 0xc26306f5,
	0xc18466de, 0xc0a8b6c6, 0xbfcfe6b0, 0xbef9f69a, 0xbe26c684, 0xbd56466e, 0xbc88765a, 0xbbbd4645,
	0xbaf49631, 0xba2e661e, 0xb96ab60b, 0xb8a955f8, 0xb7ea55e6, 0xb72da5d4, 0xb67325c2, 0xb5bae5b0
};

/* 0, a denormal, negative, infinite or not a number */
static float __attribute__((noinline)) special_root(float x)
{
	f_bits v;

	v.f = x;
	if ((v.u << 1) == 0 || v.u == F_INF)
		return x;
	if (v.u > F_INF)
		return (x - x) / (x - x);
	return sqrtf(x * 16777216.0f) * (1.0f / 4096.0f); /* 2^24, then 2^-12 */
}

/* The result is exact, that is to say rounded to the nearest */
float sqrtf(float x)
{
	f_bits v;
	uint32_t ix, m, r, s, t;
	int32_t rest;

	v.f = x;
	ix = v.u;
	if (ix - 0x00800000 >= F_INF - 0x00800000)
		return special_root(x);

	/* x = 4^e * m, m being between 1 and 4 and written in 1/2^30. r is 2^32 / sqrt(m). */
	t = _inverse_root[(ix >> 17) & 127];
	m = ((ix << 8) | 0x80000000u) >> ((ix >> 23) & 1);
	r = t & 0xfff;
	t -= r;
	r = t - ((r * (ix & 0x1ffff)) >> 4);

	/* The first 16 bits of the root, then 8 more from the remainder. The result is at most 1 too low. */
	s = f_mul_high(m, r) >> 15;
	rest = m - s * s;
	s = (s << 8) + ((rest * (int32_t)(r >> 20)) >> 20);

	/* Is the root closer to s + 1? */
	rest = (m << 16) - s * s;
	s += rest > (int32_t)s;
	v.u = (((ix >> 1) + (F_ONE >> 1)) & F_INF) - 0x00800000 + s;
	return v.f;
}
