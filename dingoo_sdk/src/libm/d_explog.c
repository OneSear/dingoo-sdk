/* double exp(double x), double log(double x), double log10(double x), double pow(double x, double y) */
#include "d_bits.h"

/* v * 2^(exponent - 1086) when d_pack() cannot make it: too large, or a denormal */
static double __attribute__((noinline)) out_of_range(uint32_t sign, d_fix v, int exponent)
{
	uint32_t n = 1 - exponent;

	if (exponent > 0)
		return d_put(sign | D_INF, 0);
	if (n >= 64)
		return d_put(sign, 0);
	if (n >= 32) {
		v.low = v.high;
		v.high = 0;
	}
	return d_pack(sign, d_shift_right(v, n & 31), 1);
}

/* 2^(i / 32) / 2 */
static const d_fix powers[32] = {
	{ 0x80000000, 0x00000000 }, { 0x82cd8698, 0xac2ba1d7 }, { 0x85aac367, 0xcc487b15 }, { 0x88980e80, 0x92da8527 },
	{ 0x8b95c1e3, 0xea8bd6e7 }, { 0x8ea4398b, 0x45cd53c0 }, { 0x91c3d373, 0xab11c336 }, { 0x94f4efa8, 0xfef70961 },
	{ 0x9837f051, 0x8db8a96f }, { 0x9b8d39b9, 0xd54e5539 }, { 0x9ef53260, 0x91a111ae }, { 0xa2704303, 0x0c496819 },
	{ 0xa5fed6a9, 0xb15138ea }, { 0xa9a15ab4, 0xea7c0ef8 }, { 0xad583eea, 0x42a14ac6 }, { 0xb123f581, 0xd2ac2590 },
	{ 0xb504f333, 0xf9de6484 }, { 0xb8fbaf47, 0x62fb9ee9 }, { 0xbd08a39f, 0x580c36bf }, { 0xc12c4cca, 0x66709456 },
	{ 0xc5672a11, 0x5506dadd }, { 0xc9b9bd86, 0x6e2f27a3 }, { 0xce248c15, 0x1f8480e4 }, { 0xd2a81d91, 0xf12ae45a },
	{ 0xd744fcca, 0xd69d6af4 }, { 0xdbfbb797, 0xdaf23755 }, { 0xe0ccdeec, 0x2a94e111 }, { 0xe5b906e7, 0x7c8348a8 },
	{ 0xeac0c6e7, 0xdd24392f }, { 0xefe4b99b, 0xdcdaf5cb }, { 0xf5257d15, 0x2486cc2c }, { 0xfa83b2db, 0x722a033a }
};

/* 2^(k / 32) * e^(-z / 32), z being less than 0.7, with the sign bit */
static __inline__ double power(uint32_t sign, int k, d_fix z)
{
	/* e^(-z / 32) = c0 - z * (c1 - z * (c2 - z * (c3 - z * c4 ...))) */
	static const d_fix terms[4] = {
		{ 0x00005555, 0x5554f215 }, { 0x001fffff, 0xfffff560 }, { 0x07ffffff, 0xffffff9f }, { 0xffffffff, 0xffffffff }
	};
	uint32_t s;
	int exponent = (k >> 5) + 1023;
	d_fix t;

	s = 0x8886b956 - d_mul_high32(0xb41bde, z.high); /* in 1/2^63 */
	s = d_mul_high32(s, z.high) << 1;
	t.low = 0xaaa90047 - s;
	t.high = 0xaa - (0xaaa90047 < s);
	t = d_mul(d_series(terms, terms + 4, t, z), powers[k & 31]);
	if ((int32_t)t.high >= 0) {
		t = d_shift_left(t, 1);
		exponent--;
	}
	if ((uint32_t)(exponent - 1) >= 2046)
		return out_of_range(sign, t, exponent);
	return d_pack(sign, t, exponent);
}

double exp(double x)
{
	d_fix v = d_get(x), r, p;
	uint32_t high = v.high & ~D_SIGN, exponent = high >> 20, m, t;

	if (high - 0x3e000000 >= 0x40900000 - 0x3e000000) {
		if (high < 0x3e000000) /* 2^-31 */
			return 1.0 + x;
		if (high >= D_INF && ((high - D_INF) | v.low))
			return x + x;
		return (v.high & D_SIGN) ? 0.0 : d_put(D_INF, 0);
	}

	/* |x| = m * ln(2) / 32 + r / 2^69 if x is negative, or m * ln(2) / 32 - r / 2^69 */
	r.high = (high << 11) | (v.low >> 21) | 0x80000000u;
	r.low = v.low << 11;
	m = 0;
	if (exponent >= 1017) {
		m = d_mul_high32(r.high, 0xb8aa3b29);
		if (!(v.high & D_SIGN))
			m += 3; /* never too low */
		m >>= 1048 - exponent;
		r = d_shift_left(r, exponent - 1017);
	} else
		r = d_shift_right(r, 1017 - exponent);
	m += !(v.high & D_SIGN);
	t = d_mul_high32(m, 0xc9e3b398);
	p = d_mul_full(m, 0xd1cf79ab);
	p.low += t;
	p.high += (p.low < t) + m * 0xb17217f7;
	if (v.high & D_SIGN)
		return power(0, -m, d_sub(r, p));
	return power(0, m, d_sub(p, r));
}

/*
 * The logarithm of x in base 2 comes from x = 2^k * z, z being between 0.708 and 1.416, and from z = (1 + r) / c. The 32
 * values of c are such that |r| < 1/64, and that c is 1 around 1: the logarithm of a number close to 1 loses no precision.
 */
typedef struct {
	uint16_t inverse;	/* c, in 1/2^10 */
	uint16_t top;		/* -log2(c), in 1/2^5, or 1 - log2(c) if c is more than 1 */
	d_fix bits;		/* the next 64 bits */
	uint32_t more;		/* and 32 more */
} logarithm_entry;

static const logarithm_entry logarithms[32] = {
	{ 1431, 0x10, { 0x8cd653f3, 0x88395d3e }, 0x83996aec },
	{ 1400, 0x11, { 0x8fadb6e2, 0xd3c19b51 }, 0x7ae88c2f },
	{ 1371, 0x12, { 0x87100c27, 0x71f3e3ce }, 0xc1b4ea45 },
	{ 1343, 0x13, { 0x7aeeb954, 0x76a6c39d }, 0xdbd968d3 },
	{ 1316, 0x14, { 0x6af4e41a, 0x1f3eb5e5 }, 0x9335aeaf },
	{ 1290, 0x15, { 0x56ca973d, 0xb6193add }, 0x3125c053 },
	{ 1265, 0x16, { 0x3e14e929, 0xc28ca939 }, 0xb3a51ccc },
	{ 1241, 0x17, { 0x20762c9b, 0x1cb070f1 }, 0xec6bf9fe },
	{ 1218, 0x17, { 0xfd8e2c1b, 0x41a15a5b }, 0x343a1403 },
	{ 1196, 0x18, { 0xd4fa70e2, 0x3c8dda4e }, 0xcd69d3b8 },
	{ 1174, 0x19, { 0xb0669e1b, 0xbeef0853 }, 0x76390d2c },
	{ 1154, 0x1a, { 0x7b794e2d, 0xfb0c3c03 }, 0xa4019c1c },
	{ 1134, 0x1b, { 0x4a18e5b2, 0x0408c9ca }, 0xa156867a },
	{ 1114, 0x1c, { 0x1c65bdb5, 0x03ce854d }, 0x2a212d94 },
	{ 1096, 0x1c, { 0xdcebd237, 0x3994aa31 }, 0xb9b6d649 },
	{ 1078, 0x1d, { 0xa0a21546, 0x6991b415 }, 0xeeb24ed0 },
	{ 1060, 0x1e, { 0x67a403cb, 0x6ae6b9f5 }, 0xf1c4af08 },
	{ 1043, 0x1f, { 0x26b84f39, 0x9bd10962 }, 0x0b796509 },
	{ 1024, 0x00, { 0x00000000, 0x00000000 }, 0x00000000 },
	{  999, 0x01, { 0x241e9ed4, 0x5468282b }, 0xb4264c37 },
	{  969, 0x02, { 0x8c782b26, 0xc8c9b388 }, 0x3dc748b5 },
	{  941, 0x03, { 0xe701c5b3, 0x749be5cd }, 0xe72c602d },
	{  915, 0x05, { 0x3226e79a, 0x01fd2e80 }, 0x2de76ad5 },
	{  890, 0x06, { 0x798e8925, 0xc7d17ab2 }, 0x9afb0620 },
	{  867, 0x07, { 0xaefefa0e, 0x40696cd8 }, 0xe9bd266e },
	{  844, 0x08, { 0xecc164ea, 0x93841ae9 }, 0x804237ec },
	{  823, 0x0a, { 0x168a0fa9, 0xdb22c97a }, 0x61454aaf },
	{  803, 0x0b, { 0x394b1bda, 0xca0bc16c }, 0x17cf7dfc },
	{  784, 0x0c, { 0x544c055f, 0xde993335 }, 0x4dbf16fb },
	{  765, 0x0d, { 0x763e6c41, 0x5a35c959 }, 0xdccfb1ae },
	{  748, 0x0e, { 0x7fd7308d, 0x6895b147 }, 0x1682ebac },
	{  731, 0x0f, { 0x8f8b250a, 0x9c4cde5c }, 0x3e133512 }
};

typedef struct {
	const logarithm_entry *entry;
	d_fix z;		/* 32 * |r| */
	uint32_t negative;	/* is r less than 0? */
	int k;			/* one less if c is more than 1 */
	uint32_t close;		/* are k and log2(c) both 0? */
} split_number;

/* Splits 2^k * x, high and low being the bits of x, a positive number which is neither a denormal nor infinite. r is exact. */
static __inline__ split_number split(uint32_t high, uint32_t low, int k)
{
	split_number s;
	uint32_t t = high - 0x3fe6a800, i = (t >> 15) & 31, c;
	d_fix p;

	high -= t & 0xfff00000;
	s.k = k + ((int32_t)t >> 20);
	s.entry = &logarithms[i];
	s.close = i == 18 && s.k == 0;
	s.k -= i < 18;
	c = s.entry->inverse;

	/* z * c, in 1/2^63 */
	t = high >= 0x3ff00000;
	high = (((high & 0xfffff) | 0x100000) << t) | (low >> 31 >> (1 - t));
	p = d_mul_full(low << t, c);
	p.high += high * c;
	s.negative = !(p.high & 0x80000000u);
	if (s.negative) {
		p.low = -p.low;
		p.high = -p.high - (p.low != 0);
	}
	s.z = d_shift_left(p, 6);
	return s;
}

/*
 * c0 - z * (c1 - z * (c2 - ... z * c8)), or c0 + z * (c1 + ...) if r is negative. c8 comes first. This gives half of
 * log2(1 + r) / r with the first terms, and the distance from log2(e) / 2 to the same number, divided by z / 32, with the
 * others.
 */
static __inline__ d_fix evaluate(const d_fix *c, d_fix z, uint32_t negative)
{
	uint32_t s;
	d_fix t;

	s = c[0].low;
	if (negative) {
		s = c[1].low + d_mul_high32(s, z.high);
		s = c[2].low + d_mul_high32(s, z.high);
		s = d_mul_high32(s, z.high);
		t.low = c[3].low + s;
		t.high = c[3].high + (t.low < s);
		return d_series_plus(c + 4, c + 9, t, z);
	}
	s = c[1].low - d_mul_high32(s, z.high);
	s = c[2].low - d_mul_high32(s, z.high);
	s = d_mul_high32(s, z.high);
	t.low = c[3].low - s;
	t.high = c[3].high - (c[3].low < s);
	return d_series(c + 4, c + 9, t, z);
}

/* log2(x) is multiplied by factor / 2^(64 + shift) */
typedef struct {
	d_fix factor;
	uint32_t shift;
} logarithm_base;

static const logarithm_base natural = { { 0xb17217f7, 0xd1cf79ac }, 0 }, decimal = { { 0x9a209a84, 0xfbcff799 }, 1 };

/* Logarithm of 2^k * x, high and low being the bits of x, a positive number which is neither a denormal nor infinite */
static double __attribute__((noinline)) logarithm(uint32_t high, uint32_t low, int k, const logarithm_base *base)
{
	static const d_fix terms[9] = {
		{ 0, 0x00148748 }, { 0, 0x02e2fbc9 }, { 0, 0x6985d81b }, { 0x0000000f, 0x6384dea0 }, { 0x0000024e, 0xed8a1e00 },
		{ 0x00005c55, 0x1d94af1e }, { 0x000f6384, 0xee1d01fe }, { 0x02e2a8ec, 0xa5705fbe }, { 0xb8aa3b29, 0x5c17f0bc }
	};
	split_number s = split(high, low, k);
	d_fix p = evaluate(terms, s.z, s.negative), w; /* log2(1 + r) = +-z * p / 16 */
	uint32_t sign = 0, exponent, n, t, top;

	if (s.close) {
		n = 0;
		if (s.z.high == 0) {
			if (s.z.low == 0)
				return 0.0;
			s.z.high = s.z.low;
			s.z.low = 0;
			n = 32;
		}
		t = __builtin_clz(s.z.high);
		w = d_mul(d_shift_left(s.z, t), p);
		exponent = 1018 - n - t;
		sign = s.negative << 31;
		if ((int32_t)w.high >= 0) {
			w = d_shift_left(w, 1);
			exponent--;
		}
	} else {
		/* top:w = k - log2(c) +- z * p / 16, in 1/2^69 */
		p = d_shift_left(d_mul(s.z, p), 1);
		top = ((uint32_t)s.k << 5) + s.entry->top;
		w = s.entry->bits;
		if (s.negative) {
			t = w.low < p.low;
			w.low -= p.low;
			n = w.high - p.high;
			top -= (w.high < p.high) | (n < t);
			w.high = n - t;
		} else {
			w.low += p.low;
			t = w.low < p.low;
			n = w.high + p.high;
			w.high = n + t;
			top += (n < p.high) | (w.high < t);
		}
		if ((int32_t)top < 0) {
			sign = D_SIGN;
			w.low = -w.low;
			t = w.low == 0;
			w.high = ~w.high + t;
			top = ~top + (t & (w.high == 0));
		}
		exponent = 1049;
		if (top == 0) {
			top = w.high;
			w.high = w.low;
			w.low = 0;
			exponent = 1017;
		}
		n = __builtin_clz(top);
		exponent -= n;
		t = (top << n) | (w.high >> 1 >> (31 - n));
		w.low = (w.high << n) | (w.low >> 1 >> (31 - n));
		w.high = t;
	}
	w = d_mul(w, base->factor);
	exponent -= base->shift;
	if ((int32_t)w.high >= 0) {
		w = d_shift_left(w, 1);
		exponent--;
	}
	return d_pack(sign, w, exponent);
}

/* x is 0, a denormal, negative, infinite or not a number */
static double __attribute__((noinline)) special_logarithm(double x, const logarithm_base *base)
{
	d_fix v = d_get(x);

	if (((v.high << 1) | v.low) == 0)
		return d_put(D_SIGN | D_INF, 0);
	if (v.high < 0x00100000) {
		v = d_get(x * 18014398509481984.0); /* 2^54 */
		return logarithm(v.high, v.low, -54, base);
	}
	if ((v.high & D_SIGN) && x == x)
		return (x - x) / (x - x);
	return x + x;
}

double log(double x)
{
	d_fix v = d_get(x);

	if (v.high - 0x00100000 >= D_INF - 0x00100000)
		return special_logarithm(x, &natural);
	return logarithm(v.high, v.low, 0, &natural);
}

double log10(double x)
{
	d_fix v = d_get(x);

	if (v.high - 0x00100000 >= D_INF - 0x00100000)
		return special_logarithm(x, &decimal);
	return logarithm(v.high, v.low, 0, &decimal);
}

typedef struct {
	uint32_t high, middle, low;
} long_fix;

/* a * b, all three being fractions. The result is 0 to 4 / 2^96 too low. */
static __inline__ long_fix long_mul(d_fix a, long_fix b)
{
	long_fix r;
#ifdef __mips__
	uint32_t x, y, z, c;

	__asm__(
		"multu	%7, %11\n\t"
		"mfhi	%3\n\t"
		"multu	%8, %10\n\t"
		"mfhi	%4\n\t"
		"multu	%7, %10\n\t"
		"addu	%2, %3, %4\n\t"
		"mflo	%5\n\t"
		"mfhi	%1\n\t"
		"multu	%8, %9\n\t"
		"sltu	%6, %2, %4\n\t"
		"addu	%2, %2, %5\n\t"
		"sltu	%5, %2, %5\n\t"
		"mflo	%3\n\t"
		"mfhi	%4\n\t"
		"multu	%7, %9\n\t"
		"addu	%1, %1, %6\n\t"
		"addu	%1, %1, %5\n\t"
		"addu	%2, %2, %3\n\t"
		"mflo	%5\n\t"
		"mfhi	%0\n\t"
		"sltu	%3, %2, %3\n\t"
		"addu	%4, %4, %3\n\t"
		"addu	%1, %1, %4\n\t"
		"sltu	%4, %1, %4\n\t"
		"addu	%1, %1, %5\n\t"
		"sltu	%5, %1, %5\n\t"
		"addu	%0, %0, %4\n\t"
		"addu	%0, %0, %5"
		: "=&r"(r.high), "=&r"(r.middle), "=&r"(r.low), "=&r"(x), "=&r"(y), "=&r"(z), "=&r"(c)
		: "r"(a.high), "r"(a.low), "r"(b.high), "r"(b.middle), "r"(b.low) : "hi", "lo");
#else
	uint64_t t = (uint64_t)a.high * b.middle, u = (uint64_t)a.low * b.high, s;

	s = (uint64_t)d_mul_high32(a.high, b.low) + d_mul_high32(a.low, b.middle) + (uint32_t)t + (uint32_t)u;
	r.low = (uint32_t)s;
	s = (s >> 32) + (t >> 32) + (u >> 32) + (uint64_t)a.high * b.high;
	r.middle = (uint32_t)s;
	r.high = (uint32_t)(s >> 32);
#endif
	return r;
}

/* (2^k * x)^y with a sign, high and low being the bits of x: a positive number, neither a denormal nor infinite */
static double __attribute__((noinline)) positive_power(uint32_t high, uint32_t low, d_fix y, int k, uint32_t sign)
{
	static const d_fix terms[9] = {
		{ 0, 0x00127a10 }, { 0, 0x0290e17c }, { 0, 0x5c551cf0 }, { 0x0000000d, 0x30bb0729 }, { 0x000001ec, 0x709dc3b1 },
		{ 0x000049dd, 0xb143bf6a }, { 0x000b8aa3, 0xb295c17e }, { 0x01ec709d, 0xc3a03fd3 }, { 0x5c551d94, 0xae0bf85e }
	};
	static const d_fix log_2 = { 0xb17217f7, 0xd1cf79ac };
	split_number s = split(high, low, k);
	d_fix t = d_mul(s.z, evaluate(terms, s.z, s.negative));
	uint32_t negative = y.high >> 31, a, b, c, top, n;
	int exponent = ((y.high >> 20) & 0x7ff) - 1022;
	long_fix v;

	/* v = log2(1 + r) / (2 * r) = log2(e) / 2 -+ t / 32 */
	a = t.high >> 5;
	b = (t.high << 27) | (t.low >> 5);
	c = t.low << 27;
	if (s.negative) {
		v.low = 0xbe87fed0 + c;
		c = v.low < c;
		v.middle = 0x5c17f0bb + b;
		b = v.middle < b;
		v.middle += c;
		b += v.middle < c;
		v.high = 0xb8aa3b29 + a + b;
	} else {
		v.low = 0xbe87fed0 - c;
		c = 0xbe87fed0 < c;
		v.middle = 0x5c17f0bb - b;
		b = 0x5c17f0bb < b;
		b += v.middle < c;
		v.middle -= c;
		v.high = 0xb8aa3b29 - a - b;
	}

	/* log2(x) = v * 2^exponent */
	if (s.close) {
		n = 0;
		if (s.z.high == 0) {
			if (s.z.low == 0)
				return d_put(sign | 0x3ff00000, 0);
			s.z.high = s.z.low;
			s.z.low = 0;
			n = 32;
		}
		top = __builtin_clz(s.z.high);
		v = long_mul(d_shift_left(s.z, top), v);
		exponent -= 4 + n + top;
		negative ^= s.negative;
	} else {
		/* top:v = k - log2(c) +- z * v / 16, in 1/2^101 */
		v = long_mul(s.z, v);
		a = (v.high << 1) | (v.middle >> 31);
		b = (v.middle << 1) | (v.low >> 31);
		c = v.low << 1;
		top = ((uint32_t)s.k << 5) + s.entry->top;
		if (s.negative) {
			v.low = s.entry->more - c;
			c = s.entry->more < c;
			v.middle = s.entry->bits.low - b;
			b = s.entry->bits.low < b;
			b += v.middle < c;
			v.middle -= c;
			v.high = s.entry->bits.high - a;
			a = s.entry->bits.high < a;
			a += v.high < b;
			v.high -= b;
			top -= a;
		} else {
			v.low = s.entry->more + c;
			c = v.low < c;
			v.middle = s.entry->bits.low + b;
			b = v.middle < b;
			v.middle += c;
			b += v.middle < c;
			v.high = s.entry->bits.high + a;
			a = v.high < a;
			v.high += b;
			a += v.high < b;
			top += a;
		}
		if ((int32_t)top < 0) {
			/* the error of 1 / 2^101 does not matter */
			negative ^= 1;
			v.low = ~v.low;
			v.middle = ~v.middle;
			v.high = ~v.high;
			top = ~top;
		}
		exponent += 27;
		if (top == 0) {
			top = v.high;
			v.high = v.middle;
			v.middle = v.low;
			v.low = 0;
			exponent -= 32;
		}
		n = __builtin_clz(top);
		exponent -= n;
		v.low = (v.middle << n) | (v.low >> 1 >> (31 - n));
		v.middle = (v.high << n) | (v.middle >> 1 >> (31 - n));
		v.high = (top << n) | (v.high >> 1 >> (31 - n));
	}

	/* y * log2(x) = v * 2^exponent = (k + t) / 32 */
	t.high = (y.high << 11) | (y.low >> 21) | 0x80000000u;
	t.low = y.low << 11;
	v = long_mul(t, v);
	exponent += 5;
	k = 0;
	if (exponent > 0) {
		if (exponent > 18)
			return d_put(negative ? sign : sign | D_INF, 0);
		k = v.high >> (32 - exponent);
		t.high = (v.high << exponent) | (v.middle >> (32 - exponent));
		t.low = (v.middle << exponent) | (v.low >> (32 - exponent));
	} else {
		n = -exponent;
		if (n >= 64)
			return d_put(sign | 0x3ff00000, 0);
		t.high = v.high;
		t.low = v.middle;
		if (n >= 32) {
			t.low = t.high;
			t.high = 0;
		}
		t = d_shift_right(t, n & 31);
	}
	if (negative)
		return power(sign, -k, d_mul(t, log_2));
	t.high = ~t.high;
	t.low = ~t.low;
	return power(sign, k + 1, d_mul(t, log_2));
}

/* The special values of x and y, which are the same as in fdlibm, and the negative numbers */
static double __attribute__((noinline)) special_power(double x, double y)
{
	d_fix vx = d_get(x), vy = d_get(y);
	uint32_t hx = vx.high & ~D_SIGN, hy = vy.high & ~D_SIGN, n, sign = 0;
	enum { FRACTION, ODD, EVEN } kind = FRACTION;
	double z;

	if ((hy | vy.low) == 0)
		return 1.0;
	if (x != x || y != y)
		return x + y;
	if (vy.low == 0) {
		if (hy == D_INF) {
			if (((hx - 0x3ff00000) | vx.low) == 0)
				return y - y;
			return (hx >= 0x3ff00000) == (vy.high >> 31) ? 0.0 : d_put(D_INF, 0);
		}
		if (hy == 0x3ff00000)
			return (vy.high & D_SIGN) ? 1.0 / x : x;
		if (vy.high == 0x40000000)
			return x * x;
		if (vy.high == 0x3fe00000 && !(vx.high & D_SIGN))
			return sqrt(x);
	}
	if (vx.high & D_SIGN) {
		if (hy >= 0x43400000)
			kind = EVEN;
		else if (hy >= 0x3ff00000) {
			/* the bits of the significand which come after the point, then the last one before it */
			n = 1075 - (hy >> 20);
			vy.high = (hy & 0xfffff) | 0x100000;
			if (n >= 32) {
				n -= 32;
				if (vy.low == 0 && (vy.high & ((1u << n) - 1)) == 0)
					kind = ((vy.high >> n) & 1) ? ODD : EVEN;
			} else if ((vy.low & ((1u << n) - 1)) == 0)
				kind = ((vy.low >> n) & 1) ? ODD : EVEN;
		}
	}
	if (vx.low == 0 && (hx == 0 || hx == 0x3ff00000 || hx == D_INF)) {
		z = d_put(hx, 0);
		if (y < 0.0)
			z = 1.0 / z;
		if ((vx.high & D_SIGN) && hx == 0x3ff00000 && kind == FRACTION)
			return (x - x) / (x - x);
		return kind == ODD ? -z : z;
	}
	if (vx.high & D_SIGN) {
		if (kind == FRACTION)
			return (x - x) / (x - x);
		sign = kind == ODD ? D_SIGN : 0;
	}
	if (hx >= 0x00100000)
		return positive_power(hx, vx.low, d_get(y), 0, sign);
	vx = d_get(d_put(hx, vx.low) * 18014398509481984.0); /* 2^54 */
	return positive_power(vx.high, vx.low, d_get(y), -54, sign);
}

double pow(double x, double y)
{
	d_fix vx = d_get(x), vy = d_get(y);

	/* negative x, or y being 0, infinite, a power of two or not a number */
	if (vx.high - 0x00100000 >= D_INF - 0x00100000 || (vy.high & ~D_SIGN) >= D_INF || (vy.low | (vy.high << 12)) == 0)
		return special_power(x, y);
	return positive_power(vx.high, vx.low, vy, 0, 0);
}
