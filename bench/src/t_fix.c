/* Virgule fixe : SDK contre versions réécrites, résultats et durées (parties 3.7, 4 et A.4). */
#include "bench.h"
#include <sml/fixmath.h>
static inline fix16_t i_mul(fix16_t a, fix16_t b) { return (fix16_t)((((int64_t)a * b) + 0x8000) >> 16); }
/* division de 64 par 32 bits à partir de l'instruction divu (algorithme divlu de Hacker's Delight) */
static u32 divlu(u32 u1, u32 u0, u32 v) {
	u32 q1, q0, un32, un21, un10, vn1, vn0, un1, un0, rh;
	int s = __builtin_clz(v);
	v <<= s;
	vn1 = v >> 16;
	vn0 = v & 0xFFFF;
	un32 = s ? (u1 << s) | (u0 >> (32 - s)) : u1;
	un10 = u0 << s;
	un1 = un10 >> 16;
	un0 = un10 & 0xFFFF;
	q1 = un32 / vn1;
	rh = un32 - q1 * vn1;
	while(q1 >= 65536 || q1 * vn0 > ((rh << 16) | un1)) {
		q1--;
		rh += vn1;
		if(rh >= 65536)
			break;
	}
	un21 = (un32 << 16) + un1 - q1 * v;
	q0 = un21 / vn1;
	rh = un21 - q0 * vn1;
	while(q0 >= 65536 || q0 * vn0 > ((rh << 16) | un0)) {
		q0--;
		rh += vn1;
		if(rh >= 65536)
			break;
	}
	return (q1 << 16) + q0;
}
static fix16_t n_div(fix16_t a, fix16_t b) {
	int64_t n = ((int64_t)a << 16) + (b >> 1);
	uint64_t u = n < 0 ? -(uint64_t)n : (uint64_t)n;
	u32 d = b < 0 ? -(u32)b : (u32)b, h = (u32)(u >> 32), q;
	if(h >= d)
		return (fix16_t)(n / b);
	q = h ? divlu(h, (u32)u, d) : (u32)u / d;
	return ((n < 0) != (b < 0)) ? -q : q;
}
static fix16_t n_sqrt(fix16_t v) {
	u32 num = v, res = 0, bit;
	int n;
	if(v <= 0)
		return 0;
	bit = 1u << ((31 - __builtin_clz(num)) & ~1);
	for(n = 0; n < 2; n++) {
		while(bit) {
			u32 t = res + bit;
			res >>= 1;
			if(num >= t) {
				num -= t;
				res += bit;
			}
			bit >>= 2;
		}
		if(n == 0) {
			if(num > 65535) {
				num -= res;
				num = (num << 16) - 0x8000;
				res = (res << 16) + 0x8000;
			} else {
				num <<= 16;
				res <<= 16;
			}
			bit = 1 << 14;
		}
	}
	return res;
}
static int32_t tab[1025]; /* une période du sinus, avec interpolation : 4 Ko au lieu de 32 Ko */
static fix16_t n_sin(fix16_t a) {
	u32 p = (u32)a * 10430u + (u32)(((int64_t)a * 24716) >> 16); /* 2^32/(2*pi*65536) = 10430.378 */
	u32 i = p >> 22, f = (p >> 6) & 0xFFFF;
	int32_t x = tab[i], y = tab[i + 1];
	return x + (((y - x) * (int32_t)(f >> 2)) >> 14);
}
static double dsin(double x) {
	double t = x, s = x;
	int i;
	for(i = 1; i < 14; i++) {
		t = -t * x * x / ((2 * i) * (2 * i + 1));
		s += t;
	}
	return s;
}
static fix16_t V[1024], W[1024];
volatile fix16_t sink;
int main(void) {
	u32 i, a, b, bad;
	fix16_t acc;
	const double pi = 3.14159265358979323846;
	for(i = 0; i <= 1024; i++) {
		double x = i * 2 * pi / 1024;
		if(x > pi)
			x -= 2 * pi;
		{
			double s = dsin(x) * 65536.0;
			tab[i] = (int32_t)(s < 0 ? s - 0.5 : s + 0.5);
		}
	}
	for(i = 0; i < 1024; i++) {
		V[i] = (int32_t)rnd() >> (rnd() % 20);
		W[i] = (int32_t)rnd() >> (rnd() % 24);
		if(!W[i])
			W[i] = 1;
	}
	for(bad = 0, i = 0; i < 1024; i++)
		if(fix16_mul(V[i], W[i]) != i_mul(V[i], W[i]))
			bad++;
	out(1, "mul ecarts=");
	outu(1, bad, 0);
	for(bad = 0, i = 0; i < 1024; i++)
		if(fix16_div(V[i], W[i]) != n_div(V[i], W[i]))
			bad++;
	out(1, "  div ecarts=");
	outu(1, bad, 0);
	for(bad = 0, i = 0; i < 1024; i++) {
		fix16_t v = V[i] < 0 ? -(V[i] + 1) : V[i];
		if(fix16_sqrt(v) != n_sqrt(v))
			bad++;
	}
	out(1, "  sqrt ecarts=");
	outu(1, bad, 0);
	{
		int eo = 0, en = 0;
		for(i = 0; i < 1500; i++) {
			fix16_t x = (int32_t)(rnd() % 411774) - 205887;
			double t = dsin(x / 65536.0) * 65536.0;
			int r = (int)(t < 0 ? t - 0.5 : t + 0.5), d1 = fix16_sin(x) - r, d2 = n_sin(x) - r;
			if(d1 < 0)
				d1 = -d1;
			if(d2 < 0)
				d2 = -d2;
			if(d1 > eo)
				eo = d1;
			if(d2 > en)
				en = d2;
		}
		out(1, "\nsin erreur max (1/65536) : SDK=");
		outu(1, eo, 0);
		out(1, " table=");
		outu(1, en, 0);
	}
	out(1, "\nfix16_asin(1.0)=");
	outu(1, fix16_asin(65536), 0);
	out(1, " (attendu 102943)  atan2(-1,1)=-");
	outu(1, -fix16_atan2(-65536, 65536), 0);
	out(1, " (attendu -51472)  atan2(1,-1)=");
	{
		fix16_t r = fix16_atan2(65536, -65536);
		if(r < 0) {
			out(1, "-");
			r = -r;
		}
		outu(1, r, 0);
	}
	out(1, " (attendu 154415)  atan(1.0)=");
	outu(1, fix16_atan(65536), 0);
	out(1, " (attendu 51472)\n");
#define L(e)                      \
	({                            \
		acc = 0;                  \
		for(i = 0; i < 1024; i++) \
			acc += (e);           \
		sink = acc;               \
	})
	WARMRUN(a, L(fix16_mul(V[i], W[i])));
	WARMRUN(b, L(i_mul(V[i], W[i])));
	row("fix16_mul x1024", a, b);
	WARMRUN(a, L(fix16_div(V[i], W[i])));
	WARMRUN(b, L(n_div(V[i], W[i])));
	row("fix16_div x1024", a, b);
	for(i = 0; i < 1024; i++)
		V[i] = (int32_t)(rnd() % 411774) - 205887;
	COLDRUN(a, L(fix16_sin(V[i])));
	COLDRUN(b, L(n_sin(V[i])));
	row("fix16_sin x1024, angles nouveaux", a, b);
	for(i = 0; i < 1024; i++)
		V[i] = (i & 31) * 6000;
	WARMRUN(a, L(fix16_sin(V[i])));
	WARMRUN(b, L(n_sin(V[i])));
	row("fix16_sin x1024, 32 angles repetes", a, b);
	for(i = 0; i < 1024; i++)
		V[i] = rnd() & 0x7fffffff;
	COLDRUN(a, L(fix16_sqrt(V[i])));
	COLDRUN(b, L(n_sqrt(V[i])));
	row("fix16_sqrt x1024, valeurs nouvelles", a, b);
	return 0;
}
