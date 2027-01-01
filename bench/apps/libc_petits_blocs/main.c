/* Petits blocs de malloc() : durée selon le nombre de blocs déjà pris, mémoire occupée, et essais au hasard comparés à ce qui a été
 * écrit. Le firmware parcourt la liste de tous ses blocs à chaque appel (voir src/firmware.c). */
#include "bench.h"
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define text(s) out(2, s)
static void ok(const char* what, int got, int wanted) {
	char line[160];
	if(got == wanted)
		snprintf(line, sizeof line, "%s : ok\n", what);
	else
		snprintf(line, sizeof line, "%s : FAUX, %d au lieu de %d\n", what, got, wanted);
	text(line);
}
static void measure(const char* name, u32 v) {
	char line[160];
	snprintf(line, sizeof line, "ROW|%s|%u\n", name, (unsigned)v);
	text(line);
}

#define MANY 4000
static void* block[MANY];

/* Durée moyenne d'un malloc() et d'un free(), quand « others » blocs de 24 à 55 octets sont déjà pris */
static void pairs(int others) {
	char name[80];
	int i;
	u32 c;
	for(i = 0; i < others; i++)
		block[i] = malloc(24 + (rnd() & 31));
	for(i = 0; i < 64; i++) /* chauffe */
		free(malloc(40));
	c = CYC();
	for(i = 0; i < 64; i++)
		free(malloc(40));
	c = CYC() - c;
	snprintf(name, sizeof name, "malloc() + free() de 40 octets, %d autres blocs", others);
	measure(name, c / 64);
	for(i = 0; i < others; i++)
		free(block[i]);
}

/* Ce que fait un jeu qui crée et détruit des objets : 200 objets vivants, dont un remplacé à chaque tour */
static void objects(void) {
	static const u16 size[8] = {16, 24, 32, 40, 48, 64, 96, 128};
	int i;
	u32 c;
	for(i = 0; i < 200; i++)
		block[i] = malloc(size[i & 7]);
	c = CYC();
	for(i = 0; i < 1000; i++) {
		int k = rnd() % 200;
		free(block[k]);
		block[k] = malloc(size[rnd() & 7]);
	}
	measure("1000 objets remplaces parmi 200", CYC() - c);
	for(i = 0; i < 200; i++)
		free(block[i]);
}

/* Mémoire prise au firmware par des blocs de n octets */
static void room(int n) {
	char name[80];
	size_t before = malloc_available();
	int i;
	for(i = 0; i < 2000; i++)
		block[i] = malloc(n);
	snprintf(name, sizeof name, "memoire de 2000 blocs de %d octets, par bloc", n);
	measure(name, (before - malloc_available() + 1000) / 2000);
	for(i = 0; i < 2000; i++)
		free(block[i]);
	/* Après un autre essai, rendre ces blocs peut aussi libérer ce qu'il avait laissé : il reste alors plus de mémoire qu'avant */
	ok("   tout est rendu au firmware, a 32 Ko pres", ALONE ? before - malloc_available() < 32768 : (int)(before - malloc_available()) < 32768, 1);
}

/* Appels au hasard : chaque bloc garde ce qui y a été écrit, et sa fin comme son début lui appartiennent */
#define LIVE 700
static struct {
	u8 *p, v, aligned;
	u16 n;
} live[LIVE];
static int holds(int k, int n) {
	int i;
	for(i = 0; i < n; i++)
		if(live[k].p[i] != (u8)(live[k].v + i * 7))
			return 0;
	return 1;
}
static void fill(int k, void* p, int n) {
	int i;
	live[k].p = p;
	live[k].n = n;
	live[k].v = rnd();
	for(i = 0; i < n; i++)
		live[k].p[i] = live[k].v + i * 7;
}
static void random_calls(void) {
	int i, k, lost = 0, bent = 0, dirty = 0, twice = 0;
	for(i = 0; i < 40000; i++) {
		int what = rnd() % 16, n = rnd() % (rnd() & 7 ? 300 : 3000);
		k = rnd() % LIVE;
		if(!live[k].p) {
			live[k].aligned = what == 0;
			if(what == 0) {
				u32 align = 4u << rnd() % 8;
				u8* p = memalign(align, n);
				bent += ((u32)p & (align - 1)) != 0;
				fill(k, p, n);
			} else if(what < 3) {
				u8* p = calloc(1, n);
				int j;
				for(j = 0; j < n; j++)
					dirty += p[j] != 0;
				fill(k, p, n);
			} else
				fill(k, malloc(n), n);
			bent += ((u32)live[k].p & 3) != 0;
		} else if(what < 5 && n) {
			int kept = n < live[k].n ? n : live[k].n;
			live[k].p = realloc(live[k].p, n);
			lost += !holds(k, kept);
			live[k].aligned = 1; /* peut venir du firmware */
			fill(k, live[k].p, n);
		} else {
			void* p = live[k].p;
			lost += !holds(k, live[k].n);
			free(p);
			live[k].p = 0;
			if(what > 12 && live[k].n < 128 && !live[k].aligned) { /* rendu deux fois de suite : sans effet, comme avec le firmware */
				free(p);
				twice++;
			}
		}
	}
	ok("40 000 appels au hasard : contenu des blocs", lost, 0);
	ok("   adresses alignees", bent, 0);
	ok("   calloc() donne des zeros", dirty, 0);
	ok("   blocs rendus deux fois : des centaines, sans effet", twice > 300, 1);
	for(k = lost = 0; k < LIVE; k++)
		if(live[k].p) {
			lost += !holds(k, live[k].n);
			free(live[k].p);
		}
	ok("   contenu de ceux qui restaient", lost, 0);
}

int main(void) {
	void *p, *q;
	pairs(0);
	pairs(100);
	pairs(1000);
	pairs(MANY);
	objects();
	room(8);
	room(16);
	room(40);
	room(120);
	room(250);
	random_calls();
	p = malloc(0);
	q = malloc(0);
	ok("malloc(0) : deux adresses differentes", p && q && p != q, 1);
	free(p);
	free(q);
	free(0);
	p = realloc(0, 20);
	ok("realloc(NULL, 20)", p != 0, 1);
	ok("realloc(p, 0) rend le bloc", realloc(p, 0) == 0, 1);
	ok("calloc() trop grand : NULL", calloc(0x10000, 0x10001) == 0, 1);
	ok("malloc() trop grand : NULL", malloc(100 << 20) == 0, 1);
	return 0;
}
