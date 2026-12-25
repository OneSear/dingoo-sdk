/* Fonctions mémoire : SDK contre versions réécrites (parties 3.1 et A.1). */
#include "bench.h"
extern void *memcpy(void*, const void*, size_t), *memset(void*, int, size_t), *memmove(void*, const void*, size_t);
extern int memcmp(const void*, const void*, size_t);
extern int strlen(const char*);
extern void *n_memcpy(void*, const void*, size_t), *n_memmove(void*, const void*, size_t),
    *n_memset(void*, int, size_t);
extern int n_memcmp(const void*, const void*, size_t);
extern size_t n_strlen(const char*);
static u8 A[160000] __attribute__((aligned(32))), B[160000] __attribute__((aligned(32))), R[700];
typedef void* (*cp)(void*, const void*, size_t);

static u32 fuzz_copy(cp f, u32 iters, int overlap) {
	u32 bad = 0, k, i;
	for(k = 0; k < iters; k++) {
		u32 n = (k & 3) ? rnd() % 100 : rnd() % 400, da = 40 + rnd() % 64,
		    sa = 40 + rnd() % 64;
		u8* S = overlap ? A : B;
		for(i = 0; i < 600; i++) {
			A[i] = rnd();
			if(!overlap)
				B[i] = rnd();
		}
		for(i = 0; i < 600; i++)
			R[i] = A[i];
		{
			u8 T[400];
			for(i = 0; i < n; i++)
				T[i] = S[sa + i];
			for(i = 0; i < n; i++)
				R[da + i] = T[i];
		}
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
static u32 fuzz_set(u32 iters) {
	u32 bad = 0, k, i;
	for(k = 0; k < iters; k++) {
		u32 n = rnd() % 300, da = 40 + rnd() % 64;
		int v = rnd() & 255;
		for(i = 0; i < 500; i++)
			R[i] = A[i] = rnd();
		for(i = 0; i < n; i++)
			R[da + i] = v;
		n_memset(A + da, v, n);
		for(i = 0; i < 500; i++)
			if(A[i] != R[i]) {
				bad++;
				break;
			}
	}
	return bad;
}
static u32 fuzz_cmp(u32 iters) {
	u32 bad = 0, k, i;
	for(k = 0; k < iters; k++) {
		u32 n = rnd() % 64, a = rnd() & 7, b = rnd() & 7;
		int r0 = 0, r;
		for(i = 0; i < n; i++)
			A[a + i] = B[b + i] = rnd();
		if(n && (k & 1))
			A[a + rnd() % n] ^= 1 << (rnd() & 7);
		for(i = 0; i < n && !r0; i++)
			r0 = (int)A[a + i] - (int)B[b + i];
		r = n_memcmp(A + a, B + b, n);
		if((r < 0) != (r0 < 0) || (r > 0) != (r0 > 0))
			bad++;
		for(i = 0; i < n; i++)
			A[a + i] = 1 + (rnd() % 255);
		A[a + n] = 0;
		if(n_strlen((char*)A + a) != n)
			bad++;
	}
	return bad;
}
int main(void) {
	u32 a, b;
	volatile int sink;
	(void)sink;
	out(1, "fuzz n_memcpy  errors=");
	outu(1, fuzz_copy(n_memcpy, 1500, 0), 0);
	out(1, "\nfuzz n_memmove errors=");
	outu(1, fuzz_copy(n_memmove, 1500, 1), 0);
	out(1, "\nfuzz n_memset  errors=");
	outu(1, fuzz_set(1500), 0);
	out(1, "\nfuzz n_memcmp/strlen errors=");
	outu(1, fuzz_cmp(1500), 0);
	out(1, "\nfuzz SDK memcpy errors=");
	outu(1, fuzz_copy(memcpy, 500, 0), 0);
	out(1, "\n");
	COLDRUN(a, memcpy(A, B, 153600));
	COLDRUN(b, n_memcpy(A, B, 153600));
	row("memcpy 153600 octets (une image, hors cache)", a, b);
	WARMRUN(a, memcpy(A, B, 4096));
	WARMRUN(b, n_memcpy(A, B, 4096));
	row("memcpy 4096 octets (en cache)", a, b);
	WARMRUN(a, memcpy(A, B, 640));
	WARMRUN(b, n_memcpy(A, B, 640));
	row("memcpy 640 octets (une ligne, en cache)", a, b);
	WARMRUN(a, memcpy(A, B + 2, 640));
	WARMRUN(b, n_memcpy(A, B + 2, 640));
	row("memcpy 640 octets, source decalee de 2", a, b);
	WARMRUN(a, memcpy(A, B, 32));
	WARMRUN(b, n_memcpy(A, B, 32));
	row("memcpy 32 octets", a, b);
	WARMRUN(a, memcpy(A, B, 8));
	WARMRUN(b, n_memcpy(A, B, 8));
	row("memcpy 8 octets", a, b);
	COLDRUN(a, memset(A, 0, 153600));
	COLDRUN(b, n_memset(A, 0, 153600));
	row("memset 153600 octets (hors cache)", a, b);
	WARMRUN(a, memset(A, 0, 4096));
	WARMRUN(b, n_memset(A, 0, 4096));
	row("memset 4096 octets (en cache)", a, b);
	WARMRUN(a, memmove(A + 640, A, 4096));
	WARMRUN(b, n_memmove(A + 640, A, 4096));
	row("memmove arriere 4096 octets (en cache)", a, b);
	n_memset(A, 7, 4096);
	n_memset(B, 7, 4096);
	WARMRUN(a, sink = memcmp(A, B, 1024));
	WARMRUN(b, sink = n_memcmp(A, B, 1024));
	row("memcmp 1024 octets egaux", a, b);
	A[200] = 0;
	WARMRUN(a, sink = strlen((char*)A));
	WARMRUN(b, sink = n_strlen((char*)A));
	row("strlen 200", a, b);
	return 0;
}
