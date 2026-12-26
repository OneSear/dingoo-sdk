/* floatall : fonctions float de libm, comparées au calcul en double de la bibliothèque C de Linux.
 * Se compile pour l'ordinateur, avec les fichiers f_*.c du SDK, dont les fonctions sont renommées en sdk_*. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#define STEP 61 /* une valeur sur 61, des nombres les plus petits à l'infini et aux NaN */
#define WRONG 1e9
typedef union {
	float f;
	uint32_t u;
} bits;
extern float sdk_sinf(float), sdk_cosf(float), sdk_tanf(float), sdk_sqrtf(float), sdk_atanf(float), sdk_asinf(float),
    sdk_acosf(float), sdk_floorf(float), sdk_ceilf(float), sdk_fabsf(float), sdk_expf(float), sdk_logf(float),
    sdk_log10f(float), sdk_atan2f(float, float), sdk_powf(float, float), sdk_fmodf(float, float),
    sdk_modff(float, float*), sdk_frexpf(float, int*), sdk_ldexpf(float, int);

/* Écart, dans l'unité du dernier chiffre d'un float */
static double error(float got, double exact) {
	int e;
	if(isnan(exact))
		return isnan(got) ? 0 : WRONG;
	if(isinf((float)exact) || isinf(got) || (exact == 0 && got == 0))
		return got == (float)exact && !signbit(got) == !signbit(exact) ? 0 : WRONG;
	if(got != 0 && !signbit(got) != !signbit(exact))
		return WRONG;
	frexp(exact, &e);
	return fabs(got - exact) / ldexp(1, (e < -125 ? -125 : e) - 24);
}
static void one(const char* name, float (*f)(float), double (*exact)(double), uint32_t last) {
	double worst = 0;
	long k;
#pragma omp parallel for reduction(max : worst)
	for(k = 0; k <= (long)last * 2 + 1; k += STEP) {
		bits v = {.u = k >> 1 | (uint32_t)k << 31};
		worst = fmax(worst, error(f(v.f), exact(v.f)));
	}
	printf("%-7s: ecart maximal %.2f\n", name, worst);
}
static uint64_t next(uint64_t s) {
	s ^= s << 13;
	s ^= s >> 7;
	return s ^ s << 17;
}
/* power : souvent un résultat ni trop grand ni trop petit, ou une puissance entière */
static void two(const char* name, float (*f)(float, float), double (*exact)(double, double), int power) {
	const long part = 1 << 16;
	double worst = 0;
	long k;
#pragma omp parallel for reduction(max : worst)
	for(k = 0; k < 100; k++) {
		uint64_t s = (k + 1) * 0x9E3779B97F4A7C15u;
		for(long i = 0; i < part; i++) {
			static const uint32_t rare[] = {0, 0x80000000, 0x7f800000, 0xff800000, 0x3f800000, 0xbf800000, 0x7fc00000, 1};
			bits x, y;
			s = next(s);
			x.u = s;
			y.u = s >> 32;
			if(power && (i & 3) == 1) {
				y.f = (int)(s >> 32) / 2147483648.0 * 160 / log2(fabs(x.f));
			} else if(power && (i & 3) == 2) {
				y.f = (int)(s >> 32) % 20;
			} else if(i & 3) { /* souvent des grandeurs proches */
				int e = (x.u >> 23 & 255) + s % 41 - 20;
				if(e > 0 && e < 255)
					y.u = (y.u & 0x807fffff) | (uint32_t)e << 23;
			}
			if(i % 100 == 0) {
				x.u = rare[i / 100 % 8];
				y.u = rare[i / 800 % 8];
			}
			worst = fmax(worst, error(f(x.f, y.f), exact(x.f, y.f)));
		}
	}
	printf("%-7s: ecart maximal %.2f\n", name, worst);
}
static int same(float a, float b) {
	bits x = {.f = a}, y = {.f = b};
	return x.u == y.u || (isnan(a) && isnan(b));
}
/* Celles qui découpent un nombre ou changent son exposant donnent exactement le même résultat que sous Linux */
static void pieces(void) {
	long wrong = 0, k;
#pragma omp parallel for reduction(+ : wrong)
	for(k = 0; k < 1L << 32; k += STEP) {
		bits v = {.u = k};
		float got, wanted;
		int n = 0, wanted_n = 0;
		wrong += !same(sdk_modff(v.f, &got), modff(v.f, &wanted)) || !same(got, wanted);
		wrong += !same(sdk_frexpf(v.f, &n), frexpf(v.f, &wanted_n)) || (isfinite(v.f) && n != wanted_n);
		n = k / STEP % 600 - 300;
		wrong += !same(sdk_ldexpf(v.f, n), ldexpf(v.f, n));
	}
	printf("modff, frexpf, ldexpf : %ld resultats faux\n", wrong);
}

int main(void) {
	const uint32_t all = 0x7fffffff, unit = 0x3f800001; /* un peu plus que 1 */
	one("sinf", sdk_sinf, sin, all);
	one("cosf", sdk_cosf, cos, all);
	one("tanf", sdk_tanf, tan, all);
	one("sqrtf", sdk_sqrtf, sqrt, all);
	one("atanf", sdk_atanf, atan, all);
	one("asinf", sdk_asinf, asin, unit);
	one("acosf", sdk_acosf, acos, unit);
	one("floorf", sdk_floorf, floor, all);
	one("ceilf", sdk_ceilf, ceil, all);
	one("fabsf", sdk_fabsf, fabs, all);
	one("expf", sdk_expf, exp, all);
	one("logf", sdk_logf, log, all);
	one("log10f", sdk_log10f, log10, all);
	two("atan2f", sdk_atan2f, atan2, 0);
	two("powf", sdk_powf, pow, 1);
	two("fmodf", sdk_fmodf, fmod, 0);
	pieces();
	return 0;
}
