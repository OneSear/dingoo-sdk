/* Durée de malloc, free et sprintf (parties 4, 5 et A.6). */
#include "bench.h"
extern void* _malloc(size_t);
extern void _free(void*);
extern int _sprintf(char*, const char*, ...);
extern bool _memsys_init(void);
extern void* malloc(size_t);
extern void free(void*);
extern void _memsys_cleanup(void);
static void* live[6000];
static char buf[128];
volatile int sink;
static void print(const char* n, u32 cycles) {
	row(n, cycles);
	out(1, n);
	out(1, " -> ");
	out(1, buf);
	out(1, "\n");
}
int main(void) {
	u32 a, i, n = 0;
	static const u32 lv[] = {0, 100, 1000, 5000};
	static const char* name[] = {"malloc + free, aucun autre bloc", "malloc + free, 100 autres blocs",
	                             "malloc + free, 1000 autres blocs", "malloc + free, 5000 autres blocs"};
	int k;
	_memsys_init();
	for(k = 0; k < 4; k++) {
		while(n < lv[k])
			live[n++] = _malloc(24 + (rnd() & 31));
		WARMRUN(a, for(i = 0; i < 64; i++) _free(_malloc(40)));
		row(name[k], a / 64);
	}
	WARMRUN(a, for(i = 0; i < 64; i++) free(malloc(40)));
	row("part du firmware simule", a / 64);
	for(i = 0; i < n; i++)
		_free(live[i]);
	WARMRUN(a, sink = _sprintf(buf, "%d", 1234));
	print("sprintf \"%d\"", a);
	WARMRUN(a, sink = _sprintf(buf, "SCORE %05d  VIES %d", 1234, 3));
	print("sprintf, ligne de score", a);
	WARMRUN(a, sink = _sprintf(buf, "%.2f", 3.14159));
	print("sprintf \"%.2f\"", a);
	return 0;
}
