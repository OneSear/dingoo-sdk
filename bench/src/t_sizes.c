/* Fonctions mémoire réécrites : toutes les petites tailles et tous les alignements (parties 2.1 et 3.1). */
#include "bench.h"
extern void *n_memcpy(void*, const void*, size_t), *n_memmove(void*, const void*, size_t),
    *n_memset(void*, int, size_t);
extern int n_memcmp(const void*, const void*, size_t);
extern size_t n_strlen(const char*);
#define N 512
/* D reçoit le résultat, E ce qu'il devrait être : elles sont comparées en entier, pour voir aussi les débordements */
static u8 D[N] __attribute__((aligned(32))), E[N] __attribute__((aligned(32))), S[N] __attribute__((aligned(32)));
static u32 tests, bad;
static bool same(void) {
	const u32 *a = (const u32*)D, *b = (const u32*)E;
	u32 i, c = 0;
	for(i = 0; i < N / 4; i++)
		c |= a[i] ^ b[i];
	return c == 0;
}
static void fill(void) {
	u32 i, *d = (u32*)D, *e = (u32*)E;
	for(i = 0; i < N / 4; i++)
		d[i] = e[i] = i * 0x01030507 + 0x11223344;
}
static void report(const char* n) {
	out(1, n);
	outu(1, tests, 6);
	out(1, " essais, ecarts=");
	outu(1, bad, 0);
	out(1, "\n");
	tests = bad = 0;
}
int main(void) {
	static const int v[] = {0, 0xA5, -1};
	u32 i, k, n, a, b;
	int dist;
	for(i = 0; i < N; i++)
		S[i] = rnd();
	for(n = 0; n <= 200; n += n < 80 ? 1 : 7)
		for(a = 0; a < 32; a += n < 40 ? 1 : 3)
			for(b = 0; b < 4; b++, tests++) {
				fill();
				for(k = 0; k < n; k++)
					E[64 + a + k] = S[32 + b + k];
				bad += n_memcpy(D + 64 + a, S + 32 + b, n) != D + 64 + a || !same();
			}
	report("memcpy ");
	for(n = 0; n <= 150; n += n < 70 ? 1 : 9)
		for(a = 0; a < 4; a++)
			for(dist = -70; dist <= 70; dist++, tests++) { /* zones qui se chevauchent */
				u8 *s = D + 160 + a, *d = s + dist, *es = E + 160 + a, *ed = es + dist;
				fill();
				if(dist < 0)
					for(k = 0; k < n; k++)
						ed[k] = es[k];
				else
					for(k = n; k-- > 0;)
						ed[k] = es[k];
				bad += n_memmove(d, s, n) != d || !same();
			}
	report("memmove");
	for(n = 0; n <= 200; n += n < 80 ? 1 : 7)
		for(a = 0; a < 32; a++)
			for(b = 0; b < 3; b++, tests++) {
				fill();
				for(k = 0; k < n; k++)
					E[64 + a + k] = v[b];
				bad += n_memset(D + 64 + a, v[b], n) != D + 64 + a || !same();
			}
	report("memset ");
	for(n = 1; n <= 70; n++)
		for(a = 0; a < 4; a++)
			for(b = 0; b < 4; b++)
				for(k = 0; k <= n; k += n > 20 ? 3 : 1, tests++) { /* k : octet différent, aucun si k == n */
					int r, w = 0;
					for(i = 0; i < n; i++)
						D[64 + a + i] = E[64 + b + i] = S[i];
					D[64 + a + n] = 1;
					E[64 + b + n] = 200;
					if(k < n) {
						u8 x = rnd(), y = rnd();
						D[64 + a + k] = x;
						E[64 + b + k] = y;
						w = x < y ? -1 : x > y;
					}
					r = n_memcmp(D + 64 + a, E + 64 + b, n);
					bad += (r < 0) != (w < 0) || (r > 0) != (w > 0);
				}
	report("memcmp ");
	for(n = 0; n <= 150; n++)
		for(a = 0; a < 4; a++, tests++) {
			for(i = 0; i < N; i++)
				D[i] = i % 3 ? 0x80 : 0x01;
			D[64 + a + n] = 0;
			bad += n_strlen((char*)D + 64 + a) != n;
		}
	report("strlen ");
	return 0;
}
