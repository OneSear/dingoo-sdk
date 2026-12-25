/* Textes produits par sprintf(), un par ligne. Le même programme, compilé avec -DHOST pour l'ordinateur, donne ceux de la
 * bibliothèque C de Linux : ils doivent être identiques.
 * Deux exceptions, absentes d'ici : le SDK écrit -0.0 sans signe, et %.0f y arrondit 0.5 à 1, pas au chiffre pair. */
#ifdef HOST
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint32_t u32;
#define _sprintf sprintf
static void out(int fd, const char* s) {
	(void)fd;
	fputs(s, stdout);
}
static void renew(void) {}
#else
#include "bench.h"
#include <string.h>
extern int _sprintf(char*, const char*, ...);
extern int snprintf(char*, size_t, const char*, ...);
extern bool _memsys_init(void);
extern void heap_reset(void);
/* L'ancien sprintf() réserve de la mémoire, que le simulateur ne sait pas récupérer */
static void renew(void) {
	static u32 calls;
	if(calls++ % 64 == 0) {
		heap_reset();
		_memsys_init();
	}
}
#endif
static char format[64], text[512], line[1024];
static const char* flags[] = {"", "-", "0", "+", " ", "#", "-+", "0+", "-0"};
static const char* widths[] = {"", "1", "6", "13"};
#define COUNT(t) (sizeof(t) / sizeof(*t))

static void show(int length) {
	_sprintf(line, "%s [%s] %d\n", format + 1, text, length);
	out(1, line);
	renew();
}
/* %<flag><largeur><précision><suite>, dans format */
static void build(u32 k, const char** precisions, u32 n, const char* end) {
	strcpy(format, "%");
	strcat(format, flags[k % COUNT(flags)]);
	k /= COUNT(flags);
	strcat(format, widths[k % COUNT(widths)]);
	k /= COUNT(widths);
	strcat(format, precisions[k % n]);
	strcat(format, end);
}

int main(void) {
	static const char* int_precisions[] = {"", ".0", ".3", ".9"};
	static const char* precisions[] = {"", ".0", ".1", ".2", ".3", ".6", ".9"};
	static const char* ints[] = {"d", "i", "u", "x", "X", "o"};
	static const char* longs[] = {"lld", "llu", "llx"};
	static const char* shorts[] = {"hd", "hhd", "hu", "hhx"};
	static const char* strings[] = {"", "a", "Dingoo A320"};
	static const int values[] = {0, 1, -1, 42, -300, 1234567, 2147483647, -2147483647 - 1};
	static const long long big[] = {0, -1, 1234567890123LL, -9223372036854775807LL - 1};
	static const double reals[] = {0,     0.1,     0.51,    1.49, 2.6,        0.05, 2.675,         3.14159, 99.995, -1.005,
	                               -1e-9, -7 / 3., 1234.56, 1e-5, 123456.789, 1e9,  4294967295.75, 1e15,    1e18,   -99.96};
	u32 k, i, j;
	renew();
	for(k = 0; k < COUNT(flags) * COUNT(widths) * COUNT(int_precisions); k++) {
		for(i = 0; i < COUNT(ints); i++)
			for(j = 0; j < COUNT(values); j++) {
				build(k, int_precisions, COUNT(int_precisions), ints[i]);
				show(_sprintf(text, format, values[j]));
			}
		for(i = 0; i < COUNT(shorts); i++)
			for(j = 0; j < COUNT(values); j++) {
				build(k, int_precisions, COUNT(int_precisions), shorts[i]);
				show(_sprintf(text, format, values[j]));
			}
		for(i = 0; i < COUNT(longs); i++)
			for(j = 0; j < COUNT(big); j++) {
				build(k, int_precisions, COUNT(int_precisions), longs[i]);
				show(_sprintf(text, format, big[j]));
			}
		for(j = 0; j < COUNT(strings); j++) {
			build(k, int_precisions, COUNT(int_precisions), "s");
			show(_sprintf(text, format, strings[j]));
		}
	}
	for(k = 0; k < COUNT(flags) * COUNT(widths) * COUNT(precisions); k++)
		for(j = 0; j < COUNT(reals); j++) {
			build(k, precisions, COUNT(precisions), "f");
			show(_sprintf(text, format, reals[j]));
		}
	/* Plusieurs valeurs, largeur donnée à part, texte coupé */
	strcpy(format, "% suite");
	show(_sprintf(text, "SCORE %06d  VIES %d  %3d%% %c%5c|%-5c|", 1234, 3, 42, 'x', 'y', 'z'));
	show(_sprintf(text, "%*d|%-*d|%.*f|%*s|", 7, 12, 5, 34, 3, 1.23456, -9, "ab"));
	for(i = 0; i < 12; i++)
		show(snprintf(text, i + 1, "%s-%d", "abc", 12345));
	return 0;
}
