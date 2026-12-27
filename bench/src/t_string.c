/* Fonctions mémoire : essais au hasard, puis durées (parties 3.1 et A.1). */
#include "bench.h"
#include <string.h>
static u8 A[160000] __attribute__((aligned(32))), B[160000] __attribute__((aligned(32))), R[1200];
typedef void* (*cp)(void*, const void*, size_t);

static u32 fuzz_copy(cp f, int overlap) {
	u32 bad = 0, k, i;
	for(k = 0; k < 1500; k++) {
		u32 n = (k & 3) ? rnd() % 100 : rnd() % 400, da = 40 + rnd() % 64, sa = 40 + rnd() % 64;
		u8 *S = overlap ? A : B, T[400];
		for(i = 0; i < 600; i++) {
			A[i] = rnd();
			if(!overlap)
				B[i] = rnd();
			R[i] = A[i];
		}
		for(i = 0; i < n; i++)
			T[i] = S[sa + i];
		for(i = 0; i < n; i++)
			R[da + i] = T[i];
		if(f(A + da, S + sa, n) != A + da)
			bad++;
		for(i = 0; i < 600; i++)
			if(A[i] != R[i]) {
				bad++;
				break;
			}
	}
	return bad;
}
static u32 fuzz_set(void) {
	u32 bad = 0, k, i;
	for(k = 0; k < 1500; k++) {
		/* une fois sur trois, assez long pour réserver les lignes du cache au lieu de les lire (160 octets) */
		u32 n = rnd() % (k % 3 ? 300 : 900), da = 40 + rnd() % 64;
		int v = rnd() & 255;
		for(i = 0; i < 1100; i++)
			R[i] = A[i] = rnd();
		for(i = 0; i < n; i++)
			R[da + i] = v;
		memset(A + da, v, n);
		for(i = 0; i < 1100; i++)
			if(A[i] != R[i]) {
				bad++;
				break;
			}
	}
	return bad;
}
static u32 fuzz_cmp(void) {
	u32 bad = 0, k, i;
	for(k = 0; k < 1500; k++) {
		u32 n = rnd() % 64, a = rnd() & 7, b = rnd() & 7;
		int r0 = 0, r;
		for(i = 0; i < n; i++)
			A[a + i] = B[b + i] = rnd();
		if(n && (k & 1))
			A[a + rnd() % n] ^= 1 << (rnd() & 7);
		for(i = 0; i < n && !r0; i++)
			r0 = (int)A[a + i] - (int)B[b + i];
		r = memcmp(A + a, B + b, n);
		if((r < 0) != (r0 < 0) || (r > 0) != (r0 > 0))
			bad++;
		for(i = 0; i < n; i++)
			A[a + i] = 1 + (rnd() % 255);
		A[a + n] = 0;
		if(strlen((char*)A + a) != n)
			bad++;
	}
	return bad;
}
static void result(const char* n, u32 bad) {
	out(1, n);
	outu(1, bad, 0);
	out(1, " erreurs sur 1500\n");
}
int main(void) {
	u32 a;
	volatile int sink;
	(void)sink;
	result("memcpy          : ", fuzz_copy(memcpy, 0));
	result("memmove         : ", fuzz_copy(memmove, 1));
	result("memset          : ", fuzz_set());
	result("memcmp et strlen: ", fuzz_cmp());
	COLDRUN(a, memcpy(A, B, 153600));
	row("memcpy 153600 octets (une image, hors cache)", a);
	WARMRUN(a, memcpy(A, B, 4096));
	row("memcpy 4096 octets (en cache)", a);
	WARMRUN(a, memcpy(A, B, 640));
	row("memcpy 640 octets (une ligne, en cache)", a);
	WARMRUN(a, memcpy(A, B + 2, 640));
	row("memcpy 640 octets, source decalee de 2", a);
	WARMRUN(a, memcpy(A, B, 32));
	row("memcpy 32 octets", a);
	WARMRUN(a, memcpy(A, B, 8));
	row("memcpy 8 octets", a);
	COLDRUN(a, memset(A, 0, 153600));
	row("memset 153600 octets (hors cache)", a);
	WARMRUN(a, memset(A, 0, 4096));
	row("memset 4096 octets (en cache)", a);
	/* Les tailles que remet à zéro un émulateur, à chaque ligne d'image : le code est en cache, pas le bloc */
	COLD();
	memset(A + 65536, 0, 512);
	memset(A + 98304, 0, 256);
	a = CYC();
	memset(A, 0, 256);
	a = CYC() - a;
	row("memset 256 octets (hors cache)", a);
	a = CYC();
	memset(A + 32768, 0, 512);
	a = CYC() - a;
	row("memset 512 octets (hors cache)", a);
	WARMRUN(a, memset(A, 0, 256));
	row("memset 256 octets (en cache)", a);
	WARMRUN(a, memmove(A + 640, A, 4096));
	row("memmove arriere 4096 octets (en cache)", a);
	memset(A, 7, 4096);
	memset(B, 7, 4096);
	WARMRUN(a, sink = memcmp(A, B, 1024));
	row("memcmp 1024 octets egaux", a);
	A[200] = 0;
	WARMRUN(a, sink = strlen((char*)A));
	row("strlen 200", a);
	return 0;
}
