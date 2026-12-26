/* Durée des fonctions float de libm, à côté des versions double. Leur précision est mesurée par floatall.c. */
#include "bench.h"
#include <math.h>
#define N 512
static float a[N], b[N]; /* entre -100 et 100, et entre 0 et 100 */
static volatile float result;
#define MEASURE(name, call)                       \
	do {                                          \
		u32 c;                                    \
		int i;                                    \
		WARMRUN(c, for(i = 0; i < N; i++) result = call); \
		row(name, (c - empty) / N);               \
	} while(0)

int main(void) {
	u32 empty;
	int i;
	for(i = 0; i < N; i++) {
		a[i] = (int)(rnd() % 200000 - 100000) / 1000.0f;
		b[i] = (rnd() % 100000 + 1) / 1000.0f;
	}
	WARMRUN(empty, for(i = 0; i < N; i++) result = a[i]);
	MEASURE("sin()", sin(a[i]));
	MEASURE("sinf()", sinf(a[i]));
	MEASURE("cosf()", cosf(a[i]));
	MEASURE("tanf()", tanf(a[i]));
	MEASURE("atan2()", atan2(a[i], b[i]));
	MEASURE("atan2f()", atan2f(a[i], b[i]));
	MEASURE("acosf()", acosf(a[i] * 0.01f));
	MEASURE("sqrt()", sqrt(b[i]));
	MEASURE("sqrtf()", sqrtf(b[i]));
	MEASURE("floorf()", floorf(a[i]));
	MEASURE("fabsf()", fabsf(a[i]));
	MEASURE("expf()", expf(a[i] * 0.5f));
	MEASURE("logf()", logf(b[i]));
	MEASURE("log10f()", log10f(b[i]));
	MEASURE("powf()", powf(b[i], a[i] * 0.1f));
	MEASURE("fmodf()", fmodf(a[i], b[i]));
	MEASURE("longueur d'un vecteur, avec sqrt()", sqrt(a[i] * a[i] + b[i] * b[i]));
	MEASURE("longueur d'un vecteur, avec sqrtf()", sqrtf(a[i] * a[i] + b[i] * b[i]));
	return 0;
}
