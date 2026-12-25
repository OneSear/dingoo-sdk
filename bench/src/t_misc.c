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
int main(void) {
	u32 a, b, i, n = 0;
	static const u32 lv[] = {0, 100, 1000, 5000};
	int k;
	_memsys_init();
	for(k = 0; k < 4; k++) {
		while(n < lv[k])
			live[n++] = _malloc(24 + (rnd() & 31));
		WARMRUN(a, for(i = 0; i < 64; i++) _free(_malloc(40)));
		WARMRUN(b, for(i = 0; i < 64; i++) free(malloc(40)));
		out(2, "malloc+free SDK, ");
		outu(2, lv[k], 0);
		out(2, " blocs vivants : ");
		outu(2, a / 64, 0);
		out(2, " cycles (firmware simule : ");
		outu(2, b / 64, 0);
		out(2, ")\n");
	}
	for(i = 0; i < n; i++)
		_free(live[i]);
	WARMRUN(a, sink = _sprintf(buf, "%d", 1234));
	out(2, "sprintf \"%d\" : ");
	outu(2, a, 0);
	out(2, " cycles -> ");
	out(2, buf);
	WARMRUN(a, sink = _sprintf(buf, "SCORE %05d  VIES %d", 1234, 3));
	out(2, "\nsprintf HUD : ");
	outu(2, a, 0);
	out(2, " cycles -> ");
	out(2, buf);
	WARMRUN(a, sink = _sprintf(buf, "%.2f", 3.14159));
	out(2, "\nsprintf \"%.2f\" : ");
	outu(2, a, 0);
	out(2, " cycles -> ");
	out(2, buf);
	out(2, "\n");
	return 0;
}
