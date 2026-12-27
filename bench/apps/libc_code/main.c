/* Code écrit pendant l'exécution, comme le fait un recompilateur : cacheflush() doit le rendre exécutable, en ne parcourant que
 * la zone donnée. Le simulateur garde, comme le processeur, ce que le cache d'instructions a déjà lu, et sépare le contenu du
 * cache de données de celui de la mémoire : du code mal vidé est du vieux code. */
#include "bench.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/cachectl.h>

static void ok(const char* what, long got, long wanted) {
	char s[200];
	if(got == wanted)
		sprintf(s, "%s : ok\n", what);
	else
		sprintf(s, "%s : FAUX (obtenu %ld, attendu %ld)\n", what, got, wanted);
	out(2, s);
}

typedef int (*code)(int);
/* Écrit une fonction qui ajoute n valeurs à son argument, et renvoie leur somme : n + 3 instructions */
static u32 emit(u32* at, u32 n, u32 seed) {
	u32 i, sum = 0;
	at[0] = 0x00801021; /* move v0, a0 */
	for(i = 0; i < n; i++) {
		u32 k = (seed * (i + 7)) & 0x7FF;
		at[1 + i] = 0x24420000 | k; /* addiu v0, v0, k */
		sum += k;
	}
	at[n + 1] = 0x03E00008; /* jr ra */
	at[n + 2] = 0;          /* nop */
	return sum;
}
#define ARENA (256 * 1024)

int main(int argc, char** argv) {
	u32* arena = malloc(ARENA + 64);
	u8* data = malloc(3 * 8192);
	u32 i, a, b, bad, stale, c, first, second;
	u32 where[64], length[64];
	if(!arena || !data)
		return 1;
	arena = (u32*)(((u32)arena + 31) & ~31u);

	a = emit(arena, 3, 5);
	cacheflush(arena, 6 * 4, ICACHE);
	ok("code ecrit puis cacheflush(ICACHE) : resultat", ((code)arena)(100), 100 + a);
	b = emit(arena, 3, 9);
	ok("code reecrit sans vider les caches : l'ancien code tourne encore", ((code)arena)(100), 100 + a);
	__icache_invalidate_all();
	ok("  avec __icache_invalidate_all() seule, le nouveau n'est pas encore en memoire", ((code)arena)(100), 100 + a);
	cacheflush(arena, 6 * 4, ICACHE);
	ok("  apres cacheflush(ICACHE) : nouveau code", ((code)arena)(100), 100 + b);
	a = emit(arena, 3, 11);
	_flush_cache((char*)arena, 6 * 4, BCACHE);
	ok("  apres _flush_cache(BCACHE), la fonction qu'appelle GCC", ((code)arena)(100), 100 + a);
	a = emit(arena, 3, 13);
	__icache_invalidate_range(arena, 6 * 4);
	ok("  apres __icache_invalidate_range()", ((code)arena)(100), 100 + a);

	/* Seule la zone donnée est vidée */
	first = emit(arena, 2, 3);
	second = emit(arena + 1024, 2, 4);
	cacheflush(arena, 8192, ICACHE);
	((code)arena)(0);
	((code)(arena + 1024))(0);
	a = emit(arena, 2, 5);
	b = emit(arena + 1024, 2, 6);
	cacheflush(arena, 5 * 4, ICACHE);
	ok("deux fonctions reecrites, la premiere videe : la premiere est la nouvelle", ((code)arena)(0), a);
	ok("  la seconde, a 4 Ko de la, est encore l'ancienne", ((code)(arena + 1024))(0), second);
	cacheflush(arena + 1024, 5 * 4, ICACHE);
	ok("  une fois videe a son tour", ((code)(arena + 1024))(0), b);
	(void)first;

	/* Un recompilateur : des blocs de toutes les tailles, à la suite, chacun vidé puis appelé ; puis les mêmes adresses resservent */
	for(i = bad = 0, c = 0; i < 3000; i++) {
		u32 n = rnd() % (i % 10 ? 40 : 700), *at;
		if(c + n + 3 > ARENA / 4)
			c = 0; /* le cache de traduction est plein : il repart du début */
		at = arena + c;
		a = emit(at, n, rnd());
		cacheflush(at, (n + 3) * 4, ICACHE);
		bad += (u32)((code)at)(i) != i + a;
		if(i < 64) {
			where[i] = c;
			length[i] = n;
		}
		c += n + 3 + rnd() % 3;
	}
	ok("3 000 blocs de 3 a 702 instructions, vides un par un : resultats faux", bad, 0);
	for(i = bad = stale = 0; i < 64; i++) {
		u32* at = arena + where[i];
		u32 old = ((code)at)(0);
		a = emit(at, length[i], rnd() | 1);
		stale += length[i] && (u32)((code)at)(0) == old;
		cacheflush(at, (length[i] + 3) * 4, ICACHE);
		bad += (u32)((code)at)(0) != a;
	}
	ok("64 de ces blocs reecrits sur place puis vides : resultats faux", bad, 0);
	out(2, stale ? "  (avant d'etre vides, certains donnaient encore l'ancien resultat)\n" : "  (aucun ne donnait l'ancien resultat avant)\n");

	/* Plus de 64 Ko : les fonctions du firmware, qui parcourent les caches en entier */
	for(i = 0, a = 0; i < 20; i++)
		a += emit(arena + i * 3000, 5, i + 1);
	cacheflush(arena, 20 * 3000 * 4, ICACHE);
	for(i = 0, b = 0; i < 20; i++)
		b += ((code)(arena + i * 3000))(0);
	ok("20 fonctions dans 240 Ko, un seul cacheflush()", b, a);
	cacheflush(arena, 0, BCACHE);
	cacheflush(arena, -5, BCACHE);
	ok("taille nulle ou negative : rien", 1, 1);

	/* DCACHE : ce qu'un périphérique lit tout seul en mémoire, comme le DMA, est à jour */
	memset(data, 1, 3 * 8192);
	__dcache_writeback_all();
	memset(data, 2, 100);
	sc(9007, (long)(data + 8192), (long)data, 100);
	ok("copie par le DMA d'un bloc tout juste ecrit : ancien contenu", data[8192 + 50], 1);
	cacheflush(data, 100, DCACHE);
	sc(9007, (long)(data + 16384), (long)data, 100);
	ok("  apres cacheflush(DCACHE) : nouveau contenu", data[16384 + 50], 2);
	memset(data, 3, 100);
	__dcache_writeback_range(data + 10, 20);
	sc(9007, (long)(data + 16384 + 4096), (long)data, 100);
	ok("  apres __dcache_writeback_range() sur une partie : la ligne de 32 octets qui la contient", data[16384 + 4096 + 15], 3);

	/* Durées : un bloc de recompilateur, puis ce qu'il en coûte ensuite de relire 8 Ko de données qui étaient en cache */
	{
		static const u16 size[4] = {64, 256, 1024, 4096};
		static u8 table[8192];
		char name[100];
		volatile u32 sum = 0;
		u32 k;
		for(i = 0; i < 5; i++) {
			u32 t, after;
			for(k = 0; k < 8192; k += 32)
				sum += table[k];
			emit(arena, 1021, 3);
			t = CYC();
			if(i < 4)
				cacheflush(arena, size[i], ICACHE);
			else {
				__dcache_writeback_all();
				__icache_invalidate_all();
			}
			t = CYC() - t;
			after = CYC();
			for(k = 0; k < 8192; k += 32)
				sum += table[k];
			after = CYC() - after;
			if(i < 4)
				sprintf(name, "cacheflush() de %u octets", size[i]);
			else
				sprintf(name, "__dcache_writeback_all() et __icache_invalidate_all()");
			row(name, t);
			strcat(name, ", puis relire 8 Ko de donnees");
			row(name, after);
		}
	}
	return 0;
}
