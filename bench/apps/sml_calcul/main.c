/* Calculs en virgule fixe : fix16_div() et fix16_sdiv() arrondis au plus proche quels que soient les signes, somme bornée de deux
 * nombres très négatifs, fract32_create(n, d) égal à n / d. Durée des divisions et des fonctions qui s'en servent. */
#include "bench.h"
#include <stdio.h>
#include <sml/fixmath.h>
#define N 1024
static char line[160];
static fix16_t a[N], b[N];
static volatile int32_t sink;

static void check(const char* name, int32_t got, int32_t want) {
	if(got == want)
		sprintf(line, "%s : ok\n", name);
	else
		sprintf(line, "%s : FAUX (obtenu %d, attendu %d)\n", name, (int)got, (int)want);
	out(2, line);
}

/* n / d, arrondi au plus proche */
static int64_t nearest(int64_t n, int64_t d) {
	if(d < 0) {
		n = -n;
		d = -d;
	}
	return n < 0 ? -((d / 2 - n) / d) : (n + d / 2) / d;
}
static int32_t bounded(int64_t v) { return v > INT32_MAX ? INT32_MAX : v < INT32_MIN ? INT32_MIN : v; }

/* Tirages de toutes les tailles. signs : 0 = deux nombres du même signe, 1 = de signes opposés */
static void draw(int signs) {
	int i;
	for(i = 0; i < N; i++) {
		a[i] = (rnd() >> 1) >> (rnd() & 15);
		b[i] = ((rnd() >> 1) >> (rnd() & 15)) | 1;
		if(rnd() & 1) {
			a[i] = -a[i];
			b[i] = -b[i];
		}
		if(signs)
			a[i] = -a[i];
	}
}

static void divisions(void) {
	static const char* const names[2][2] = {{"fix16_div(), 4096 tirages de meme signe, nombre de faux",
	                                         "fix16_sdiv(), 4096 tirages de meme signe, nombre de faux"},
	                                        {"fix16_div(), 4096 tirages de signes opposes, nombre de faux",
	                                         "fix16_sdiv(), 4096 tirages de signes opposes, nombre de faux"}};
	int signs, i, k;
	for(signs = 0; signs < 2; signs++) {
		u32 bad = 0, bads = 0;
		for(k = 0; k < 4; k++) {
			draw(signs);
			for(i = 0; i < N; i++) {
				int64_t q = nearest((int64_t)a[i] * 65536, b[i]);
				bad += fix16_div(a[i], b[i]) != (int32_t)q;
				bads += fix16_sdiv(a[i], b[i]) != bounded(q);
			}
		}
		check(names[signs][0], bad, 0);
		check(names[signs][1], bads, 0);
	}
}

static void saturation(void) {
	u32 bad = 0;
	int i;
	check("fix16_sadd(fix16_MIN, fix16_MIN)", fix16_sadd(fix16_MIN, fix16_MIN), fix16_MIN);
	check("fix16_sadd(fix16_MAX, fix16_MAX)", fix16_sadd(fix16_MAX, fix16_MAX), fix16_MAX);
	for(i = 0; i < 4096; i++) {
		fix16_t x = rnd(), y = rnd();
		bad += fix16_sadd(x, y) != bounded((int64_t)x + y);
	}
	check("fix16_sadd(), 4096 tirages, nombre de faux", bad, 0);
}

static void fractions(void) {
	static const u32 t[][2] = {{1, 2}, {1, 4}, {1, 3}, {127, 128}, {50, 100}, {999999, 1000000}, {1, 0xFFFFFFFF}};
	u32 bad = 0;
	int i;
	for(i = 0; i < (int)(sizeof t / sizeof *t); i++) {
		char name[40];
		sprintf(name, "fract32_create(%u, %u)", (unsigned)t[i][0], (unsigned)t[i][1]);
		check(name, fract32_create(t[i][0], t[i][1]), nearest((int64_t)t[i][0] << 32, t[i][1]));
	}
	check("fract32_create(3, 3), le plus grand nombre possible", fract32_create(3, 3), 0xFFFFFFFF);
	for(i = 0; i < 4096; i++) {
		u32 d = (rnd() >> 1 >> (rnd() & 15)) + 2, n = rnd() % d;
		bad += fract32_create(n, d) != (u32)nearest((int64_t)n << 32, d);
	}
	check("fract32_create(), 4096 tirages, nombre de faux", bad, 0);
	check("fract32_usmul(1000, fract32_create(3, 4))", fract32_usmul(1000, fract32_create(3, 4)), 750);
}

#define TIME(name, code)              \
	do {                              \
		u32 c;                        \
		int i;                        \
		WARMRUN(c, {                  \
			for(i = 0; i < N; i++)    \
				sink = code;          \
		});                           \
		row(name, c);                 \
	} while(0)
static void durations(void) {
	draw(0);
	TIME("fix16_div x1024, meme signe", fix16_div(a[i], b[i]));
	TIME("fix16_sdiv x1024, meme signe", fix16_sdiv(a[i], b[i]));
	draw(1);
	TIME("fix16_div x1024, signes opposes", fix16_div(a[i], b[i]));
	TIME("fix16_sdiv x1024, signes opposes", fix16_sdiv(a[i], b[i]));
	TIME("fix16_atan2 x1024", fix16_atan2(a[i], b[i]));
	TIME("fract32_create x1024", fract32_create(i, 1024 + i));
}

int main(void) {
	check("fix16_div(-10, 2)", fix16_div(-10 * 65536, 2 * 65536), -5 * 65536);
	check("fix16_div(10, -2)", fix16_div(10 * 65536, -2 * 65536), -5 * 65536);
	check("fix16_sdiv(-10, 2)", fix16_sdiv(-10 * 65536, 2 * 65536), -5 * 65536);
	check("fix16_sdiv(-32768, 1/65536)", fix16_sdiv(fix16_MIN, 1), fix16_MIN);
	check("fix16_asin(-1/2) + fix16_asin(1/2)", fix16_asin(-32768) + fix16_asin(32768), 0);
	divisions();
	saturation();
	fractions();
	durations();
	check("fract32_create(0, 1)", fract32_create(0, 1), 0); /* divisait par zéro */
	return 0;
}
