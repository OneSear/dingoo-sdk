/* Toute la mémoire : malloc() prend d'abord celle du firmware, puis celle qui va de la fin de l'application au tas du firmware,
 * puis celle qui va de la fin du firmware au début de l'application, et enfin trois zones que le firmware garde pour ses livres, sa
 * musique et ses vidéos. Le mini-firmware range sa mémoire comme la console (voir src/firmware.c). Il vérifie à la fin que sa pile
 * et ses huit adresses en 0x80E80000 sont toujours là, et que les trois zones sont de nouveau à zéro.
 * libc_memoire_large est le même programme, chargé en 0x806C0000 : la deuxième partie et la troisième n'en font plus qu'une.
 * libc_memoire_ailleurs est cette application avec un firmware inconnu, dont la pile est ailleurs : malloc() ne prend rien avant
 * l'application. libc_memoire_livre l'est avec un firmware dont le lecteur de livres a déjà servi : il garde sa zone. */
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
static u32 *block[64], words[64], count;
static bool take(u32 size) {
	u32 i, *p = count < 64 ? malloc(size) : 0;
	if(!p)
		return false;
	for(i = 0; i < size / 4; i++)
		p[i] = i * 0x9E3779B1u + count;
	block[count] = p;
	words[count++] = size / 4;
	return true;
}
static bool same(u32 k) {
	u32 i;
	for(i = 0; i < words[k] && block[k][i] == i * 0x9E3779B1u + k; i++) {
	}
	return i == words[k];
}

int main(void) {
	static const u32 sizes[] = {640 << 10, 310 << 10, 185 << 10};
	u32 i, k, first = 0, after = 0, before = 0, last = 0, wrong = 0, spare = HEAP - (u32)_end, low = (u32)_ftext - LOW;
	size_t all, largest;
	k = CYC(); /* c'est là que le SDK cherche les trois zones, une seule fois : il les lit en entier */
	all = malloc_available();
	number("ROW|premier malloc_available()|", CYC() - k);
	k = CYC();
	largest = malloc_largest();
	number("ROW|puis malloc_largest()|", CYC() - k);
	number("place avant l'application, en Ko : ", low >> 10);
	number("malloc_available() sans la place qui suit l'application, en Mo : ", (all - spare) >> 20);
	while(take(MEGA)) {
		u32 a = (u32)block[count - 1];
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
	}
	ok("chaque bloc a sa place, dans l'ordre", !wrong);
	number("blocs de 1 Mo du firmware : ", first);
	number("blocs entre la fin de l'application et le tas : ", after);
	ok("autant que possible", after == (spare - 2048) / (MEGA + 32));
	number("blocs avant l'application : ", before);
	k = count;
	for(i = 0; i < 3; i++) /* ils finissent d'abord les restes des autres parties */
		while(take(sizes[i]))
			last += (u32)block[count - 1] < LOW;
	number("blocs de 640, 310 et 185 Ko dans les variables du firmware : ", last);
	for(i = 0; i < count; i++)
		wrong += !same(i);
	ok("contenus", !wrong);
	/* des petits blocs, des textes et un fichier, quand tout est plein ou presque */
	{
		char* text = strdup("encore de la place pour ce texte");
		ok("petit bloc", text && !strcmp(text, "encore de la place pour ce texte"));
		free(text);
	}
	while(count > k)
		free(block[--count]);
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
