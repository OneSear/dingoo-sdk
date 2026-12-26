/* float frexpf(float x, int *exponent), float ldexpf(float x, int n), float modff(float x, float *integer) */
#include "f_bits.h"

/* An application that already has its own keeps it. */
#define WEAK __attribute__((weak))

WEAK float frexpf(float x, int *exponent)
{
	f_bits v;
	uint32_t magnitude, n;

	v.f = x;
	magnitude = v.u & ~F_SIGN;
	*exponent = 0;
	if (magnitude - 1 >= F_INF - 1)
		return x; /* 0, infinity or NaN */
	if (magnitude < 0x00800000) {
		/* a denormal */
		n = __builtin_clz(magnitude) - 8;
		*exponent = -125 - (int)n;
		magnitude <<= n;
	} else
		*exponent = (int)(magnitude >> 23) - 126;
	v.u = (v.u & F_SIGN) | (magnitude & 0x007fffff) | 0x3f000000;
	return v.f;
}

WEAK float ldexpf(float x, int n)
{
	f_bits v;
	uint32_t e;

	v.f = x;
	e = (v.u >> 23) & 0xff;
	if (e - 1 < 0xfe && e + n - 1 < 0xfe) {
		v.u += (uint32_t)n << 23;
		return v.f;
	}
	return (float)ldexp(x, n);
}

WEAK float modff(float x, float *integer)
{
	f_bits v;
	int exponent;
	uint32_t sign, fraction, n;

	v.f = x;
	sign = v.u & F_SIGN;
	exponent = (int)((v.u >> 23) & 0xff) - 127;
	if (exponent < 0) {
		v.u = sign;
		*integer = v.f;
		return x;
	}
	*integer = x;
	if (exponent >= 23) {
		if ((v.u << 1) > (F_INF << 1))
			return x; /* NaN */
		v.u = sign; /* already an integer, or infinity */
		return v.f;
	}
	fraction = v.u & (0x007fffff >> exponent);
	v.u -= fraction;
	*integer = v.f;
	v.u = sign;
	if (fraction != 0) {
		n = __builtin_clz(fraction) - 8;
		v.u += ((uint32_t)(exponent + 126 - (int)n) << 23) + (fraction << n);
	}
	return v.f;
}
