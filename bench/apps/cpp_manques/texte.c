/* bench.h ne se compile qu'en C. */
#include "bench.h"
void text(const char* s) { out(2, s); }

/* L'application appelle free() du firmware à travers un saut : le modifier fait passer les blocs rendus par ici. */
extern void free(void* p);
extern void __dcache_writeback_all(void);
extern void __icache_invalidate_all(void);
static void (*firmware_free)(void* p);
void* last_freed;
static void watched_free(void* p) {
	last_freed = p;
	firmware_free(p);
}
void watch_free(void) {
	u32* jump = (u32*)free;
	firmware_free = (void (*)(void*))(0x80000000 | (*jump & 0x03FFFFFF) << 2);
	*jump = 0x08000000 | ((u32)watched_free >> 2 & 0x03FFFFFF);
	__dcache_writeback_all(); /* le processeur ne voit le nouveau saut qu'une fois les caches vidés */
	__icache_invalidate_all();
}
