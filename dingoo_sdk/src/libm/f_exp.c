/* float expf(float x) */
#include "f_explog.h"

float expf(float x)
{
	f_bits v;
	uint32_t ix, m, high, low, fraction;
	uint64_t p;
	int e, n;

	v.f = x;
	ix = v.u & ~F_SIGN;
	if (ix >= 0x42d00000) { /* |x| >= 104 */
		if (ix > F_INF)
			return x + x;
		if (v.u & F_SIGN)
			return 0.0f;
		v.u = F_INF;
		return v.f;
	}
	if (ix < 0x33000000) /* |x| < 2^-25 */
		return 1.0f;

	/* |x| * log2(e) = p / 2^(61 - e) */
	e = (int)(ix >> 23) - 127;
	m = (ix << 7 & 0x3fffff80) | 0x40000000;
	p = (uint64_t)m * 0xb8aa3b29u + f_mul_high(m, 0x5c17f0bb);
	high = (uint32_t)(p >> 32);
	low = (uint32_t)p;
	if (e > -3) {
		n = high >> (29 - e);
		fraction = (high << (3 + e)) | (low >> (29 - e));
	} else {
		n = 0;
		fraction = high >> (-3 - e);
	}
	if (v.u & F_SIGN) {
		n = (fraction != 0) ? -n - 1 : -n;
		fraction = -fraction;
	}
	return f_exp2(0, n, fraction);
}
