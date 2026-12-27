/* float roundf(float x) */
#include "f_bits.h"

/* To the nearest integer. The one away from zero if x is halfway. */
float roundf(float x)
{
	f_bits v;
	int exponent;
	uint32_t half;

	v.f = x;
	exponent = ((v.u >> 23) & 0xff) - 127;
	if (exponent >= 23)
		return (exponent == 128) ? x + x : x; /* already an integer, infinity or NaN */
	if (exponent < 0) {
		/* |x| is less than 1: 1 from one half, with the sign of x */
		v.u = (v.u & F_SIGN) | (exponent == -1 ? F_ONE : 0);
		return v.f;
	}
	/* A carry goes up to the exponent */
	half = 0x00400000u >> exponent;
	v.u = (v.u + half) & -(half * 2);
	return v.f;
}
