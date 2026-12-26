/* float logf(float x) */
#include "f_explog.h"

/* -ln(inverse[i] / 512), in 1/2^56 */
static const int64_t logarithm[16] = {
	-0x55d9dc5d1569b1LL, -0x4ae4c0eae27492LL, -0x409d3705b08cbdLL, -0x364f2fdc8c6417LL,
	-0x2cd59a84e55aa2LL, -0x236e55aa5ecf40LL, -0x1a1ef1d8061cd4LL, -0x116536eea37ae1LL,
	-0x953f6110a743aLL, 0, 0xdde75fe347a10LL, 0x1c885801bc4b23LL,
	0x2a4fcbc9436b1aLL, 0x37a10e7077b15aLL, 0x445e3a089f91efLL, 0x5066d08f57a31dLL
};

/* ln(x) * factor / 2^32, or ln(x) if factor is 0. log10f() also calls it. */
float _logf_times(float x, uint32_t factor)
{
	f_bits v;
	uint32_t ix, i, s, sign;
	int32_t r, w;
	int64_t l;
	int k, zeros, exponent;

	v.f = x;
	ix = v.u;
	if (ix - 0x00800000 >= F_INF - 0x00800000) {
		if ((ix << 1) == 0) {
			v.u = F_SIGN | F_INF;
			return v.f;
		}
		if (ix == F_INF)
			return x;
		if (ix > F_INF)
			return (x - x) / (x - x);
		ix = f_normalize(ix);
	}

	r = f_split(ix, &k, &i);

	/* ln(1 + r) / r, in 1/2^31 */
	w = r << 3;
	s = 6560 + f_mul_high_signed(-342, w);
	s = -131072 + f_mul_high_signed(s, w);
	s = 2796202 + f_mul_high_signed(s, w);
	s = -67108864 + f_mul_high_signed(s, w);
	s = f_mul_high_signed(s, w); /* without its first bit, 2^31 */

	l = (int64_t)r * (int32_t)s + ((int64_t)r << 31); /* in 1/2^64 */
	exponent = -32;
	if ((k | (i ^ 9)) != 0) {
		l = (l >> 8) + logarithm[i] + (((int64_t)k * 0x58b90bfcu) << 25);
		exponent = -24;
	}
	if (l == 0)
		return 0.0f;
	sign = 0;
	if (l < 0) {
		l = -l;
		sign = F_SIGN;
	}
	s = f_first_bits(l, &zeros);
	if (factor)
		s = f_mul_high(s, factor);
	return f_pack(sign, s, exponent - zeros);
}

float logf(float x)
{
	return _logf_times(x, 0);
}
