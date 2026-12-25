/* float fabsf(float x), float floorf(float x), float ceilf(float x) */
#include "f_bits.h"

float fabsf(float x)
{
	f_bits v;

	v.f = x;
	v.u &= ~F_SIGN;
	return v.f;
}

/* Rounds down, or up */
static __inline__ float round_to(float x, int up)
{
	f_bits v;
	int exponent;
	uint32_t mask;
	int away; /* from zero */

	v.f = x;
	exponent = ((v.u >> 23) & 0xff) - 127;
	if (exponent >= 23)
		return (exponent == 128) ? x + x : x; /* already an integer, infinity or NaN */
	away = ((int32_t)v.u < 0) ? !up : up;
	if (exponent < 0) {
		if ((v.u << 1) == 0)
			return x;
		if (away)
			return up ? 1.0f : -1.0f;
		return up ? -0.0f : 0.0f;
	}
	mask = 0x007fffff >> exponent;
	if (v.u & mask) {
		if (away)
			v.u += mask;
		v.u &= ~mask;
	}
	return v.f;
}

float floorf(float x)
{
	return round_to(x, 0);
}

float ceilf(float x)
{
	return round_to(x, 1);
}
