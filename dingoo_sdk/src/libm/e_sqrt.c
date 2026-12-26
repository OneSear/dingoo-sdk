/* double __ieee754_sqrt(double x), called by sqrt() and by the functions that need a root */
#include "fdlibm.h"
#include "f_bits.h"

extern const uint16_t _inverse_root[128]; /* from f_sqrt.c */

/* The result is exact, that is to say rounded to the nearest. The method is that of sqrtf(), with one more step. */
double __ieee754_sqrt(double x)
{
	uint32_t high, low, mh, ml, r, s, d, u, exponent;
	uint64_t p, q;

	high = __HI(x);
	low = __LO(x);
	exponent = 0;
	if (high - 0x00100000 >= 0x7ff00000 - 0x00100000) {
		if (((high << 1) | low) == 0 || (high == 0x7ff00000 && low == 0))
			return x;
		if (high >= 0x7ff00000)
			return (x - x) / (x - x);
		/* denormal */
		x *= 4503599627370496.0; /* 2^52 */
		high = __HI(x);
		low = __LO(x);
		exponent = 26 << 20;
	}

	/* x = 4^e * m, m being in [1, 4) and written in 1/2^62 */
	mh = (high << 11) | (low >> 21) | 0x80000000u;
	ml = low << 11;
	if (high & 0x00100000) {
		ml = (ml >> 1) | (mh << 31);
		mh >>= 1;
	}
	exponent = (((high >> 1) + (0x3ff00000 >> 1)) & 0x7ff00000) - exponent;

	/* r gets close to 1 / sqrt(m), and s to sqrt(m) */
	r = (uint32_t)_inverse_root[(high >> 14) & 127] << 16;
	s = f_mul_high(mh, r);
	d = f_mul_high(s, r);
	u = 0xc0000000u - d;
	r = f_mul_high(r, u) << 1;
	s = f_mul_high(s, u) << 1;
	d = f_mul_high(s, r);
	u = 0xc0000000u - d;
	r = f_mul_high(r, u) << 1;

	/* The last step computes with 64 bits: p is s, and q is d then u */
	p = (uint64_t)mh * r + f_mul_high(ml, r);
	s = (uint32_t)(p >> 32);
	q = (uint64_t)s * r + f_mul_high((uint32_t)p, r);
	q = 0xc000000000000000ULL - q;
	u = (uint32_t)(q >> 32);
	p = (uint64_t)s * u + f_mul_high(s, (uint32_t)q) + f_mul_high((uint32_t)p, u);
	p = (p - 2) >> 9; /* the root is between p and p + 1 */

	/* Is it closer to p + 1? */
	q = ((uint64_t)(ml << 10) << 32) - p * p;
	p += (p - q) >> 63;
	__HI(x) = ((uint32_t)(p >> 32) & 0x000fffff) | exponent;
	__LO(x) = (uint32_t)p;
	return x;
}
