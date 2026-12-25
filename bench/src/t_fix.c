/* Virgule fixe : résultats comparés aux valeurs exactes, puis durées (parties 3.7, 4 et A.4). */
#include "bench.h"
#include <sml/fixmath.h>
#include "exact.h"
static fix16_t V[1024], W[1024];
volatile fix16_t sink;
static void result(const char* n, u32 v, const char* end) {
	out(1, n);
	outu(1, v, 0);
	out(1, end);
}
/* 1 024 appels à la suite */
#define L(e)                      \
	do {                          \
		acc = 0;                  \
		for(i = 0; i < 1024; i++) \
			acc += (e);           \
		sink = acc;               \
	} while(0)
int main(void) {
	u32 i, a, bad, worst;
	fix16_t acc;
	for(i = 0; i < 1024; i++) {
		V[i] = (int32_t)rnd() >> (rnd() % 20);
		W[i] = (int32_t)rnd() >> (rnd() % 24);
		if(!W[i])
			W[i] = 1;
	}
	for(bad = 0, i = 0; i < 1024; i++)
		bad += fix16_mul(V[i], W[i]) != x_mul(V[i], W[i]);
	result("fix16_mul  : ", bad, " resultats faux sur 1024\n");
	for(bad = 0, i = 0; i < 1024; i++)
		bad += fix16_div(V[i], W[i]) != x_div(V[i], W[i]);
	result("fix16_div  : ", bad, " resultats faux sur 1024\n");
	for(bad = 0, i = 0; i < 1024; i++) {
		fix16_t v = V[i] < 0 ? -(V[i] + 1) : V[i];
		bad += !x_is_sqrt(v, fix16_sqrt(v));
	}
	result("fix16_sqrt : ", bad, " resultats faux sur 1024\n");
	for(worst = 0, i = 0; i < 1500; i++) {
		fix16_t x = (int32_t)(rnd() % 411774) - 205887;
		int d = fix16_sin(x) - x_sin(x);
		if(d < 0)
			d = -d;
		if((u32)d > worst)
			worst = d;
	}
	result("fix16_sin  : erreur maximale ", worst, "/65536\n");
	WARMRUN(a, L(fix16_mul(V[i], W[i])));
	row("fix16_mul x1024", a);
	WARMRUN(a, L(fix16_div(V[i], W[i])));
	row("fix16_div x1024", a);
	for(i = 0; i < 1024; i++)
		V[i] = (int32_t)(rnd() % 411774) - 205887;
	COLDRUN(a, L(fix16_sin(V[i])));
	row("fix16_sin x1024, angles nouveaux", a);
	for(i = 0; i < 1024; i++)
		V[i] = (i & 31) * 6000;
	WARMRUN(a, L(fix16_sin(V[i])));
	row("fix16_sin x1024, 32 angles repetes", a);
	for(i = 0; i < 1024; i++)
		V[i] = rnd() & 0x7fffffff;
	COLDRUN(a, L(fix16_sqrt(V[i])));
	row("fix16_sqrt x1024, valeurs nouvelles", a);
	for(i = 0; i < 1024; i++)
		V[i] = (int32_t)(rnd() % 131073) - 65536;
#ifndef ORIGINAL /* résultats faux dans l'ancien SDK : durées sans intérêt */
	WARMRUN(a, L(fix16_atan2(V[i], W[i])));
	row("fix16_atan2 x1024", a);
	COLDRUN(a, L(fix16_asin(V[i])));
	row("fix16_asin x1024, valeurs nouvelles", a);
#endif
	return 0;
}
