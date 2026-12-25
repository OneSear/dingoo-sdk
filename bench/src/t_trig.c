/* Trigonométrie du SDK en virgule fixe : valeur obtenue et valeur attendue, en 1/65536 (partie 6.1). */
#include "bench.h"
#include <sml/fixmath.h>
#define P(s) out(1, s)
static void S(int v) {
	if(v < 0) {
		P("-");
		outu(1, -v, 0);
	} else
		outu(1, v, 0);
}
static void t(const char* n, int got, int want) {
	P(n);
	P(" = ");
	S(got);
	P(" (attendu ");
	S(want);
	P(")\n");
}
int main(void) {
	t("asin(0,1)", fix16_asin(6554), 6565);
	t("asin(0,5)", fix16_asin(32768), 34315);
	t("asin(-0,5)", fix16_asin(-32768), -34315);
	t("asin(1)", fix16_asin(65536), 102944);
	t("acos(0,5)", fix16_acos(32768), 68629);
	t("acos(1)", fix16_acos(65536), 0);
	t("atan(0,1)", fix16_atan(6554), 6532);
	t("atan(0,25)", fix16_atan(16384), 16055);
	t("atan(0,4)", fix16_atan(26214), 24937);
	t("atan(0,5)", fix16_atan(32768), 30386);
	t("atan(1)", fix16_atan(65536), 51472);
	t("atan(2)", fix16_atan(131072), 72558);
	t("atan(-0,4)", fix16_atan(-26214), -24937);
	t("atan(-1)", fix16_atan(-65536), -51472);
	t("atan2(0,1)", fix16_atan2(0, 65536), 0);
	t("atan2(0,-1)", fix16_atan2(0, -65536), 205887);
	t("atan2(1,1)", fix16_atan2(65536, 65536), 51472);
	t("atan2(1,-1)", fix16_atan2(65536, -65536), 154416);
	t("atan2(-1,1)", fix16_atan2(-65536, 65536), -51472);
	t("atan2(-1,-1)", fix16_atan2(-65536, -65536), -154416);
	t("atan2(1,0)", fix16_atan2(65536, 0), 102944);
	t("atan2(-32768,-32768)", fix16_atan2(INT32_MIN, INT32_MIN), -154416);
	t("sin(pi/2)", fix16_sin(102944), 65536);
	t("cos(0)", fix16_cos(0), 65536);
	t("sqrt(2)", fix16_sqrt(131072), 92682);
	t("sqrt(0,25)", fix16_sqrt(16384), 32768);
	/* sans fin avec le SDK d'origine */
	t("atan(200)", fix16_atan(200 << 16), 102616);
	t("atan2(200,1)", fix16_atan2(200 << 16, 65536), 102616);
	t("sqrt(-1)", fix16_sqrt(-65536), 0);
	return 0;
}
