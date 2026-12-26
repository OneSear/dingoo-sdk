/* float logf(float x), float log10f(float x) */
#include "f_explog.h"

static float logarithm(uint32_t ix, uint32_t factor);

/* Zero, a denormal, a negative number, infinite or not a number */
static float __attribute__((noinline)) special(uint32_t ix, uint32_t factor)
{
	f_bits v;

	if ((ix << 1) == 0) {
		v.u = F_SIGN | F_INF;
		return v.f;
	}
	v.u = ix;
	if (ix == F_INF)
		return v.f;
	if (ix > F_INF)
		return (v.f - v.f) / (v.f - v.f);
	return logarithm(f_normalize(ix), factor);
}

/* log2(x) * factor / 2^32 */
static float __attribute__((noinline)) logarithm(uint32_t ix, uint32_t factor)
{
	uint32_t sign, zeros;
	int places;
	d_fix l;

	l = f_log2(ix, 0, &places);
	sign = (uint32_t)((int32_t)l.high >> 31);
	l.high ^= sign;
	l.low ^= sign;
	if (l.high == 0)
		return 0.0f;
	zeros = __builtin_clz(l.high);
	l.high = (l.high << zeros) | (l.low >> (32 - zeros));
	return f_pack(sign << 31, f_mul_high(l.high, factor), 32 - places - (int)zeros);
}

float logf(float x)
{
	f_bits v;

	v.f = x;
	if (v.u - 0x00800000 >= F_INF - 0x00800000)
		return special(v.u, 0xb17217f8u);
	return logarithm(v.u, 0xb17217f8u); /* ln(2) */
}

float log10f(float x)
{
	f_bits v;

	v.f = x;
	if (v.u - 0x00800000 >= F_INF - 0x00800000)
		return special(v.u, 0x4d104d42);
	return logarithm(v.u, 0x4d104d42); /* log10(2) */
}
