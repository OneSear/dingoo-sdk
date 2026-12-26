/* Résultats exacts des calculs en virgule fixe, pour juger ceux du SDK (t_fix.c, t_fix2.c et fixall.c) */
#include <stdbool.h>
static inline fix16_t x_mul(fix16_t a, fix16_t b) { return (fix16_t)(((int64_t)a * b + 0x8000) >> 16); }
/* a / b arrondi au plus proche : la moitié de b s'ajoute en s'éloignant de zéro */
static inline int64_t x_quotient(fix16_t a, fix16_t b) {
	return ((int64_t)a * 65536 + ((a < 0) == (b < 0) ? b / 2 : -(b / 2))) / b;
}
static inline fix16_t x_div(fix16_t a, fix16_t b) { return (fix16_t)x_quotient(a, b); }
static inline fix16_t x_sdiv(fix16_t a, fix16_t b) {
	int64_t q = x_quotient(a, b);
	return q > INT32_MAX ? INT32_MAX : q < INT32_MIN ? INT32_MIN : (fix16_t)q;
}
/* r est-il la partie entière de la racine carrée ? Pour un nombre négatif, le SDK renvoie 0. */
static inline bool x_is_sqrt(fix16_t v, uint32_t r) {
	uint64_t n = v < 0 ? 0 : (uint64_t)v << 16;
	return (uint64_t)r * r <= n && (uint64_t)(r + 1) * (r + 1) > n;
}
/* sinus d'un angle de -pi à pi, par sa série */
static inline fix16_t x_sin(fix16_t a) {
	double x = a / 65536.0, t = x, s = x;
	int i;
	for(i = 1; i < 14; i++) {
		t = -t * x * x / ((2 * i) * (2 * i + 1));
		s += t;
	}
	return (fix16_t)(s < 0 ? s * 65536 - 0.5 : s * 65536 + 0.5);
}
