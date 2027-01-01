/* Valeurs rendues par la bibliothèque C et la bibliothèque mathématique : hasard, limites des types, nombres lus dans un
 * texte, longjmp(), raise(), tri, fonctions float comparées aux fonctions double, et durée des fonctions récrites. */
#include "bench.h"
#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void ok(const char* what, long got, long wanted) {
	char s[160];
	if(got == wanted)
		sprintf(s, "%s : ok\n", what);
	else
		sprintf(s, "%s : FAUX (obtenu %ld, attendu %ld)\n", what, got, wanted);
	out(2, s);
}
static void near(const char* what, double got, double wanted, double error) {
	char s[160];
	if(fabs(got - wanted) <= error)
		sprintf(s, "%s : ok\n", what);
	else
		sprintf(s, "%s : FAUX (obtenu %f, attendu %f)\n", what, got, wanted);
	out(2, s);
}

static void random_numbers(void) {
	static char seen[64][64];
	int i, x, y, changes, count[4] = {0, 0, 0, 0};
	srand(1);
	for(i = changes = x = 0; i < 4000; i++) {
		y = rand() & 1;
		changes += x != y;
		x = y;
	}
	ok("rand() & 1 change une fois sur deux", changes > 1800 && changes < 2200, 1);
	for(i = 0; i < 4000; i++)
		if(rand() % 4 == 0)
			count[rand() % 4]++;
	ok("deux rand() % 4 de suite sont independants", count[0] > 180 && count[1] > 180 && count[2] > 180 && count[3] > 180, 1);
	for(i = 0; i < 60000; i++) {
		x = rand() % 64;
		y = rand() % 64;
		seen[y][x] = 1;
	}
	for(i = x = 0; i < 64 * 64; i++)
		x += seen[0][i];
	ok("rand() % 64, rand() % 64 : cases atteintes d'une grille", x, 4096);
}

static void limits(void) {
	int minus = -1;
	long long big = -5;
	ok("INT_MIN est negatif", (long long)INT_MIN < 0 && (double)INT_MIN < 0, 1);
	ok("LONG_MIN et LLONG_MIN sont negatifs", (long long)LONG_MIN < 0 && LLONG_MIN < big, 1);
	ok("-1 < UCHAR_MAX et USHRT_MAX", minus < UCHAR_MAX && minus < USHRT_MAX, 1);
	ok("INT32_MIN est negatif", (long long)INT32_MIN < 0, 1);
	ok("UINT8_C(200)", UINT8_C(200), 200);
	ok("UINT16_C(50000)", UINT16_C(50000), 50000);
}

static void texts(void) {
	char* end;
	near("atof(\"1e3\")", atof("1e3"), 1000, 0);
	near("atof(\"-2.5e-1\")", atof("-2.5e-1"), -0.25, 0);
	near("strtod(\"2em\")", strtod("2em", &end), 2, 0);
	ok("strtod(\"2em\") s'arrete avant \"em\"", *end, 'e');
	ok("strtol(\"-99999999999\")", strtol("-99999999999", NULL, 10) == LONG_MIN, 1);
	ok("strtol(\"0xg\", 16) s'arrete sur \"x\"", (strtol("0xg", &end, 16), *end), 'x');
	ok("isprint(0x1F)", isprint(0x1F) != 0, 0);
	ok("isgraph(' ')", isgraph(' ') != 0, 0);
}

static void jump(void) {
	jmp_buf env;
	volatile int times = 0;
	int value = setjmp(env);
	if(times++ == 0)
		longjmp(env, 0);
	ok("longjmp(env, 0) : setjmp() rend 1", value, 1);
}

typedef struct {
	short x, y, z, id;
	int other[4];
} sprite_t;
static sprite_t sprite[1000];
static int number[1000];
static int by_number(const void* a, const void* b) { return *(const int*)a - *(const int*)b; }
static int by_z(const void* a, const void* b) { return ((const sprite_t*)a)->z - ((const sprite_t*)b)->z; }
static void sort(void) {
	int i, bad = 0;
	u32 c;
	for(i = 0; i < 1000; i++) {
		number[i] = rnd() >> 4;
		sprite[i].z = rnd() & 1023;
		sprite[i].other[3] = ~sprite[i].z;
	}
	c = CYC();
	qsort(number, 1000, sizeof(int), by_number);
	row("qsort() 1000 entiers", CYC() - c);
	c = CYC();
	qsort(sprite, 1000, sizeof(sprite_t), by_z);
	row("qsort() 1000 structures de 24 octets", CYC() - c);
	for(i = 0; i < 1000; i++)
		bad += (i && (number[i - 1] > number[i] || sprite[i - 1].z > sprite[i].z)) || sprite[i].other[3] != ~sprite[i].z;
	ok("qsort()", bad, 0);
}

/* Écart le plus grand entre une fonction float et la même en double, en ulp (l'écart entre deux nombres float voisins), et
 * durée d'un appel */
static volatile float vf;
static volatile double vd;
#define COMPARE(name, f, d, low, high, limit)                                                        \
	do {                                                                                             \
		char s[96];                                                                                  \
		float a[64];                                                                                 \
		double error = 0;                                                                            \
		int k;                                                                                       \
		u32 c;                                                                                       \
		for(k = 0; k < 2000; k++) {                                                                  \
			float v = (low) + (float)(rnd() >> 8) * (((high) - (low)) / 16777216.0f);                \
			double wanted = d, e = fabs(f - wanted) / ldexp(1, ilogb(wanted) - 23);                  \
			if(e > error)                                                                            \
				error = e;                                                                           \
			a[k & 63] = v;                                                                           \
		}                                                                                            \
		sprintf(s, name " : %.2f ulp d'ecart au plus : %s\n", error, error <= limit ? "ok" : "FAUX"); \
		out(2, s);                                                                                   \
		c = CYC();                                                                                   \
		for(k = 0; k < 64; k++) {                                                                    \
			float v = a[k];                                                                          \
			vf = f;                                                                                  \
		}                                                                                            \
		row(name, (CYC() - c) / 64);                                                                 \
	} while(0)
static void math(void) {
	int k;
	double x[64];
	u32 c;
	COMPARE("expf()", expf(v), exp(v), -20.0f, 20.0f, 1);
	COMPARE("logf()", logf(v), log(v), 0.01f, 1000.0f, 1);
	COMPARE("log10f()", log10f(v), log10(v), 0.01f, 1000.0f, 1);
	COMPARE("powf()", powf(v, 1.7f), pow(v, 1.7f), 0.01f, 100.0f, 1.5);
	COMPARE("fmodf()", fmodf(v, 6.283f), fmod(v, 6.283f), -1000.0f, 1000.0f, 0);
	for(k = 0; k < 64; k++)
		x[k] = rnd() / 3.0;
	c = CYC();
	for(k = 0; k < 64; k++)
		vd = sqrt(x[k]);
	row("sqrt()", (CYC() - c) / 64);
	near("sqrt(2)", sqrt(2.0), 1.4142135623730951, 0);
	near("rint(3.5)", rint(3.5), 4, 0);
	near("rint(390178.75)", rint(390178.75), 390179, 0);
}

int main(void) {
	random_numbers();
	limits();
	texts();
	jump();
	sort();
	math();
	if(ALONE) { /* Sans gestionnaire, ce signal termine l'application : la ligne qui suit ne doit pas s'écrire */
		raise(SIGTERM);
		out(2, "raise() sans gestionnaire : FAUX\n");
	}
	return 0;
}
