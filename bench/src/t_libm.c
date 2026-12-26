/* Durée des fonctions de libm. Leur précision est mesurée par floatall.c et doubleall.c. */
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
	return 0;
}
