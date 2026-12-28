/* Toute la mémoire : malloc() prend d'abord celle du firmware, puis celle qui va de la fin de l'application au tas du firmware, et
 * enfin celle qui va de la fin du firmware au début de l'application. Le mini-firmware range sa mémoire comme la console (voir
 * src/firmware.c). Il vérifie à la fin que sa pile et ses huit adresses en 0x80E80000 sont toujours là.
 * libc_memoire_large est le même programme, chargé en 0x806C0000 : ces deux dernières parties n'en font plus qu'une.
 * libc_memoire_ailleurs est cette application avec un firmware inconnu, dont la pile est ailleurs : malloc() ne prend rien avant
 * l'application. */
#include "bench.h"
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern u8 _ftext[], _end[];
#define LOW  0x806C0000u
#define HEAP 0x81000000u
#define MEGA (1u << 20)

static void ok(const char* what, bool good) {
	out(2, what);
	out(2, good ? " : ok\n" : " : FAUX\n");
}
static void number(const char* what, u32 v) {
	out(2, what);
	outu(2, v, 0);
	out(2, "\n");
}
static u32* block[64];
static void write(u32 k, u32 words) {
	u32 i;
	for(i = 0; i < words; i++)
		block[k][i] = i * 0x9E3779B1u + k;
}
static bool same(u32 k, u32 words) {
	u32 i;
	for(i = 0; i < words && block[k][i] == i * 0x9E3779B1u + k; i++) {
	}
	return i == words;
}

int main(void) {
	u32 i, count, first = 0, after = 0, before = 0, wrong = 0, spare = HEAP - (u32)_end, low = (u32)_ftext - LOW;
	size_t all = malloc_available(), largest = malloc_largest();
	number("place avant l'application, en Ko : ", low >> 10);
	number("malloc_available() sans la place qui suit l'application, en Mo : ", (all - spare) >> 20);
	for(count = 0; count < 64 && (block[count] = malloc(MEGA)) != 0; count++) {
		u32 a = (u32)block[count];
		if(a > HEAP) {
			first++;
			wrong += after || before;
		} else if(a >= (u32)_end) {
			after++;
			wrong += before || a + MEGA > HEAP;
		} else {
			before++;
			wrong += a < LOW || a + MEGA > (u32)_ftext;
		}
		write(count, MEGA / 4);
	}
	ok("chaque bloc a sa place, dans l'ordre", !wrong);
	number("blocs de 1 Mo du firmware : ", first);
	number("blocs entre la fin de l'application et le tas : ", after);
	ok("autant que possible", after == (spare - 2048) / (MEGA + 32));
	number("blocs avant l'application : ", before);
	for(i = 0; i < count; i++)
		wrong += !same(i, MEGA / 4);
	ok("contenus", !wrong);
	/* des petits blocs, des textes et un fichier, quand tout est plein ou presque */
	{
		char* text = strdup("encore de la place pour ce texte");
		ok("petit bloc", text && !strcmp(text, "encore de la place pour ce texte"));
		free(text);
	}
	free(block[count - 1]);
	block[count - 1] = realloc(block[0], MEGA + 4096); /* le firmware n'a pas de place pour la copie */
	ok("realloc() d'un bloc du firmware, qui est plein", block[count - 1] && (u32)block[count - 1] < HEAP);
	if(block[count - 1]) {
		for(i = 0; i < MEGA / 4 && block[count - 1][i] == i * 0x9E3779B1u; i++) {
		}
		ok("contenu", i == MEGA / 4);
	}
	for(i = 1; i < count; i++)
		free(block[i]);
	ok("tout est rendu", malloc_available() == all && malloc_largest() == largest);
	block[0] = malloc(spare / 2);
	ok("le firmware d'abord", (u32)block[0] > HEAP);
	block[1] = malloc(14 * MEGA);
	ok("puis le reste", !block[1]);
	free(block[0]);
	block[0] = malloc(14 * MEGA);
	block[1] = malloc(spare - 8192);
	ok("presque tout ce qui suit l'application, en un seul bloc", (u8*)block[1] >= _end && (u32)block[1] < HEAP);
	for(i = 0; i < 20; i++) /* rien ne libère ces blocs : c'est au SDK de le faire quand le programme se termine */
		malloc(MEGA - 5000);
	return 0;
}
