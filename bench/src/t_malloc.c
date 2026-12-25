/* malloc.c : appels au hasard, puis contrôle du contenu, de l'alignement et de ce qui est rendu au firmware
 * (partie 6). */
#include "bench.h"
extern bool _memsys_init(void);
extern void _memsys_cleanup(void);
extern void* _malloc(size_t);
extern void* _realloc(void*, size_t);
extern void _free(void*);
extern void* calloc(size_t, size_t);
extern void* memalign(size_t, size_t);
extern u32 n_live, n_badfree, n_garbage, n_overflow;
#define BLOCKS 60
static struct {
	u8 *p, v;
	u32 n;
} block[BLOCKS];
static void line(const char* s, u32 n) {
	out(1, s);
	outu(1, n, 0);
	out(1, "\n");
}
/* Seul l'ancien SDK renvoie des adresses proches de 0 */
static bool valid(const void* p) { return (u32)p > 0x400000; }
/* Le bloc contient-il encore les n premiers octets écrits par fill() ? */
static bool same(int k, u32 n) {
	u32 i;
	for(i = 0; i < n; i++)
		if(block[k].p[i] != (u8)(block[k].v + i))
			return false;
	return true;
}
static void fill(int k, u8* p, u32 n) {
	u32 i;
	block[k].p = p;
	block[k].n = n;
	block[k].v = rnd();
	for(i = 0; i < n; i++)
		p[i] = block[k].v + i;
}
int main(void) {
	u32 i, k, n, align, wrong = 0, moved = 0, base;
	u8* p;
	_memsys_init();
	base = n_live;
	for(i = 0; i < 3500; i++) {
		k = rnd() % BLOCKS;
		n = rnd() % 700;
		if(block[k].p && rnd() & 1) {
			wrong += !same(k, block[k].n);
			_free(block[k].p);
			block[k].p = 0;
		} else if(block[k].p && n) {
			p = _realloc(block[k].p, n);
			block[k].p = p;
			wrong += !same(k, n < block[k].n ? n : block[k].n);
			fill(k, p, n);
		} else if(!block[k].p) {
			align = 1 << rnd() % 13;
			p = rnd() & 1 ? memalign(align, n) : (align = 4, _malloc(n));
			if(!valid(p) || (u32)p & (align - 1)) {
				moved++;
				continue;
			}
			fill(k, p, n);
		}
	}
	for(k = 0; k < BLOCKS; k++)
		_free(block[k].p);
	line("contenus perdus : ", wrong);
	line("adresses fausses ou mal alignees : ", moved);
	line("ecritures apres la fin d'un bloc : ", n_overflow);
	line("blocs encore occupes, avec les tables internes : ", n_live - base);
	line("adresses jamais allouees et rendues : ", n_badfree);
	p = calloc(100, 7);
	for(i = 0; i < 700 && !p[i]; i++) {
	}
	out(1, i == 700 ? "calloc : bloc vide\n" : "calloc : bloc non vide\n");
	_free(p);
	n_badfree = 0;
	_memsys_cleanup();
	line("fermeture, adresses jamais allouees : ", n_badfree);
	line("fermeture, blocs encore occupes : ", n_live);
	return 0;
}
