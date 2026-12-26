/* Autre version de stubs.c, plus sévère : chaque bloc alloué est rempli de 0xAA, suivi de 8 octets à ne pas modifier,
 * et chaque free() est vérifié.
 * Simule aussi l'horloge et la sortie audio du firmware. */
#include "bench.h"
static u8 heap[4 << 20] __attribute__((aligned(32)));
static u32 hp = 8;
static struct {
	u8* p;
	u32 n;
} live[4096];
static u32 nl;
u32 n_live, n_badfree, n_garbage, n_overflow;
void* last_bad;
void* malloc(size_t n) {
	u8* p = heap + hp;
	u32 i;
	hp += (n + 15) & ~7u;
	if(hp > sizeof heap || nl >= 4096) {
		out(2, "heap exhausted\n");
		sc(4001, 77, 0, 0);
	}
	for(i = 0; i < n + 8; i++)
		p[i] = 0xAA;
	live[nl].p = p;
	live[nl++].n = n;
	n_live++;
	return p;
}
void free(void* p) {
	u32 i, k;
	if(!p)
		return;
	for(i = 0; i < nl; i++)
		if(live[i].p == p) {
			for(k = 0; k < 8 && live[i].p[live[i].n + k] == 0xAA; k++) {
			}
			n_overflow += k < 8;
			live[i].p = 0;
			n_live--;
			return;
		}
	n_badfree++;
	last_bad = p;
	if((u32)p == 0xAAAAAAAAu)
		n_garbage++;
}
void* realloc(void* p, size_t n) {
	u8* q = malloc(n);
	u32 i;
	if(p)
		for(i = 0; i < n; i++)
			q[i] = ((u8*)p)[i];
	free(p);
	return q;
}
void __dcache_writeback_all(void) { sc(9005, 0, 0, 0); }
u32 ticks;
u32 OSTimeGet(void) { return ticks; }
void OSTimeDly(u16 t) { ticks += t; }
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
u32 OSCPUSaveSR(void) { return 0; }
void OSCPURestoreSR(u32 status) { (void)status; }
u8 OSTaskCreate(void* a, void* b, void* c, u8 d) {
	(void)a;
	(void)b;
	(void)c;
	(void)d;
	return 0;
}
u32 wo_opens, wo_rate, wo_vol;
void* waveout_open(u32* a) {
	wo_opens++;
	wo_rate = a[0];
	return (void*)4;
}
int waveout_close(void* i) {
	(void)i;
	return 0;
}
int waveout_set_volume(u32 v) {
	wo_vol = v;
	return 0;
}
int atexit(void* f) {
	(void)f;
	return 0;
}
int abs(int x) { return x < 0 ? -x : x; }
int errno;
int rand(void) { return 4; }
int toupper(int c) { return c; }
int tolower(int c) { return c; }
