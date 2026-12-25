/* Division et racine réécrites contre SDK : valeurs extrêmes, tirages, cas déjà pris en défaut (parties 2.1 et 3.7). */
#include "bench.h"
#include <sml/fixmath.h>
#include "fast_fix.h"
static const u32 X[] = {0,          1,          2,          3,          5,          7,          255,        256,
                        257,        0x7FFF,     0x8000,     0x8001,     0xFFFF,     0x10000,    0x10001,    0x1FFFF,
                        0x20000,    0xFFFFFF,   0x1000000,  0x3FFFFFFF, 0x40000000, 0x7FFF0000, 0x7FFFFFFE, 0x7FFFFFFF,
                        0x80000000, 0x80000001, 0x80010000, 0xC0000000, 0xFFFE0000, 0xFFFF0000, 0xFFFF0001, 0xFFFF7FFF,
                        0xFFFF8000, 0xFFFF8001, 0xFFFFFFF9, 0xFFFFFFFD, 0xFFFFFFFE, 0xFFFFFFFF};
#define NX (sizeof X / sizeof *X)
static u32 tests, bad;
static void div(fix16_t a, fix16_t b) {
	tests++;
	bad += fix16_div(a, b) != n_div(a, b);
}
static void root(fix16_t v) {
	tests++;
	bad += fix16_sqrt(v) != n_sqrt(v);
}
static void report(const char* n) {
	out(1, n);
	outu(1, tests, 7);
	out(1, " valeurs, ecarts=");
	outu(1, bad, 0);
	out(1, "\n");
	tests = bad = 0;
}
int main(void) {
	u32 i, j;
	for(i = 0; i < NX; i++)
		for(j = 1; j < NX; j++)
			div(X[i], X[j]);
	report("div,  valeurs extremes    ");
	for(i = 0; i < 150000; i++) {
		fix16_t a = (int32_t)rnd() >> (rnd() % 31), b = (int32_t)rnd() >> (rnd() % 31);
		div(a, b ? b : 1);
	}
	report("div,  tirages             ");
	for(i = 0; i < NX; i++)
		if((int32_t)X[i] >= 0)
			root(X[i]);
	for(i = 0; i < 6000; i++)
		root(i);
	for(i = 0; i < 3000; i++)
		root(0x7FFFFFFF - i);
	for(i = 1; i < 181; i++) /* autour des carrés exacts */
		for(j = 0; j < 3; j++)
			root((i * i << 16) + (int)j - 1);
	report("sqrt, valeurs extremes    ");
	for(i = 0; i < 50000; i++)
		root((rnd() >> 1) >> (rnd() % 31));
	report("sqrt, tirages             ");
	for(i = 0; i < 65536; i++)
		root(0x60000000 + i);
	report("sqrt, a partir de 24576   ");
	out(1, "sqrt(0x40814000) : SDK=");
	outx(1, fix16_sqrt(0x40814000));
	out(1, " reecrite=");
	outx(1, n_sqrt(0x40814000));
	out(1, "\n");
	return 0;
}
