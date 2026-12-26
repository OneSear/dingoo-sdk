/* The square root shared by sqrt(), asin(), acos() and hypot() */
#ifndef __d_sqrt_h__
#define __d_sqrt_h__

#include "d_bits.h"

extern const uint32_t _inverse_root[128]; /* from f_sqrt.c */

/*
 * Square root of m, a fraction between 1/4 and 1. The 21 bits of place tell where m is in the table: the first one is set if
 * m is less than 1/2, and the others are the ones that follow the first bit of m. The result is between 1/2 and 1, and at
 * most 100 / 2^64 too low or 40 / 2^64 too high: it can be just below 1/2.
 */
static __inline__ d_fix d_root(d_fix m, uint32_t place)
{
	uint32_t r, s, t, u;
	d_fix p, q;

	/* r gets close to 2^31 / sqrt(m): right to 16 bits, then to 32 */
	t = _inverse_root[(place >> 14) & 127];
	r = t & 0xfff;
	t -= r;
	r = t - ((r * (place & 0x3fff)) >> 1);
	s = d_mul_high32(m.high, r);
	u = 0xbfffffffu - d_mul_high32(s, r);	/* one less, so that r does not reach 2^32 */
	r = d_mul_high32(r, u) << 1;

	/* p.high is the root, at most 8 units too low and never too high. The remainder gives the other 32 bits. */
	p = d_mul_full(m.high, r);
	p.high = ((p.high << 1) | (p.low >> 31)) - 1;
	q = d_sub(m, d_mul_full(p.high, p.high));
	s = d_mul_high32((q.high << 27) | (q.low >> 5), r);
	p.low = (s << 5) | 31;
	p.high += s >> 27;
	return p;
}

/* The place of m, high being its first word */
static __inline__ uint32_t d_root_place(uint32_t high)
{
	uint32_t below_half = !(high >> 31);

	return (below_half << 20) | ((high << below_half >> 11) & 0xfffff);
}

#endif
