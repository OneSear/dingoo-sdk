/* malloc.c quand le firmware n'a plus de mémoire : blocs pris dans ce que reçoit malloc_add(). Appels au hasard comparés à ce qui a
 * été écrit, table des blocs pleine, blocs du firmware agrandis (partie 3.20). */
#include "bench.h"
#include <malloc.h>
#undef malloc
#undef realloc
#undef free
extern bool _memsys_init(void);
extern void _memsys_cleanup(void);
void* _lcd_get_frame(void) { return (void*)0x400000; } /* pas l'écran de l'A320 : la mémoire qui suit l'application reste à part */
u32 OSCPUSaveSR(void) { return 0; }
void OSCPURestoreSR(u32 status) { (void)status; }

/* ---- Le firmware : des blocs à la suite, sans jamais reprendre la place, tant qu'il lui reste « room » octets ---- */
static u8 heap[1 << 20] __attribute__((aligned(32)));
static struct {
	u8* p;
	u32 n;
} live[2048];
static u32 used, lives, n_live, unknown, room, asked;
void* malloc(size_t n) {
	asked++;
	if(n + 16 > room || lives == 2048 || used + n + 16 > sizeof heap)
		return 0;
	live[lives].p = heap + used;
	live[lives++].n = n;
	used += (n + 16 + 3) & ~3u;
	n_live++;
	return live[lives - 1].p;
}
void free(void* p) {
	u32 i;
	for(i = 0; i < lives && live[i].p != p; i++) {
	}
	if(!p)
		return;
	if(i == lives) {
		unknown++;
		return;
	}
	live[i].p = 0;
	n_live--;
}
void* realloc(void* p, size_t n) {
	u8* q = malloc(n);
	u32 i, k;
	if(!q)
		return 0;
	for(i = 0; live[i].p != p; i++) {
	}
	for(k = 0; k < n && k < live[i].n; k++)
		q[k] = ((u8*)p)[k];
	free(p);
	return q;
}

static void say(const char* what, bool good) {
	out(1, what);
	out(1, good ? " : ok\n" : " : FAUX\n");
}
static void line(const char* what, u32 n) {
	out(1, what);
	outu(1, n, 0);
	out(1, "\n");
}

/* Deux morceaux de mémoire, entre lesquels rien ne doit être écrit */
#define ONE (1536u << 10)
#define TWO (700u << 10)
#define GAP 4096u
static u8 memory[ONE + GAP + TWO] __attribute__((aligned(32)));
static bool inside(const void* p, u32 n) {
	u32 at = (const u8*)p - memory;
	return (at < ONE && at + n <= ONE) || (at >= ONE + GAP && at + n <= sizeof memory);
}

#define MOST 1200
static struct {
	u8* p;
	u32 n;
	u8 v;
} block[MOST];
/* Dans un grand bloc, seuls le début et la fin comptent : ce sont eux qu'un autre bloc écraserait */
#define ENDS 1500u
static u32 next(u32 i, u32 n) { return n > 2 * ENDS && i == ENDS ? n - ENDS : i; }
/* Écrit aussi les 16 octets qui suivent le bloc : ils sont perdus, mais ne font de mal à personne */
static void fill(u32 k, void* p, u32 n) {
	u32 i;
	block[k].p = p;
	block[k].n = n;
	block[k].v = rnd();
	for(i = 0; i < n + 16; i = next(i + 1, n))
		block[k].p[i] = block[k].v + i;
}
static bool same(u32 k, const u8* p, u32 n) {
	u32 i;
	for(i = 0; i < n; i = next(i + 1, block[k].n))
		if(p[i] != (u8)(block[k].v + i))
			return false;
	return true;
}

/* Blocs au hasard, plus grands que ceux des petites réserves : contenu, adresse et alignement */
static void at_random(void) {
	u32 i, k, n, wrong = 0, outside = 0, full = 0, kept = 0, moved = 0;
	void* p;
	for(i = 0; i < 12000; i++) {
		k = rnd() % 60;
		n = 253 + rnd() % (rnd() % 4 ? 4000 : 400000);
		if(!block[k].p) {
			p = rnd() % 8 ? _malloc(n) : memalign(64u << rnd() % 7, n);
			if(!p) {
				full++;
				continue;
			}
			outside += !inside(p, n) || (u32)p % 32;
			fill(k, p, n);
		} else if(rnd() % 2) {
			wrong += !same(k, block[k].p, block[k].n);
			_free(block[k].p);
			if(rnd() % 8 == 0)
				_free(block[k].p); /* une fois de trop : sans effet */
			block[k].p = 0;
		} else {
			p = _realloc(block[k].p, n);
			if(!p) {
				full++;
				wrong += !same(k, block[k].p, block[k].n);
				continue;
			}
			if(p == block[k].p)
				kept++;
			else
				moved++;
			wrong += !same(k, p, n < block[k].n ? n : block[k].n);
			outside += !inside(p, n) || (u32)p % 32;
			fill(k, p, n);
		}
	}
	for(k = 0; k < 60; k++) {
		wrong += block[k].p && !same(k, block[k].p, block[k].n);
		_free(block[k].p);
		block[k].p = 0;
	}
	line("au hasard, contenus perdus : ", wrong);
	line("au hasard, blocs mal places : ", outside);
	say("au hasard, memoire parfois pleine, blocs agrandis sur place et deplaces", full && kept && moved);
}

/* Plus de blocs que la table n'en décrit : malloc() finit par refuser, sans rien perdre */
static void many(void) {
	u32 k, n = 0, wrong = 0;
	void* p;
	while(n < MOST && (p = _malloc(1000)) != 0)
		fill(n++, p, 1000);
	say("table pleine : malloc() refuse, apres au moins 200 blocs", n >= 200 && n < 300);
	for(k = 0; k < n; k++)
		wrong += !same(k, block[k].p, 1000);
	for(k = 0; k < n; k += 2)
		_free(block[k].p);
	for(k = 0; k < n; k += 2) { /* les trous resservent */
		p = _malloc(1000);
		wrong += !p;
		if(p)
			fill(k, p, 1000);
	}
	for(k = 0; k < n; k++) {
		wrong += !same(k, block[k].p, 1000);
		_free(block[k].p);
		block[k].p = 0;
	}
	line("table pleine, contenus perdus : ", wrong);
}

/* Petits blocs : leurs réserves viennent aussi de cette mémoire */
static void small(void) {
	static u8* p[6000];
	u32 i, k, wrong = 0, outside = 0;
	for(i = 0; i < 6000; i++) {
		p[i] = _malloc(40);
		if(!p[i]) {
			wrong++;
			break;
		}
		outside += !inside(p[i], 40);
		for(k = 0; k < 40; k++)
			p[i][k] = i + k;
	}
	for(i = 0; i < 6000 && p[i]; i++) {
		for(k = 0; k < 40 && p[i][k] == (u8)(i + k); k++) {
		}
		wrong += k != 40;
		_free(p[i]);
	}
	line("6000 petits blocs, contenus perdus : ", wrong);
	line("6000 petits blocs, mal places : ", outside);
}

int main(void) {
	u32 i, k, n, whole, all;
	u8* p;
	void* q;
	room = 64 << 10;
	_memsys_init();
	for(i = 0; i < sizeof memory; i++)
		memory[i] = 0x5A;

	p = _malloc(1000);
	say("le firmware d'abord", p >= heap && p < heap + sizeof heap);
	room = 0;
	say("firmware plein, aucune autre memoire connue : NULL", !_malloc(1000) && !malloc_largest() && !malloc_available());
	say("bloc garde quand realloc() echoue", !_realloc(p, 2000));

	say("trop petite : refusee", !malloc_add(memory, 2048) && !malloc_add(memory, 0) && !malloc_add(memory + 1, (size_t)-1));
	say("premier morceau, en deux fois", malloc_add(memory, ONE / 2) && malloc_add(memory + ONE / 2, ONE / 2));
	whole = malloc_largest();
	say("les deux moities n'en font qu'une", whole >= ONE - 2048 - 32 && whole <= ONE);
	say("deja donnee : refusee", !malloc_add(memory, ONE) && !malloc_add(memory + 4096, 4096) && !malloc_add(memory + ONE - 32, 64));
	say("second morceau, a une adresse quelconque", malloc_add(memory + ONE + GAP + 5, TWO - 5));
	all = malloc_available();
	say("malloc_available() compte les deux", all > whole + TWO - 4096 && all < whole + TWO);

	/* un bloc du firmware qui grandit alors que celui-ci est plein */
	for(i = 0; i < 1000; i++)
		p[i] = i * 7;
	n = n_live;
	q = _realloc(p, 300000);
	for(i = 0; q && i < 1000 && ((u8*)q)[i] == (u8)(i * 7); i++) {
	}
	say("bloc du firmware agrandi ailleurs, puis rendu au firmware", q && i == 1000 && inside(q, 300000) && n_live == n - 1);
	p = _realloc(q, 500000);
	say("agrandi sur place", p == q);
	q = _realloc(p, 400);
	say("reduit sur place, le reste est rendu", q == p && malloc_available() > all - 1024);
	_free(q);
	say("tout est rendu", malloc_largest() == whole && malloc_available() == all);

	p = _malloc(whole);
	say("le plus grand bloc annonce existe", p && inside(p, whole));
	say("un octet de plus que ce qui reste : NULL", !_malloc(TWO));
	_free(p);
	say("tailles impossibles : NULL", !_malloc((size_t)-1) && !_malloc((size_t)-40) && !_malloc(0x80000000u) && !_malloc(1u << 30));
	at_random();
	say("tout est rendu", malloc_largest() == whole && malloc_available() == all);
	many();
	say("tout est rendu", malloc_largest() == whole && malloc_available() == all);
	small();
	for(i = 0; i < 100; i++) /* adresses quelconques : sans effet */
		_free(memory + 4096 + 32 * i + (i & 1));
	for(i = k = 0; i < GAP - 32; i++)
		k += memory[ONE + i] != 0x5A;
	line("octets ecrits entre les deux morceaux : ", k);
	room = 64 << 10;
	p = _malloc(1000);
	say("le firmware de nouveau, des qu'il a de la place", p >= heap && p < heap + sizeof heap);
	_free(p);
	_memsys_cleanup();
	line("fermeture, blocs du firmware encore pris : ", n_live);
	room = 0;
	say("fermeture : la memoire donnee est oubliee", !_malloc(1000) && malloc_add(memory, ONE));
	return 0;
}
