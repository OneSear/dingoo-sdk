/* Ce que le compilateur appelle de lui-même dans libgcc pour les entiers de 64 bits : décalages, multiplications, divisions
 * et conversions. GCC 12 appelle en plus __floatundidf() et __floatundisf() pour les entiers sans signe, et __bswapsi2(),
 * __bswapdi2() et __clrsbdi2() pour ses fonctions intégrées, que GCC 4.1.2 n'a pas. */
#include "bench.h"
#include <stdio.h>

typedef unsigned long long u64;
typedef long long s64;

/* main.c */
extern void ok(const char* what, long got, long wanted);
extern u64 hidden(u64 v);
extern u64 rnd64(void);
extern u64 model_swap(u64 x, int bytes);
extern int model_sign_bits(s64 x, int bits);
extern u64 model_float(u64 x, int bits, int exponent_bit, int bias);

/* Modèles : un bit à la fois */
static u64 model_left(u64 x, int n) {
	while(n--)
		x += x;
	return x;
}
static u64 model_right(u64 x, int n, u64 sign) {
	while(n--)
		x = x >> 1 | sign;
	return x;
}
static u64 model_multiply(u64 a, u64 b) {
	u64 r = 0;
	for(; b; b >>= 1, a += a)
		if(b & 1)
			r += a;
	return r;
}

/* Fonctions à lancer avant main(), dans l'ordre de leur priorité puis celles qui n'en ont pas, et une à la fin */
static int started, order[3];
static void __attribute__((constructor)) before_main(void) { order[2] = ++started; }
#if __GNUC__ >= 5 /* GCC 4.1.2 ne connaît pas les priorités */
static void __attribute__((constructor(300))) before_second(void) { order[1] = ++started; }
static void __attribute__((constructor(200))) before_first(void) { order[0] = ++started; }
#endif
static void __attribute__((destructor)) after_main(void) { out(2, "fonction marquee destructor : appelee a la fin\n"); }

void compiler_calls(void) {
	union {
		double d;
		u64 u;
	} d;
	union {
		float f;
		u32 u;
	} f;
	char s[120];
	int i, k, count = 0, bad[5] = {0, 0, 0, 0, 0};

	for(i = 0; i < 64; i++)
		for(k = 0; k < 120; k++) {
			u64 a = rnd64() >> i, b = rnd64() >> (rnd() & 63), q, r;
			s64 sa, sb, sq, sr;
			int n = 64 - i, kind = k % 6, cut = kind < 3 ? 24 : 53, shift = rnd() & 63;
			if(k >= 60 && n > cut) {
				a = (a >> (n - cut) << (n - cut)) | 1ull << (n - cut - 1); /* milieu entre deux nombres flottants */
				a += kind % 3 - 1;
			}
			a = hidden(a);
			b = hidden(b | !b);
			sa = (s64)(k & 1 ? a : ~a);
			sb = (s64)(k & 2 ? b : ~b + !~b);
			count++;

			bad[0] += a << shift != model_left(a, shift) || a >> shift != model_right(a, shift, 0) ||
			    sa >> shift != (s64)model_right((u64)sa, shift, (u64)sa & 1ull << 63);
			bad[1] += a * b != model_multiply(a, b) || sa * sb != (s64)model_multiply((u64)sa, (u64)sb);
			q = a / b;
			r = a % b;
			sq = sa / sb;
			sr = sa % sb;
			bad[2] += r >= b || model_multiply(q, b) + r != a;
			bad[2] += (sr < 0 ? -(u64)sr : (u64)sr) >= (sb < 0 ? -(u64)sb : (u64)sb) || (sr != 0 && (sr < 0) != (sa < 0)) ||
			    model_multiply((u64)sq, (u64)sb) + (u64)sr != (u64)sa;
			d.d = (double)a;
			bad[3] += d.u != model_float(a, 53, 52, 1023) || (a >> 53 == 0 && (u64)d.d != a);
			f.f = (float)a;
			bad[3] += f.u != (u32)model_float(a, 24, 23, 127) || (a >> 24 == 0 && (u64)f.f != a);
			d.d = (double)sa;
			bad[3] += d.u != (model_float(sa < 0 ? -(u64)sa : (u64)sa, 53, 52, 1023) | (sa < 0 ? 1ull << 63 : 0));
			bad[3] += __builtin_popcountll(a) != __builtin_popcount((u32)a) + __builtin_popcount((u32)(a >> 32)) ||
			    (a && (a >> __builtin_ctzll(a) << __builtin_ctzll(a) != a || (a >> __builtin_ctzll(a) & 1) == 0)) ||
			    (a && a >> (63 - __builtin_clzll(a)) != 1);
#if __GNUC__ >= 5
			bad[4] += __builtin_bswap32((u32)a) != (u32)model_swap((u32)a, 4) || __builtin_bswap64(a) != model_swap(a, 8) ||
			    __builtin_bswap16((u16)a) != (u16)model_swap((u16)a, 2);
			bad[4] += __builtin_clrsb((int)a) != model_sign_bits((int)a, 32) || __builtin_clrsb(~(int)a) != model_sign_bits(~(int)a, 32) ||
			    __builtin_clrsbll(sa) != model_sign_bits(sa, 64) || __builtin_clrsbll(~sa) != model_sign_bits(~sa, 64);
#endif
		}
	sprintf(s, "entiers de 64 bits, %d paires : decalages", count);
	ok(s, bad[0], 0);
	ok("entiers de 64 bits : multiplications", bad[1], 0);
	ok("entiers de 64 bits : divisions et restes", bad[2], 0);
	ok("entiers de 64 bits : conversions en float et en double, bits a un, zeros au debut et a la fin", bad[3], 0);
#if __GNUC__ >= 5
	ok("__builtin_bswap16(), 32() et 64(), __builtin_clrsb() et __builtin_clrsbll()", bad[4], 0);
#endif
	/* GCC 12 range l'adresse de ces fonctions dans .init_array et .fini_array, GCC 4.1.2 dans .ctors et .dtors */
#if __GNUC__ >= 5
	ok("fonctions marquees constructor : appelees avant main()", started, 3);
	ok("  celles qui ont une priorite d'abord, la plus petite en premier", order[0] * 100 + order[1] * 10 + order[2], 123);
#else
	ok("fonction marquee constructor : appelee avant main()", started, 1);
#endif
}
