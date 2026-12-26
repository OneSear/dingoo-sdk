/* The square root shared by sqrt(), asin(), acos() and hypot() */
#ifndef __d_sqrt_h__
#define __d_sqrt_h__

#include "d_bits.h"

extern const uint16_t _inverse_root[128]; /* from f_sqrt.c */

/*
 * Square root of m, a fraction between 1/4 and 1. index gives the place of m in the table: 0 to 63 from 1/2 to 1, then 64 to
 * 127 from 1/4 to 1/2. The result is between 1/2 and 1, and at most 110 / 2^64 too low or 40 / 2^64 too high: it can be just
 * below 1/2.
 */
static __inline__ d_fix d_root(d_fix m, uint32_t index)
{
	uint32_t r, s, u;
	d_fix p, q;

	/* r gets close to 2^31 / sqrt(m): first right to 8 bits, then to 15 and to 30 */
	r = _inverse_root[index] >> 4;
	s = (m.high >> 12) * r;		/* sqrt(m), in 1/2^31 */
	u = 0xc0005000u - (s >> 12) * r;
	r = (u >> 12) * r << 1;
	s = d_mul_high32(m.high, r);
	u = 0xbfffffffu - d_mul_high32(s, r);	/* one less, so that r does not reach 2^32 */
	r = d_mul_high32(r, u) << 1;

	/* p.high is the root, at most 9 units too low and never too high. The remainder gives the other 32 bits. */
	p = d_mul_full(m.high, r);
	p.high = ((p.high << 1) | (p.low >> 31)) - 1;
	q = d_sub(m, d_mul_full(p.high, p.high));
	s = d_mul_high32((q.high << 27) | (q.low >> 5), r);
	p.low = (s << 5) | 31;
	p.high += s >> 27;
	return p;
}

#endif
