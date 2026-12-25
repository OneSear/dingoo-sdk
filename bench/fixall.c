/* fixall : calculs en virgule fixe, comparés au résultat exact sur toutes les valeurs possibles ou presque.
 * Se compile pour l'ordinateur : le simulateur serait bien trop lent. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "fixmath.c" /* le fichier du SDK lui-même */
typedef uint32_t u32;
#include "src/fast_fix.h"

/* Racine : les 2^31 valeurs. Le résultat exact progresse avec la valeur, sans calcul en virgule flottante. */
static void roots(void) {
	const long part = 1 << 22;
	long bad = 0, more = 0, sdk = 0, seen = 0, k;
	u32 low = UINT32_MAX;
#pragma omp parallel for schedule(dynamic) reduction(+ : bad, more) reduction(min : low)
	for(k = 0; k < (1L << 31) / part; k++) {
		uint64_t v = k * part, end = v + part, r = sqrt(v * 65536.0);
		for(; v < end; v++) {
			while(r * r > v << 16)
				r--;
			while((r + 1) * (r + 1) <= v << 16)
				r++;
			if((u32)n_sqrt(v) != r) {
				bad++;
				more += (u32)n_sqrt(v) != r - 1;
				if(v < low)
					low = v;
			}
		}
	}
	printf("sqrt reecrite : 2147483648 valeurs, ecarts=%ld", bad);
	if(bad)
		printf(", tous de -1/65536 sauf %ld, a partir de %.2f (0x%08x)", more, low / 65536.0, low);
	printf("\n");
	/* le SDK garde ses résultats en cache : un seul calcul à la fois */
	for(k = 0; k < 1L << 31; k += 127) {
		uint64_t r = fix16_sqrt(k);
		seen++;
		sdk += r * r > (uint64_t)k << 16 || (r + 1) * (r + 1) <= (uint64_t)k << 16;
	}
	printf("sqrt du SDK   : %ld valeurs, ecarts=%ld\n", seen, sdk);
}

/* Division : tirages de toutes les grandeurs */
static void divisions(void) {
	const long part = 1 << 20, parts = 200;
	long bad = 0, k;
#pragma omp parallel for reduction(+ : bad)
	for(k = 0; k < parts; k++) {
		uint64_t s = (k + 1) * 0x9E3779B97F4A7C15u;
		for(long i = 0; i < part; i++) {
			u32 r[4];
			for(int j = 0; j < 4; j++) {
				s ^= s << 13;
				s ^= s >> 7;
				s ^= s << 17;
				r[j] = s >> 16;
			}
			fix16_t a = (int32_t)r[0] >> (r[1] % 31), b = (int32_t)r[2] >> (r[3] % 31);
			if(!b)
				b = 1;
			bad += fix16_div(a, b) != n_div(a, b);
		}
	}
	printf("div           : %ld tirages, ecarts=%ld\n", part * parts, bad);
}

/* Sinus : erreur maximale par rapport au résultat exact, en 1/65536 */
static void sines(const char* name, long from, long to, long step) {
	long n = 0;
	int e, sdk = 0, table = 0;
	for(; from <= to; from += step, n++) {
		int exact = lrint(sin(from / 65536.0) * 65536);
		e = abs(fix16_sin(from) - exact);
		if(e > sdk)
			sdk = e;
		e = abs(n_sin(from) - exact);
		if(e > table)
			table = e;
	}
	printf("sin, %s : %ld angles, erreur max SDK=%d table=%d\n", name, n, sdk, table);
}

/* Fonctions reprises de libfixmath : erreur maximale par rapport au résultat exact, en radians */
static void angles(void) {
	static const int32_t ends[] = {0, 1, -1, 65536, INT32_MAX, INT32_MIN + 1, INT32_MIN};
	const long part = 1 << 17, parts = 1000;
	double as = 0, ac = 0, at = 0, at2 = 0;
	long k;
	for(k = -65536; k <= 65536; k++) {
		as = fmax(as, fabs(fix16_asin(k) / 65536.0 - asin(k / 65536.0)));
		ac = fmax(ac, fabs(fix16_acos(k) / 65536.0 - acos(k / 65536.0)));
	}
	printf("asin et acos  : toutes les valeurs, erreur max %.5f et %.5f rad\n", as, ac);
#pragma omp parallel for reduction(max : at)
	for(k = -(200 << 16); k <= 200 << 16; k++)
		at = fmax(at, fabs(fix16_atan(k) / 65536.0 - atan(k / 65536.0)));
#pragma omp parallel for reduction(max : at)
	for(k = INT32_MIN; k <= INT32_MAX; k += 101)
		at = fmax(at, fabs(fix16_atan(k) / 65536.0 - atan(k / 65536.0)));
	printf("atan          : toutes les valeurs de -200 a 200, une sur 101 au-dela, erreur max %.5f rad\n", at);
#pragma omp parallel for reduction(max : at2)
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
			at2 = fmax(at2, fabs(fix16_atan2(y, x) / 65536.0 - atan2(y, x)));
		}
	}
	printf("atan2         : %ld tirages, erreur max %.5f rad\n", part * parts, at2);
}

int main(void) {
	const double pi = 3.14159265358979323846;
	for(int i = 0; i <= 1024; i++) { /* même table que dans t_fix.c */
		double x = i * 2 * pi / 1024, s = dsin(x > pi ? x - 2 * pi : x) * 65536;
		tab[i] = (int32_t)(s < 0 ? s - 0.5 : s + 0.5);
	}
	roots();
	divisions();
	sines("de -pi a pi       ", -205887, 205887, 1);
	sines("de -10 a 10 tours ", -4117740, 4117740, 1);
	sines("toutes les valeurs", INT32_MIN + 1L, INT32_MAX, 997);
	angles();
	return 0;
}
