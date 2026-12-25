/* Opérations flottantes de t_float2.c. ieee.c les refait avec l'unité de calcul de l'ordinateur, qui suit la norme. */
#include <stdint.h>
typedef union {
	float f;
	double d;
	int32_t i;
	uint32_t u[2]; /* poids faible, poids fort */
} num_t;
typedef struct {
	uint32_t op;
	num_t x, y, r;
} calc_t;
enum { OP_FLOAT, OP_DOUBLE = 5, OP_FROM_FLOAT = 10, OP_FROM_DOUBLE = 12, OP_FROM_INT = 14, OPS = 16 };
#define COMPARE(a, b)                                                                                      \
	((a < b) | (a <= b) << 1 | (a > b) << 2 | (a >= b) << 3 | (a == b) << 4 | (a != b) << 5 |              \
	 (__builtin_isunordered(a, b) != 0) << 6)
static num_t calc(uint32_t op, num_t x, num_t y) {
	num_t r;
	r.u[0] = r.u[1] = 0;
	switch(op) {
		case 0: r.f = x.f + y.f; break;
		case 1: r.f = x.f - y.f; break;
		case 2: r.f = x.f * y.f; break;
		case 3: r.f = x.f / y.f; break;
		case 4: r.i = COMPARE(x.f, y.f); break;
		case 5: r.d = x.d + y.d; break;
		case 6: r.d = x.d - y.d; break;
		case 7: r.d = x.d * y.d; break;
		case 8: r.d = x.d / y.d; break;
		case 9: r.i = COMPARE(x.d, y.d); break;
		case 10: r.i = (int32_t)x.f; break;
		case 11: r.d = x.f; break;
		case 12: r.i = (int32_t)x.d; break;
		case 13: r.f = x.d; break;
		case 14: r.f = x.i; break;
		case 15: r.d = x.i; break;
	}
	return r;
}
