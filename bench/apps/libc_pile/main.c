/* Pile privée : main() tourne sur une pile de la taille demandée par APP_STACK_SIZE(), et non sur celle de la tâche du
 * firmware, qui fait 64 Ko. Le petit firmware arrête l'application si elle écrit sous cette dernière. */
#include "bench.h"
#include <pthread.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dingoo/entry.h>

APP_STACK_SIZE(600 * 1024);

static void ok(const char* what, long got, long wanted) {
	char s[200];
	if(got == wanted)
		sprintf(s, "%s : ok\n", what);
	else
		sprintf(s, "%s : FAUX (obtenu %ld, attendu %ld)\n", what, got, wanted);
	out(2, s);
}
/* 4 Ko de variables locales à chaque appel */
static u32 deep(u32 depth, u32 seed) {
	volatile u8 block[4096];
	u32 i, sum = 0;
	for(i = 0; i < sizeof block; i += 64)
		block[i] = seed + i;
	if(depth)
		sum = deep(depth - 1, seed + 1);
	for(i = 0; i < sizeof block; i += 64)
		sum += block[i] == (u8)(seed + i);
	return sum;
}
static jmp_buf back;
static void jump(u32 depth) {
	volatile u8 block[4096];
	block[0] = depth;
	if(depth)
		jump(depth - 1);
	longjmp(back, 7 + block[0]);
}
static pthread_t inside;
static void* thread(void* p) {
	volatile double d = 2.5; /* un double sur la pile du thread, alignée sur 8 octets */
	char s[40];
	inside = pthread_self();
	sprintf(s, "%.2f %lld", d * (long)p, 123456789012345LL);
	return (void*)(long)(strcmp(s, "7.50 123456789012345") == 0);
}
static int ended;
static void at_end(void) {
	volatile u8 block[100000];
	block[99999] = 1;
	ended += block[99999];
	out(2, ended == 1 ? "fonction de atexit() sur la pile privee : ok\n" : "fonction de atexit() : FAUX\n");
}

/* Mémoire libre : le firmware ne la donne pas, la bibliothèque la trouve en demandant des blocs. Le petit firmware a 15 Mo
 * à donner, dont la pile privée de cette application. S'y ajoutent ce qui reste entre l'application et l'écran, puis les
 * 3 328 Ko qui précèdent l'application, puis trois zones de 656, 320 et 192 Ko dont le firmware ne se sert pas pendant ce temps. */
#include <malloc.h>
extern char _end[];
static void memory(void) {
	size_t largest = malloc_largest(), all = malloc_available(), spare = all - largest, room = 0x81000000u - (u32)_end;
	static const u32 idle[] = {656 << 10, 320 << 10, 192 << 10};
	void *a, *b, *c[4];
	int i;
	char s[120];
	sprintf(s, "malloc_largest() : %u Ko, malloc_available() : %u Ko\n", (unsigned)(largest >> 10), (unsigned)(all >> 10));
	out(2, s);
	ok("plus grand bloc libre : entre 14 et 15 Mo", largest > (14 << 20) && largest <= (15 << 20), 1);
	a = malloc(largest);
	ok("  malloc() de cette taille", a != NULL, 1);
	ok("  il ne reste alors que la place entre l'application et l'ecran", malloc_largest() <= room && malloc_largest() + 16384 > room, 1);
	b = malloc(malloc_largest());
	ok("  puis celle qui precede l'application", b != NULL && malloc_largest() <= (3328 << 10) && malloc_largest() > (3312 << 10), 1);
	c[3] = malloc(malloc_largest());
	for(i = 0; i < 3; i++) {
		ok("  puis une zone du firmware", malloc_largest() <= idle[i] + 1000 && malloc_largest() + 1024 > idle[i], 1);
		c[i] = malloc(malloc_largest());
	}
	ok("  puis presque rien", c[2] != NULL && malloc_largest() < 16384, 1);
	for(i = 0; i < 4; i++)
		free(c[i]);
	free(b);
	free(a);
	a = malloc(4 << 20);
	b = malloc(6 << 20);
	all = malloc_available() - spare;
	ok("apres 10 Mo pris en deux blocs : 4 a 5 Mo libres, plus cette place", all > (4 << 20) && all < (5 << 20), 1);
	free(a);
	all = malloc_available() - spare;
	ok("le premier rendu : 8 a 9 Mo libres, plus cette place", all > (8 << 20) && all < (9 << 20), 1);
	free(b);
	/* la bibliothèque a pu réserver entre-temps un de ses blocs de suivi derrière le second : ce trou-là reste à part */
	ok("tout est rendu : un bloc de 10 Mo au moins d'un seul tenant", malloc_largest() >= (10 << 20), 1);
}

int main(int argc, char** argv) {
	static u8 big[128 * 1024];
	volatile u8 cards[128 * 1024]; /* ce que PCSX4ALL met sur la pile pour créer une carte mémoire */
	pthread_t t;
	void* result = NULL;
	u32 i, same = 0;
	for(i = 0; i < sizeof cards; i++)
		cards[i] = i * 7;
	memcpy(big, (u8*)cards, sizeof big);
	for(i = 0; i < sizeof cards; i++)
		same += big[i] == (u8)(i * 7);
	ok("128 Ko de variables locales dans main()", same, sizeof cards);
	ok("100 appels emboites de 4 Ko chacun", deep(99, 3), 100 * 64);
	ok("longjmp() depuis 20 appels emboites", setjmp(back) ? 1 : (jump(20), 0), 1);
	pthread_create(&t, NULL, thread, (void*)3);
	pthread_join(t, &result);
	ok("un thread, avec un double et un long long passes a sprintf()", (long)result, 1);
	ok("pthread_self() distingue main(), sur sa pile privee, du thread", inside == t && pthread_self() != t, 1);
	memory();
	atexit(at_end);
	deep(50, 9);
	exit(0); /* depuis main(), sur la pile privée */
}
