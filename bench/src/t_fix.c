/* Virgule fixe : SDK contre versions réécrites, résultats et durées (parties 3.7, 4 et A.4). */
#include "bench.h"
#include <sml/fixmath.h>
#include "fast_fix.h"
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
	for(i = 0; i < 1024; i++)
		V[i] = (int32_t)(rnd() % 131073) - 65536;
	WARMRUN(a, L(fix16_atan2(V[i], W[i])));
	COLDRUN(b, L(fix16_asin(V[i])));
	out(2, "fix16_atan2 x1024 : ");
	outu(2, a, 0);
	out(2, " | fix16_asin x1024, valeurs nouvelles : ");
	outu(2, b, 0);
	out(2, "\n");
	return 0;
}
