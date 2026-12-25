/* Nombres flottants : routines de GCC 4.1.2 ou de compiler-rt, selon l'édition de liens (partie 3.3).
 * La somme de contrôle des résultats doit être la même dans les deux cas. */
#include "bench.h"
volatile float fs;
volatile double ds;
volatile int is;
static float A[256], B[256];
static double DA[256], DB[256];
#define L(e)                   \
	for(i = 0; i < 256; i++) { \
		e;                     \
	}
#define T(n, e)              \
	do {                     \
		WARMRUN(a, L(e));    \
		out(2, n);           \
		outu(2, a / 256, 0); \
		out(2, " cycles\n"); \
	} while(0)
int main(void) {
	u32 i, a, h = 0;
	for(i = 0; i < 256; i++) {
		A[i] = (float)(int)((rnd() % 200000) - 100000) / 37.0f;
		B[i] = (float)(int)((rnd() % 9000) + 1) / 11.0f;
		DA[i] = A[i];
		DB[i] = B[i];
	}
	T("float  a*b   ", fs = A[i] * B[i]);
	T("float  a+b   ", fs = A[i] + B[i]);
	T("float  a/b   ", fs = A[i] / B[i]);
	T("float  a<b   ", is = A[i] < B[i]);
	T("(int)float   ", is = (int)A[i]);
	T("(float)int   ", fs = (float)(int)i);
	T("double a*b   ", ds = DA[i] * DB[i]);
	T("double a+b   ", ds = DA[i] + DB[i]);
	for(i = 0; i < 256; i++) {
		union {
			float f;
			u32 u;
		} x;
		union {
			double d;
			u32 u[2];
		} y;
		x.f = A[i] * B[i];
		h = h * 31 + x.u;
		x.f = A[i] + B[i];
		h = h * 31 + x.u;
		x.f = A[i] - B[i];
		h = h * 31 + x.u;
		x.f = A[i] / B[i];
		h = h * 31 + x.u;
		h = h * 31 + (u32)(int)A[i];
		h = h * 31 + (A[i] < B[i]);
		y.d = DA[i] * DB[i];
		h = h * 31 + y.u[0] + 7 * y.u[1];
		y.d = DA[i] + DB[i];
		h = h * 31 + y.u[0] + 7 * y.u[1];
	}
	out(1, "crc resultats=");
	outx(1, h);
	out(1, "\n");
	return 0;
}
