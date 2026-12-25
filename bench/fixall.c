/* fixall : calculs en virgule fixe du SDK, comparés au résultat exact sur toutes les valeurs possibles ou presque.
 * Se compile pour l'ordinateur : le simulateur serait bien trop lent. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "fixmath.c" /* le fichier du SDK lui-même */
#include "src/exact.h"
/* Le SDK d'origine garde ses résultats dans des tables : un seul calcul à la fois, donc moins de valeurs.
 * Il ne sort jamais de fix16_atan() au-delà de 181. */
#ifdef ORIGINAL
#define THREADS 1
#define LIMIT 181
#else
#define THREADS 64
#define LIMIT 32768
#endif

/* Racine : toutes les valeurs, sans calcul en virgule flottante. Une sur 127 pour le SDK d'origine. */
static void roots(void) {
	const long parts = 512, step = THREADS == 1 ? 127 : 1;
	long bad = 0, seen = 0, k;
#pragma omp parallel for num_threads(THREADS) reduction(+ : bad, seen)
	for(k = 0; k < parts; k++)
		for(long v = k * step << 22; v < (k * step + step) << 22 && v <= INT32_MAX; v += step, seen++)
			bad += !x_is_sqrt(v, fix16_sqrt(v));
	printf("sqrt  : %10ld valeurs, resultats faux=%ld\n", seen, bad);
}

/* Division : tirages de toutes les grandeurs. fix16_sdiv() limite le résultat au lieu de le tronquer. */
static void divisions(void) {
	const long part = 1 << 20, parts = 200;
	long bad = 0, sbad = 0, k;
#pragma omp parallel for reduction(+ : bad, sbad)
	for(k = 0; k < parts; k++) {
		uint64_t s = (k + 1) * 0x9E3779B97F4A7C15u;
		for(long i = 0; i < part; i++) {
			uint32_t r[4];
			for(int j = 0; j < 4; j++) {
				s ^= s << 13;
				s ^= s >> 7;
				s ^= s << 17;
				r[j] = s >> 16;
			}
			fix16_t a = (int32_t)r[0] >> (r[1] % 31), b = (int32_t)r[2] >> (r[3] % 31);
			if(!b)
				b = 1;
			bad += fix16_div(a, b) != x_div(a, b);
			sbad += fix16_sdiv(a, b) != x_sdiv(a, b);
		}
	}
	printf("div   : %10ld tirages, resultats faux=%ld\n", part * parts, bad);
	printf("sdiv  : %10ld tirages, resultats faux=%ld\n", part * parts, sbad);
}

/* Sinus et cosinus : erreur maximale, en 1/65536 */
static void sines(const char* name, long from, long to, long step) {
	int s = 0, c = 0;
#pragma omp parallel for num_threads(THREADS) reduction(max : s, c)
	for(long v = from; v <= to; v += step) {
		s = fmax(s, labs(fix16_sin(v) - lrint(sin(v / 65536.0) * 65536)));
		c = fmax(c, labs(fix16_cos(v) - lrint(cos(v / 65536.0) * 65536)));
	}
	printf("sin et cos, %s : %8ld angles, erreur max %d et %d\n", name, (to - from) / step + 1, s, c);
}

/* Tangente : erreur maximale, en 1/65536. Au voisinage de pi/2, le SDK d'origine peut diviser par zéro. */
static void tangents(void) {
	int t = 0;
	for(long v = -65536; v <= 65536; v++)
		t = fmax(t, labs(fix16_tan(v) - lrint(tan(v / 65536.0) * 65536)));
	printf("tan, de -1 a 1 radian : erreur max %d\n", t);
#ifndef ORIGINAL
	printf("tan, autour de pi/2 :");
	for(long v = 102940; v <= 102947; v++)
		printf(" %d", fix16_to_int(fix16_tan(v)));
	printf("\n");
#endif
}

/* Fonctions inverses : erreur maximale, en radians */
static void angles(void) {
	static const int32_t ends[] = {0, 1, -1, 65536, INT32_MAX, INT32_MIN + 1, INT32_MIN};
	const long part = 1 << 17, parts = 1000, far = LIMIT * 65536L - 1;
	double as = 0, ac = 0, at = 0, at2 = 0;
	long k;
	for(k = -65536; k <= 65536; k++) {
		as = fmax(as, fabs(fix16_asin(k) / 65536.0 - asin(k / 65536.0)));
		ac = fmax(ac, fabs(fix16_acos(k) / 65536.0 - acos(k / 65536.0)));
	}
	printf("asin et acos, toutes les valeurs : erreur max %.4f et %.4f rad\n", as, ac);
#pragma omp parallel for num_threads(THREADS) reduction(max : at)
	for(k = -(181 << 16) + 1; k < 181 << 16; k++)
		at = fmax(at, fabs(fix16_atan(k) / 65536.0 - atan(k / 65536.0)));
#pragma omp parallel for num_threads(THREADS) reduction(max : at)
	for(k = -far; k <= far; k += 101)
		at = fmax(at, fabs(fix16_atan(k) / 65536.0 - atan(k / 65536.0)));
	printf("atan, toutes les valeurs de -181 a 181%s : erreur max %.4f rad\n",
	       LIMIT > 181 ? ", une sur 101 au-dela" : " (ne se termine pas au-dela)", at);
#pragma omp parallel for num_threads(THREADS) reduction(max : at2)
	for(k = 0; k < parts; k++) {
		uint64_t s = (k + 1) * 0x9E3779B97F4A7C15u;
		for(long i = 0; i < part; i++) {
			s ^= s << 13;
			s ^= s >> 7;
			s ^= s << 17;
			fix16_t y = (int32_t)s >> (s >> 59), x = (int32_t)(s >> 32) >> (s >> 27 & 31);
			if(i < 49) {
				y = ends[i / 7];
				x = ends[i % 7];
			}
			if(LIMIT > 181 || (x && llabs((int64_t)y * 65536 / x) < LIMIT * 65536L))
				at2 = fmax(at2, fabs(fix16_atan2(y, x) / 65536.0 - atan2(y, x)));
		}
	}
	printf("atan2, %ld tirages : erreur max %.4f rad\n", part * parts, at2);
}

int main(void) {
	roots();
	divisions();
	sines("de -pi a pi", -205887, 205887, 1);
	sines("de -10 a 10 tours", -4117740, 4117740, 1);
	sines("toutes grandeurs", -(1L << 30), 1L << 30, 997);
	tangents();
	angles();
	return 0;
}
