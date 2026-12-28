/* fscanf() : ce fichier ne se sert que de la libc. Compilé pour un PC avec « gcc -DPC lectures.c », il écrit la même chose.
 * Un signe ou un « 0x » sans chiffre derrière n'y est pas : les bibliothèques ne le traitent pas toutes de la même façon (celle
 * du SDK le laisse à lire, comme celles des BSD ; celle de Linux le passe). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef PC
static void text(const char* s) { fputs(s, stdout); }
#else
extern void text(const char* s);
#endif
static void say(const char* format, ...) {
	char s[400];
	va_list ap;
	va_start(ap, format);
	vsnprintf(s, sizeof s, format, ap);
	va_end(ap);
	text(s);
}
static FILE* file(const char* content, size_t length) {
	FILE* f = fopen("lecture.txt", "wb");
	fwrite(content, 1, length, f);
	fclose(f);
	return fopen("lecture.txt", "rb");
}
static void state(FILE* f) { say("   position %ld, feof %d\n", ftell(f), feof(f) != 0); }

static int through(FILE* f, const char* format, ...) {
	int n;
	va_list ap;
	va_start(ap, format);
	n = vfscanf(f, format, ap);
	va_end(ap);
	return n;
}

/* Un fichier de réglages, comme en ont beaucoup d'émulateurs */
static void settings(void) {
	static const char content[] = "# reglages\nvolume = 25\r\nlangue=fr\nzoom 1.5\nmasque 0xFF00\n\nnom \"Mon jeu\"\n";
	FILE* f = file(content, sizeof content - 1);
	char word[32], rest[32];
	int n, value = -1;
	float zoom = 0;
	unsigned mask = 0;
	n = fscanf(f, "# %31s", word);
	say("commentaire : %d %s\n", n, word);
	n = fscanf(f, " %31[a-z] = %d", word, &value);
	say("volume : %d %s %d\n", n, word, value);
	state(f);
	n = fscanf(f, " %31[^=\n]=%31s", word, rest);
	say("langue : %d %s %s\n", n, word, rest);
	n = through(f, "%31s%f", word, &zoom);
	say("zoom : %d %s %d\n", n, word, (int)(zoom * 100));
	n = through(f, "%31s %x", word, &mask);
	say("masque : %d %s %x\n", n, word, mask);
	state(f);
	n = fscanf(f, " nom \"%31[^\"]\"", rest);
	say("nom : %d %s\n", n, rest);
	n = fscanf(f, "%31s", word);
	say("fin : %d\n", n);
	state(f);
	fclose(f);
}

/* Ce qui arrête une lecture : le caractère refusé reste à lire */
static void stops(void) {
	static const char content[] = "12abc 34;56 -7 x 99999 + 8";
	FILE* f = file(content, sizeof content - 1);
	int n, a = -1, b = -1, c = -1;
	char s[8] = "";
	n = fscanf(f, "%d%d", &a, &b);
	say("12abc : %d %d %d, suite '%c'\n", n, a, b, fgetc(f));
	n = fscanf(f, "%2s%d", s, &a);
	say("bc : %d %s %d, suite '%c'\n", n, s, a, fgetc(f));
	n = fscanf(f, "%1d%1d %n%3d", &a, &b, &c, &n);
	say("chiffres un par un : %d %d %d\n", a, b, c);
	n = fscanf(f, " x%*d");
	say("nombre saute : %d\n", n);
	state(f);
	n = fscanf(f, " +%d", &a);
	say("dernier : %d %d\n", n, a);
	state(f);
	n = fscanf(f, "%d", &a);
	say("plus rien : %d\n", n);
	state(f);
	rewind(f);
	n = fscanf(f, "%d", &a);
	say("apres rewind() : %d %d\n", n, a);
	state(f);
	fclose(f);
}

/* Plus long que les 128 caractères lus d'avance : des blancs, un mot, un nombre à cheval sur la limite */
static void lengths(void) {
	static char content[3000], word[2000];
	int length, n, a, b;
	for(length = 100; length < 1200; length += length < 135 ? 1 : 97) {
		FILE* f;
		int at = 0, wrong = 0;
		memset(content, ' ', length);
		at = length;
		at += sprintf(content + at, "%d ", 1000000 + length);
		memset(content + at, 'm', length);
		at += length;
		at += sprintf(content + at, " %d.%d\n", length, length);
		f = file(content, at);
		n = fscanf(f, "%d", &a);
		wrong += n != 1 || a != 1000000 + length || ftell(f) != length + 7;
		n = fscanf(f, "%1999s", word);
		wrong += n != 1 || (int)strlen(word) != length || ftell(f) != 2 * length + 8;
		n = fscanf(f, "%d.%d", &a, &b);
		wrong += n != 2 || a != length || b != length;
		fclose(f);
		if(wrong)
			say("longueur %d : %d erreurs\n", length, wrong);
	}
	say("longueurs de 100 a 1200 : lues\n");
}

/* Beaucoup de nombres à la suite, et des caractères quelconques */
static void many(void) {
	static char content[20000];
	unsigned sum = 0, seed = 1;
	int i, n, count = 0, at = 0, a, c;
	FILE* f;
	for(i = 0; i < 2000; i++) {
		seed = seed * 1103515245u + 12345u;
		at += sprintf(content + at, "%d%c", (int)(seed >> 8 & 0xFFFF) - 32768, i % 10 == 9 ? '\n' : i % 3 ? ' ' : '\t');
	}
	f = file(content, at);
	while((n = fscanf(f, "%d", &a)) == 1) {
		sum = sum * 31 + a;
		count++;
	}
	say("%d nombres, somme %08x, fin %d\n", count, sum, n);
	fclose(f);
	for(i = 0; i < 3000; i++) {
		seed = seed * 1103515245u + 12345u;
		content[i] = "0123456789abcdefABCDEF. ,;:\n\t%"[(seed >> 16) % 30];
	}
	f = file(content, 3000);
	for(i = count = 0, sum = 0; !feof(f) && i < 5000; i++) {
		/* des nombres qui tiennent dans 32 bits : la valeur des autres n'est fixée nulle part */
		static const char* format[] = {"%9d", "%8x", "%9i", "%5d", "%2x", " %c", "%9u"};
		char ch = 0;
		a = 0;
		n = i % 7 == 5 ? fscanf(f, format[5], &ch) : fscanf(f, format[i % 7], &a);
		sum = sum * 31 + a + ch + n * 7 + (unsigned)ftell(f);
		count += n > 0;
		if(n < 1 && (c = fgetc(f)) != EOF)
			sum += c;
	}
	say("au hasard : %d essais, %d reussis, somme %08x\n", i, count, sum);
	fclose(f);
	remove("lecture.txt");
}

void readings(void) {
	settings();
	stops();
	lengths();
	many();
}
#ifdef PC
int main(void) {
	readings();
	return 0;
}
#endif
