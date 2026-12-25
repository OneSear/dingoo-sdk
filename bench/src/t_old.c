/* Bugs des anciennes versions rapides de memcpy, désactivées dans le SDK d'origine (parties 6.1 et 7). */
#include "bench.h"
/* memcpy tel qu'il était avant la mise en commentaire de ses optimisations */
void* old_memcpy(void* outDest, const void* inSrc, size_t inLength) {
	size_t i, j;
	(void)j;
#include "old_memcpy.inc"
	{
		for(i = 0; i < inLength; i++)
			((uint8_t*)outDest)[i] = ((uint8_t*)inSrc)[i];
	}
	return outDest;
}
extern void* _memcpy_fast(void*, const void*, size_t);
static u8 a[64] __attribute__((aligned(32))), b[64] __attribute__((aligned(32)));
static void show(const char* t, const u8* p, int n) {
	int i;
	out(1, t);
	for(i = 0; i < n; i++) {
		char c[2] = {p[i], 0};
		out(1, c);
	}
	out(1, "\n");
}
int main(void) {
	int i;
	for(i = 0; i < 64; i++) {
		a[i] = '.';
		b[i] = 'A' + i % 26;
	}
	old_memcpy(a + 2, b + 2, 7);
	show("source              ", b, 16);
	show("ancienne opt. 16bit ", a, 16);
	out(1, "attendu             ..CDEFGHI.......\n");
	for(i = 0; i < 64; i++) {
		a[i] = '.';
		b[i] = 'A' + i % 26;
	}
	_memcpy_fast(a, b, 16);
	show("_memcpy_fast dst    ", a, 20);
	show("_memcpy_fast source ", b, 20);
	return 0;
}
