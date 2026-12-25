/* Calculs flottants sur des valeurs extrêmes ou au hasard : zéros signés, nombres minuscules, infinis, NaN, etc.
 * Les calculs et leurs résultats bruts vont sur la sortie 1 ; ieee.c les vérifie (parties 2.1 et 3.3). */
#include "bench.h"
#include "float_ops.h"
static const u32 FX[] = {0,          0x80000000, 1,          0x80000001, 0x007FFFFF, 0x807FFFFF, 0x00800000,
                         0x00800001, 0x01000000, 0x33800000, 0x34000000, 0x3F000000, 0x3F7FFFFF, 0x3F800000,
                         0xBF800000, 0x3F800001, 0x3FC00000, 0x40000000, 0x40490FDB, 0x4B7FFFFF, 0x4B800000,
                         0x4B800001, 0x4EFFFFFF, 0x4F000000, 0xCF000000, 0xCF000001, 0x4F800000, 0x7F000000,
                         0x7F7FFFFF, 0xFF7FFFFF, 0x7F800000, 0xFF800000, 0x7FC00000, 0x7FBFFFFF};
static const uint64_t DX[] = {
    0x0000000000000000ull, 0x8000000000000000ull, 0x0000000000000001ull, 0x8000000000000001ull, 0x000FFFFFFFFFFFFFull,
    0x0010000000000000ull, 0x0010000000000001ull, 0x3CA0000000000000ull, 0x3CB0000000000000ull, 0x3FE0000000000000ull,
    0x3FEFFFFFFFFFFFFFull, 0x3FF0000000000000ull, 0xBFF0000000000000ull, 0x3FF0000000000001ull, 0x3FF8000000000000ull,
    0x400921FB54442D18ull, 0x433FFFFFFFFFFFFFull, 0x4340000000000000ull, 0x41DFFFFFFFC00000ull, 0x41E0000000000000ull,
    0xC1E0000000000000ull, 0xC1E0000000200000ull, 0x41F0000000000000ull, 0x3690000000000000ull, 0x3690000000000001ull,
    0x36A0000000000000ull, 0x380FFFFF00000000ull, 0x47EFFFFFE0000000ull, 0x47EFFFFFF0000000ull, 0x47F0000000000000ull,
    0x7FEFFFFFFFFFFFFFull, 0x7FE0000000000000ull, 0x7FF0000000000000ull, 0xFFF0000000000000ull, 0x7FF8000000000000ull,
    0x7FF7FFFFFFFFFFFFull};
#define NF (sizeof FX / sizeof *FX)
#define ND (sizeof DX / sizeof *DX)
#define DRAWS 3000
static calc_t C[62000];
static u32 n;
static void add(u32 op, num_t x, num_t y) {
	C[n].op = op;
	C[n].x = x;
	C[n].y = y;
	C[n++].r = calc(op, x, y);
}
static num_t fl(u32 u) {
	num_t v;
	v.u[0] = u;
	v.u[1] = 0;
	return v;
}
static num_t db(u32 low, u32 high) {
	num_t v;
	v.u[0] = low;
	v.u[1] = high;
	return v;
}
static num_t dx(u32 i) { return db(DX[i], DX[i] >> 32); }
/* un tirage sur deux : motif quelconque ; sinon, nombre dont l'exposant est compris entre from et from + count - 1 */
static num_t rand_f(u32 any, u32 from, u32 count) {
	return fl(any ? rnd() : (rnd() & 0x807FFFFF) | ((from + rnd() % count) << 23));
}
static num_t rand_d(u32 any, u32 from, u32 count) {
	u32 low = rnd();
	return db(low, any ? rnd() : (rnd() & 0x800FFFFF) | ((from + rnd() % count) << 20));
}
static void pairs(u32 op, num_t x, num_t y) {
	u32 k;
	for(k = 0; k < 5; k++)
		add(op + k, x, y);
}
static void single(u32 op, num_t x) {
	add(op, x, fl(0));
	add(op + 1, x, fl(0));
}
int main(void) {
	u32 i, j;
	for(i = 0; i < NF; i++)
		for(j = 0; j < NF; j++)
			pairs(OP_FLOAT, fl(FX[i]), fl(FX[j]));
	for(i = 0; i < DRAWS; i++) {
		num_t x = rand_f(i & 1, 120, 16), y = rand_f(i & 1, 120, 16);
		pairs(OP_FLOAT, x, y);
	}
	for(i = 0; i < ND; i++)
		for(j = 0; j < ND; j++)
			pairs(OP_DOUBLE, dx(i), dx(j));
	for(i = 0; i < DRAWS; i++) {
		num_t x = rand_d(i & 1, 1016, 16), y = rand_d(i & 1, 1016, 16);
		pairs(OP_DOUBLE, x, y);
	}
	for(i = 0; i < NF; i++)
		single(OP_FROM_FLOAT, fl(FX[i]));
	for(i = 0; i < DRAWS; i++)
		single(OP_FROM_FLOAT, rand_f(i & 1, 120, 40));
	for(i = 0; i < ND; i++)
		single(OP_FROM_DOUBLE, dx(i));
	for(i = 0; i < DRAWS; i++)
		single(OP_FROM_DOUBLE, rand_d(i & 1, 870, 290));
	for(i = 0; i < 64; i++)
		single(OP_FROM_INT, fl((1u << (i & 31)) - (i >> 5)));
	for(i = 0; i < DRAWS; i++) {
		u32 v = rnd();
		single(OP_FROM_INT, fl((int32_t)v >> (rnd() % 31)));
	}
	sc(4004, 1, (long)C, n * sizeof *C);
	outu(2, n, 0);
	out(2, " calculs\n");
	return 0;
}
