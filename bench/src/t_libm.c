/* Durée des fonctions de libm. Leur précision est mesurée par floatall.c et doubleall.c, sur l'ordinateur, avec le code C
 * qui sert aux autres processeurs : ce test vérifie aussi que l'assembleur donne exactement les mêmes résultats. */
#include "bench.h"
#include <math.h>
#define N 512
static float a[N], b[N]; /* entre -100 et 100, et entre 0 et 100 */
static double c[N], d[N]; /* les mêmes nombres */
static float whole;
static double whole_d;
static volatile float result;
static volatile double result_d;
#define MEASURE_TO(to, name, call)                          \
	do {                                                    \
		u32 cycles;                                         \
		int i;                                              \
		WARMRUN(cycles, for(i = 0; i < N; i++) to = call);  \
		row(name, (cycles - empty) / N);                    \
	} while(0)
#define MEASURE(name, call)   MEASURE_TO(result, name, call)
#define MEASURE_D(name, call) MEASURE_TO(result_d, name, call)

#define DECLARE1(type, name) extern type c_##name(type);
#define DECLARE2(type, name) extern type c_##name(type, type);
#define FLOAT1(_)            _(float, sinf) _(float, cosf) _(float, tanf) _(float, atanf) _(float, asinf) _(float, acosf) \
	_(float, sqrtf) _(float, floorf) _(float, ceilf) _(float, expf) _(float, logf) _(float, log10f)
#define FLOAT2(_)            _(float, atan2f) _(float, powf) _(float, fmodf)
#define DOUBLE1(_)           _(double, sin) _(double, cos) _(double, tan) _(double, atan) _(double, asin) _(double, acos) \
	_(double, sqrt) _(double, floor) _(double, ceil) _(double, rint) _(double, exp) _(double, log) _(double, log10)
#define DOUBLE2(_)           _(double, atan2) _(double, hypot) _(double, pow) _(double, fmod)
FLOAT1(DECLARE1)
FLOAT2(DECLARE2)
DOUBLE1(DECLARE1)
DOUBLE2(DECLARE2)
#define PAIR(type, name)     {name, c_##name},
static const struct {
	float (*f)(float), (*c)(float);
} float1[] = {FLOAT1(PAIR)};
static const struct {
	float (*f)(float, float), (*c)(float, float);
} float2[] = {FLOAT2(PAIR)};
static const struct {
	double (*f)(double), (*c)(double);
} double1[] = {DOUBLE1(PAIR)};
static const struct {
	double (*f)(double, double), (*c)(double, double);
} double2[] = {DOUBLE2(PAIR)};
#define COUNT(array)         (int)(sizeof(array) / sizeof(*(array)))
/* Une fois sur deux un nombre ordinaire, sinon n'importe lequel */
static union {
	float f;
	u32 u;
} x, y;
static union {
	double d;
	u32 w[2];
} xd, yd;
static void numbers(int i) {
	x.u = rnd();
	y.u = rnd();
	xd.w[0] = rnd();
	xd.w[1] = rnd();
	yd.w[0] = rnd();
	yd.w[1] = rnd();
	if(i & 1) {
		x.f = (int)(x.u >> 7) / (float)(1 << (y.u >> 27 & 24)) * ((x.u & 1) ? -1 : 1);
		y.f = (int)(y.u >> 7) / (float)(1 << (y.u >> 2 & 31));
		xd.w[1] = (xd.w[1] & 0x81ffffff) | 0x3e000000;
		yd.w[1] = (yd.w[1] & 0x80ffffff) | 0x3f000000;
	}
}
static int wrong, compared;
static void compare_float(float a, float b) {
	compared++;
	wrong += (a != a) ? b == b : memcmp(&a, &b, 4) != 0;
}
static void compare_double(double a, double b) {
	compared++;
	wrong += (a != a) ? b == b : memcmp(&a, &b, 8) != 0;
}
static void compare(void) {
	int i, j;
	for(i = 0; i < 2000; i++) {
		numbers(i);
		for(j = 0; j < COUNT(float1); j++)
			compare_float(float1[j].f(x.f), float1[j].c(x.f));
		for(j = 0; j < COUNT(float2); j++)
			compare_float(float2[j].f(x.f, y.f), float2[j].c(x.f, y.f));
		for(j = 0; j < COUNT(double1); j++)
			compare_double(double1[j].f(xd.d), double1[j].c(xd.d));
		for(j = 0; j < COUNT(double2); j++)
			compare_double(double2[j].f(xd.d, yd.d), double2[j].c(xd.d, yd.d));
	}
	out(1, "assembleur et C : ");
	outu(1, wrong, 0);
	out(1, " differences sur ");
	outu(1, compared, 0);
	out(1, " resultats\n");
}

int main(void) {
	u32 empty;
	int i;
	for(i = 0; i < N; i++) {
		a[i] = (int)(rnd() % 200000 - 100000) / 1000.0f;
		b[i] = (rnd() % 100000 + 1) / 1000.0f;
	}
	WARMRUN(empty, for(i = 0; i < N; i++) result = a[i]);
	MEASURE("sinf()", sinf(a[i]));
	MEASURE("cosf()", cosf(a[i]));
	MEASURE("tanf()", tanf(a[i]));
	MEASURE("atanf()", atanf(a[i]));
	MEASURE("atan2f()", atan2f(a[i], b[i]));
	MEASURE("asinf()", asinf(a[i] * 0.01f));
	MEASURE("acosf()", acosf(a[i] * 0.01f));
	MEASURE("sqrtf()", sqrtf(b[i]));
	MEASURE("floorf()", floorf(a[i]));
	MEASURE("ceilf()", ceilf(a[i]));
	MEASURE("fabsf()", fabsf(a[i]));
	MEASURE("expf()", expf(a[i] * 0.5f));
	MEASURE("logf()", logf(b[i]));
	MEASURE("log10f()", log10f(b[i]));
	MEASURE("powf()", powf(b[i], a[i] * 0.1f));
	MEASURE("fmodf()", fmodf(a[i], b[i]));
	MEASURE("modff()", modff(a[i], &whole));
	MEASURE("ldexpf()", ldexpf(a[i], i & 7));
	MEASURE("longueur d'un vecteur, avec sqrtf()", sqrtf(a[i] * a[i] + b[i] * b[i]));
	for(i = 0; i < N; i++) {
		c[i] = a[i];
		d[i] = b[i];
	}
	WARMRUN(empty, for(i = 0; i < N; i++) result_d = c[i]);
	MEASURE_D("sin()", sin(c[i]));
	MEASURE_D("cos()", cos(c[i]));
	MEASURE_D("tan()", tan(c[i]));
	MEASURE_D("atan()", atan(c[i]));
	MEASURE_D("atan2()", atan2(c[i], d[i]));
	MEASURE_D("asin()", asin(c[i] * 0.0078125));
	MEASURE_D("acos()", acos(c[i] * 0.0078125));
	MEASURE_D("sqrt()", sqrt(d[i]));
	MEASURE_D("hypot()", hypot(c[i], d[i]));
	MEASURE_D("floor()", floor(c[i]));
	MEASURE_D("ceil()", ceil(c[i]));
	MEASURE_D("rint()", rint(c[i]));
	MEASURE_D("exp()", exp(c[i]));
	MEASURE_D("log()", log(d[i]));
	MEASURE_D("log10()", log10(d[i]));
	MEASURE_D("pow()", pow(d[i], c[i]));
	MEASURE_D("fmod()", fmod(c[i], d[i]));
	MEASURE_D("modf()", modf(c[i], &whole_d));
	MEASURE_D("ldexp()", ldexp(c[i], i & 7));
	compare();
	return 0;
}
