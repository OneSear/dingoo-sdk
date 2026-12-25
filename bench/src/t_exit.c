/* Pointeurs jamais initialisés que le SDK libère à la fermeture d'une application (partie 6.1). */
#include "bench.h"
extern bool _memsys_init(void);
extern void _memsys_cleanup(void);
extern void* _malloc(size_t);
extern void _free(void*);
extern u32 n_badfree, n_garbage, n_live;
int main(void) {
	void* p;
	_memsys_init();
	p = _malloc(100);
	_free(p);
	n_badfree = n_garbage = 0;
	_memsys_cleanup();
	out(1, "application sans memalign : ");
	outu(1, n_garbage, 0);
	out(1, " pointeurs jamais initialises transmis a free()\n");
	return 0;
}
