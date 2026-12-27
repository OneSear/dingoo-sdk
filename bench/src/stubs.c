/* Remplace le firmware et µC/OS-II dans le simulateur.
 * REAL_LIBC : le programme utilise le malloc.c ou le snprintf.c du SDK, on ne remplace que ce qui est en dessous.
 * WHOLE_LIBC : le programme utilise toute la libc du SDK.
 * NO_LCD    : le programme fournit son propre framebuffer.
 * NO_OS     : le programme fournit ses propres tâches et sémaphores. */
#include "bench.h"
static u8 heap[6 << 20] __attribute__((aligned(32)));
static u32 hp;
bool heap_may_fail; /* mémoire pleine : malloc() renvoie NULL au lieu d'arrêter le programme */
void* malloc(size_t n) {
	void* p = heap + hp;
	hp += (n + 15) & ~7u;
	if(hp > sizeof heap) {
		if(heap_may_fail) {
			hp -= (n + 15) & ~7u;
			return 0;
		}
		out(2, "heap exhausted\n");
		sc(4001, 77, 0, 0);
	}
	return p;
}
void free(void* p) { (void)p; }
void* realloc(void* p, size_t n) {
	u8* q = malloc(n);
	u32 i;
	if(p)
		for(i = 0; i < n; i++)
			q[i] = ((u8*)p)[i];
	return q;
}
#ifndef REAL_LIBC
void* calloc(size_t a, size_t b) {
	u8* q = malloc(a * b);
	u32 i;
	for(i = 0; i < a * b; i++)
		q[i] = 0;
	return q;
}
#endif
void heap_reset(void) { hp = 0; }
#ifndef NO_LCD
u16 lcd_mem[320 * 240] __attribute__((aligned(32)));
void* _lcd_get_frame(void) { return lcd_mem; }
void _lcd_set_frame(void) {}
#endif
void __dcache_writeback_all(void) { sc(9005, 0, 0, 0); }
#ifndef NO_OS
u32 os_calls, os_time, os_delayed; /* os_delayed : millisecondes d'attente de delay_ms() */
void OSTimeDly(u16 t) {
	os_time += t;
	os_calls++;
}
void delay_ms(u32 ms) { os_delayed += ms; }
u32 OSTimeGet(void) { return os_time; }
/* fsys.h les définit aussi */
__attribute__((weak)) u32 OSCPUSaveSR(void) { return 0; }
__attribute__((weak)) void OSCPURestoreSR(u32 status) { (void)status; }
void OSSemPend(void* e, u16 t, u8* err) {
	(void)e;
	(void)t;
	*err = 0;
}
u8 OSSemPost(void* e) {
	(void)e;
	return 0;
}
void* OSSemCreate(u16 c) { return (void*)(long)(c + 4); }
#endif
#ifndef REAL_LIBC
void* _malloc(size_t n) { return malloc(n); }
void _free(void* p) { (void)p; }
void* _realloc(void* p, size_t n) { return realloc(p, n); }
void* _calloc(size_t a, size_t b) { return calloc(a, b); }
void* memalign(size_t align, size_t n) {
	u8* p = malloc(n + align);
	return p ? p + (-(u32)p & (align - 1)) : 0;
}
#endif
#ifndef WHOLE_LIBC
int rand(void) { return rnd() & 0x7fffffff; }
int abs(int x) { return x < 0 ? -x : x; }
long labs(long x) { return x < 0 ? -x : x; }
int errno;
int toupper(int c) { return c; }
int tolower(int c) { return c; }
#ifdef REAL_LIBC
int isdigit(int c) { return c >= 48 && c <= 57; }
int fwrite(const void* p, size_t s, size_t n, void* f) {
	(void)p;
	(void)s;
	(void)f;
	return n;
}
void* stdout;
#endif
#endif
