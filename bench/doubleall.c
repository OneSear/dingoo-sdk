/* doubleall : fonctions double de libm. Celles qui ne sont pas exactes sont comparées à un calcul sur 113 bits, les autres à
 * la bibliothèque C de Linux, et les cas spéciaux (zéros, infinis, nombres minuscules, limites) aux fonctions d'origine.
 * Se compile pour l'ordinateur, avec les fichiers d_*.c du SDK, dont les fonctions sont renommées en sdk_*, et avec ceux du
 * SDK d'origine, dont les fonctions sont renommées en old_*. */
#include <math.h>
#include <quadmath.h>
#include <stdint.h>
#include <stdio.h>
#define WRONG 1e9
typedef union {
	double f;
	uint64_t u;
} bits;
#define ONE(X) X(sin) X(cos) X(tan) X(exp) X(log) X(log10) X(atan) X(asin) X(acos)
#define TWO(X) X(pow) X(atan2) X(hypot)
#define EXACT(X) X(sqrt) X(floor) X(ceil) X(rint)
#define DECLARE1(n) extern double sdk_##n(double), old_##n(double);
#define DECLARE2(n) extern double sdk_##n(double, double), old_##n(double, double);
ONE(DECLARE1) EXACT(DECLARE1) TWO(DECLARE2) DECLARE2(fmod)
extern double sdk_modf(double, double*), old_modf(double, double*), sdk_ldexp(double, int), old_ldexp(double, int);

static uint64_t next(uint64_t* s) {
	*s ^= *s << 13;
	*s ^= *s >> 7;
	*s ^= *s << 17;
	return *s * 2685821657736338717u;
}
/* Nombre au hasard entre -1 et 1 */
static double part(uint64_t* s) {
	return (int64_t)next(s) / 9223372036854775808.0;
}
/* Nombre dont l'exposant est au hasard entre low et low + 63 */
static double scaled(uint64_t* s, int low) {
	uint64_t r = next(s);
	bits x = {.u = (r & 0x800FFFFFFFFFFFFF) | (uint64_t)(1023 + low + (r >> 52 & 63)) << 52};
	return x.f;
}
/* Deux nombres au hasard, de sept sortes */
static void pick(uint64_t* s, long i, double range, double* x, double* y) {
	bits b;
	switch(i % 7) {
		case 0: *x = part(s) * range, *y = part(s) * 20; break;
		case 1: *x = scaled(s, -50), *y = scaled(s, -40); break;
		case 2: *x = 1 + part(s) * ldexp(1, -(int)(next(s) & 63)), *y = part(s) * ldexp(1, next(s) & 63); break; /* près de 1 */
		case 3: *x = (int)(next(s) >> 48) / 256.0, *y = (int)(next(s) >> 56) / 4.0 - 32; break; /* nombres simples */
		case 4: *x = scaled(s, -30), *y = *x * (1 + part(s) * ldexp(1, -(int)(next(s) & 63))); break;
		case 5: *x = rint(part(s) * 600) * M_PI_2 * (1 + (int)(next(s) & 7) * 0x1p-52), *y = part(s) * 1100 / log2(fabs(*x) + 2); break;
		default: b.u = next(s), *x = b.f, b.u = next(s), *y = b.f;
	}
}
/* Écart, dans l'unité du dernier chiffre d'un double */
static double error(double got, __float128 exact) {
	int e;
	if(isnanq(exact))
		return isnan(got) ? 0 : WRONG;
	if(isinf((double)exact) || isinf(got) || (exact == 0 && got == 0))
		return got == (double)exact && !signbit(got) == !signbitq(exact) ? 0 : WRONG;
	if(got != 0 && !signbit(got) != !signbitq(exact))
		return WRONG;
	frexpq(exact, &e);
	return (double)scalbnq(fabsq(got - exact), 53 - (e < -1021 ? -1021 : e));
}
static void measure(const char* name, double (*f)(double), __float128 (*exact)(__float128), double (*f2)(double, double),
                    __float128 (*exact2)(__float128, __float128), double range) {
	const long count = 1 << 15;
	double worst = 0;
	long k;
#pragma omp parallel for schedule(dynamic) reduction(max : worst)
	for(k = 0; k < 28; k++) {
		uint64_t s = (k + 1) * 0x9E3779B97F4A7C15u;
		for(long i = 0; i < count; i++) {
			double x, y;
			pick(&s, k, range, &x, &y);
			worst = fmax(worst, f ? error(f(x), exact(x)) : error(f2(x, y), exact2(x, y)));
		}
	}
	printf("%-6s: ecart maximal %.2f\n", name, worst);
}

static int same(double a, double b) {
	bits x = {.f = a}, y = {.f = b};
	return x.u == y.u || (isnan(a) && isnan(b));
}
static void exact(const char* name, double (*f)(double), double (*wanted)(double)) {
	long wrong = 0, k;
#pragma omp parallel for reduction(+ : wrong)
	for(k = 0; k < 200; k++) {
		uint64_t s = (k + 1) * 0x9E3779B97F4A7C15u;
		for(long i = 0; i < 1 << 16; i++) {
			double x, y;
			pick(&s, i, 1e6, &x, &y);
			if(i & 1) /* un entier, une moitié, ou presque ; un carré, ou presque : les cas les plus proches du milieu */
				x = (double)(uint32_t)s * ((i & 2) ? (uint32_t)s : 0.5) + (int)(i >> 2 & 3) - 1;
			wrong += !same(f(x), wanted(x));
		}
	}
	printf("%-6s: %ld resultats faux sur %d\n", name, wrong, 200 << 16);
}
static double modf_whole(double x) {
	double whole;
	return modf(x, &whole) == 0 && !isnan(x) ? whole : whole + 0.5;
}
static double sdk_modf_whole(double x) {
	double whole;
	return sdk_modf(x, &whole) == 0 && !isnan(x) ? whole : whole + 0.5;
}
static double modf_rest(double x) {
	double whole;
	return modf(x, &whole);
}
static double sdk_modf_rest(double x) {
	double whole;
	return sdk_modf(x, &whole);
}
/* y change avec x, pour que les deux aient souvent des grandeurs proches */
static double second(double x) {
	bits b = {.f = x};
	uint64_t r = b.u * 0x9E3779B97F4A7C15u;
	int e = (int)(b.u >> 52 & 2047) - (int)(r >> 58);
	b.u = (r & 0xFFFFFFFFFFFFF) | (uint64_t)(e < 0 ? 0 : e) << 52;
	return b.f;
}
static double fmod_second(double x) {
	return fmod(x, second(x));
}
static double sdk_fmod_second(double x) {
	return sdk_fmod(x, second(x));
}
static double ldexp_second(double x) {
	bits b = {.f = x};
	return ldexp(x, (int)(b.u % 4200) - 2100);
}
static double sdk_ldexp_second(double x) {
	bits b = {.f = x};
	return sdk_ldexp(x, (int)(b.u % 4200) - 2100);
}

/* Les cas spéciaux : même signe, même infini, même zéro que l'original, et le même nombre à deux unités près */
static double special[1000];
static int specials;
static long different;
static void compare(double now, double before) {
	bits a = {.f = now}, b = {.f = before};
	if(isnan(now) && isnan(before))
		return;
	different += !signbit(now) != !signbit(before) || (now == 0) != (before == 0) || isfinite(now) != isfinite(before)
	             || isnan(now) != isnan(before) || a.u - b.u + 2 > 4;
}
static void rare(void) {
	static const double around[] = {1, .5, .25, 2, 3, 5, 10, 100, 1e5, .75, .4375, .6875, 1.1875, 2.4375, .78539816339744831,
	    1.5707963267948966, 2.3561944901923449, 3.1415926535897932, 6.2831853071795865, .34657359027997264,
	    1.0397207708399179, .69314718055994531, 709.782712893384, 745.13321910194111, 708.39641853226411, 1023, 1024, 1022,
	    1074, 1075, 2147483647, 2147483648, 4294967296, 1048576, 4503599627370496, 9007199254740992, 1e22, 1e300,
	    1.7976931348623157e308, 2.2250738585072014e-308, 1e-300, 1.5e-154, 1.3e154, 1e-20, 7.450580596923828e-9,
	    3.725290298461914e-9, 1.4901161193847656e-8, 2.7755575615628914e-17, 1.1102230246251565e-16, 1e-9, 1e-310, 1e-323};
	unsigned i, j;
	int k, l;
	special[specials++] = 0, special[specials++] = INFINITY, special[specials++] = NAN;
	for(i = 0; i < sizeof around / sizeof *around; i++)
		for(k = -2; k <= 2; k++) {
			bits b = {.f = around[i]};
			b.u += k;
			special[specials++] = b.f;
		}
	for(l = specials, k = 0; k < l; k++)
		special[specials++] = -special[k];
#define COMPARE1(n)                \
	for(k = 0; k < specials; k++) \
		compare(sdk_##n(special[k]), old_##n(special[k]));
#define COMPARE2(n)                    \
	for(k = 0; k < specials; k++)     \
		for(l = 0; l < specials; l++) \
			compare(sdk_##n(special[k], special[l]), old_##n(special[k], special[l]));
	ONE(COMPARE1) COMPARE1(sqrt) COMPARE1(floor) COMPARE1(ceil) TWO(COMPARE2) COMPARE2(fmod)
	for(k = 0; k < specials; k++)
		for(j = 0; j < 4400; j++)
			compare(sdk_ldexp(special[k], j - 2200), old_ldexp(special[k], j - 2200));
	printf("%d valeurs speciales, et toutes leurs paires : %ld resultats differents de l'original\n", specials, different);
}

int main(void) {
#define MEASURE1(n) measure(#n, sdk_##n, n##q, 0, 0, 7);
#define MEASURE2(n) measure(#n, 0, 0, sdk_##n, n##q, 100);
#define SAME(n) exact(#n, sdk_##n, n);
	ONE(MEASURE1) TWO(MEASURE2) EXACT(SAME)
	exact("modf", sdk_modf_rest, modf_rest);
	exact("modf 2", sdk_modf_whole, modf_whole);
	exact("fmod", sdk_fmod_second, fmod_second);
	exact("ldexp", sdk_ldexp_second, ldexp_second);
	rare();
	return 0;
}
