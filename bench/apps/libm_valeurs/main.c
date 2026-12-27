/* Fonctions de math.h en double précision, comparées aux résultats exacts : valeurs ordinaires, très petites, très grandes, infinies,
 * hors du domaine. Un écart de quelques unités du dernier chiffre est normal. */
#include "bench.h"
#include <math.h>
typedef unsigned long long u64;
#include "valeurs.h"

static u64 bits(double x) {
	union {
		double d;
		u64 u;
	} v;
	v.d = x;
	return v.u;
}
static double number(u64 x) {
	union {
		u64 u;
		double d;
	} v;
	v.u = x;
	return v.d;
}
/* Écart entre deux résultats, en unités du dernier chiffre */
static u32 distance(u64 a, u64 b) {
	const u64 inf = 0x7FF0000000000000ull, sign = 1ull << 63;
	u64 d;
	if((a & ~sign) > inf || (b & ~sign) > inf) /* l'un des deux n'est pas un nombre */
		return (a & ~sign) > inf && (b & ~sign) > inf ? 0 : ~0u;
	if((a ^ b) & sign)
		return ~0u;
	d = a > b ? a - b : b - a;
	return d > 0xFFFFFFFFu ? ~0u : (u32)d;
}
static void hexadecimal(u64 x) { outx(2, x >> 32), outx(2, x); }
static u32 worst;
static int wrong;
static void compare(const char* name, u64 x, const u64* y, u64 got, u64 expected, u32 ulps) {
	u32 d = distance(got, expected);
	if(d <= ulps) {
		if(d > worst)
			worst = d;
		return;
	}
	if(!wrong++)
		out(2, name), out(2, " : FAUX\n");
	out(2, "   de "), hexadecimal(x);
	if(y)
		out(2, " et "), hexadecimal(*y);
	out(2, " : "), hexadecimal(got), out(2, " au lieu de "), hexadecimal(expected), out(2, "\n");
}
static void finish_function(const char* name) {
	if(!wrong)
		out(2, name), out(2, " : ok, ecart de "), outu(2, worst, 0), out(2, " au plus\n");
	worst = wrong = 0;
}
#define ONE(f, ulps, ...) \
	{ \
		static const u64 expected[] = {__VA_ARGS__}; \
		for(i = 0; i < sizeof in1 / sizeof *in1; i++) \
			compare(#f "()", in1[i], 0, bits(f(number(in1[i]))), expected[i], ulps); \
		finish_function(#f "()"); \
	}
#define TWO(f, ulps, ...) \
	{ \
		static const u64 expected[] = {__VA_ARGS__}; \
		for(i = 0; i < sizeof in2 / sizeof *in2; i++) \
			compare(#f "()", in2[i][0], &in2[i][1], bits(f(number(in2[i][0]), number(in2[i][1]))), expected[i], ulps); \
		finish_function(#f "()"); \
	}
static void check(const char* what, int ok) { out(2, what), out(2, ok ? " : ok\n" : " : FAUX\n"); }

int main(int argc, char** argv) {
	u32 i;
	int e = 99;
	double whole, part;
	ALL_ONE
	ALL_TWO
	part = frexp(-12.5, &e);
	check("frexp(-12.5)", part == -0.78125 && e == 4);
	part = frexp(5e-324, &e);
	check("frexp(5e-324)", part == 0.5 && e == -1073);
	part = modf(-3.75, &whole);
	check("modf(-3.75)", part == -0.75 && whole == -3);
	part = modf(1e300, &whole);
	check("modf(1e300)", part == 0 && whole == 1e300);
	check("ldexp()", ldexp(0.75, 5) == 24 && ldexp(1, -1074) == 5e-324 && ldexp(1, 5000) == HUGE_VAL && ldexp(-3, -5000) == 0);
	check("scalbn()", scalbn(0.75, 5) == 24 && scalbn(5e-324, 1074) == 1 && scalbn(3, -1076) == 5e-324);
	check("scalb()", scalb(1.5, 10) == 1536);
	check("ilogb()", ilogb(1) == 0 && ilogb(1023) == 9 && ilogb(0.3) == -2 && ilogb(5e-324) == -1074);
	check("lrint()", lrint(2.5) == 2 && lrint(3.5) == 4 && lrint(-2.5) == -2 && lrint(1e9 + 0.4) == 1000000000);
	check("finite()", finite(1e308) && !finite(HUGE_VAL) && !finite(number(0x7FF8000000000000ull)));
	check("isnan()", !isnan(1.0) && isnan(number(0x7FF8000000000000ull)) && !isnan(HUGE_VAL));
	check("jn(), yn()", fabs(jn(2, 3.0) - 0.48609126058589109) < 1e-14 && fabs(yn(2, 3.0) + 0.16040039348492373) < 1e-14 &&
	    fabs(jn(5, 1.0) - 2.4975773021123443e-4) < 1e-17);
	return 0;
}
