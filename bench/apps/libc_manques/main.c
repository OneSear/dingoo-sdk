/* Ce qui manquait pour compiler des émulateurs : strcasecmp() et strncasecmp() en vraies fonctions, fstat(), fsync(), dup(),
 * access(), fseeko(), ftello(), ctime_r(), round() et roundf(), puis les fonctions de libgcc que GCC 12 appelle (octets
 * inversés, bits de signe, entiers de 64 bits sans signe convertis en nombres flottants) et celles que GCC 4.1.2 appelle
 * (__sync). Chacune est comparée à un modèle simple.
 * La cible libc_manques_gcc12 du banc compile ces fichiers avec GCC 12 et les lie aux mêmes bibliothèques : ce que le
 * compilateur appelle de lui-même est alors essayé aussi. */
#include "bench.h"
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dingoo/ucos2.h>

/* <stdbool.h> ne définit plus ces noms : un programme peut leur donner son propre sens. */
typedef int bool_t;
enum { FALSE, TRUE };

typedef unsigned long long u64;
typedef long long s64;

/* En attendant sa déclaration dans <time.h> */
extern char* ctime_r(const time_t* timer, char* buf);
/* main2.c : ce que GCC 12 appelle de lui-même */
extern void compiler_calls(void);

void ok(const char* what, long got, long wanted) {
	char s[200];
	if(got == wanted)
		sprintf(s, "%s : ok\n", what);
	else
		sprintf(s, "%s : FAUX (obtenu %ld, attendu %ld)\n", what, got, wanted);
	out(2, s);
}
static void same(const char* what, const char* got, const char* wanted) {
	char s[240];
	if(strcmp(got, wanted) == 0)
		sprintf(s, "%s : ok\n", what);
	else
		sprintf(s, "%s : FAUX (obtenu \"%s\", attendu \"%s\")\n", what, got, wanted);
	out(2, s);
}
/* Valeur que le compilateur ne peut pas deviner */
u64 hidden(u64 v) {
	volatile u64 x = v;
	return x;
}
u64 rnd64(void) {
	u64 high = rnd();
	return high << 32 | rnd();
}

/* ---- Textes ---- */

/* Modèle : seules les lettres sans accent ont deux casses */
static int model_compare(const char* a, const char* b, size_t n) {
	for(; n; n--, a++, b++) {
		int x = (unsigned char)*a, y = (unsigned char)*b;
		if(x >= 'A' && x <= 'Z')
			x += 'a' - 'A';
		if(y >= 'A' && y <= 'Z')
			y += 'a' - 'A';
		if(x != y)
			return x - y;
		if(!x)
			break;
	}
	return 0;
}
static int sign(int v) { return (v > 0) - (v < 0); }
static void texts(void) {
	/* De vraies fonctions : leur adresse sert d'appel */
	int (*whole)(const char*, const char*) = strcasecmp;
	int (*start)(const char*, const char*, size_t) = strncasecmp;
	static const char letters[] = "aAbBzZ@[`{ 19\xE9\xC9";
	char a[12], b[12];
	int i, k, bad = 0;
	ok("strcasecmp(\"Dingoo.SMC\", \"dINGOO.smc\")", whole("Dingoo.SMC", "dINGOO.smc"), 0);
	ok("strcasecmp(\"abc\", \"ABD\") est negatif", whole("abc", "ABD") < 0, 1);
	ok("strcasecmp(\"ABCD\", \"abc\") est positif", whole("ABCD", "abc") > 0, 1);
	ok("strncasecmp(\"ROM.SMC\", \"rom.bin\", 4)", start("ROM.SMC", "rom.bin", 4), 0);
	ok("strncasecmp(\"ROM.SMC\", \"rom.bin\", 5) est positif", start("ROM.SMC", "rom.bin", 5) > 0, 1);
	ok("strncasecmp() : la premiere difference decide", start("B1", "a2", 2) > 0, 1);
	ok("strncasecmp() ne compare aucun caractere", start("a", "b", 0), 0);
	for(i = 0; i < 6000; i++) {
		size_t n = rnd() % 13;
		for(k = 0; k < 11; k++) {
			a[k] = rnd() % 8 ? letters[rnd() % (sizeof letters - 1)] : 0;
			b[k] = rnd() % 5 ? (char)(a[k] ^ (rnd() & 0x20)) : letters[rnd() % (sizeof letters - 1)];
		}
		a[11] = b[11] = 0;
		bad += sign(whole(a, b)) != sign(model_compare(a, b, 100)) || sign(start(a, b, n)) != sign(model_compare(a, b, n));
	}
	ok("strcasecmp() et strncasecmp() sur 6000 textes au hasard", bad, 0);
}

/* ---- Fichiers ---- */

/* dup() : deux descripteurs pour un fichier, ici à sa position 5 */
static void twice(int fd) {
	char text[4] = "";
	int second = dup(fd), third;
	FILE* f;
	ok("dup() : un autre descripteur", second >= 0 && second != fd, 1);
	ok("   la meme position", read(second, text, 1) == 1 && read(fd, text + 1, 1) == 1 ? !strcmp(text, "56") : -1, 1);
	ok("   close() du second", close(second), 0);
	ok("   le premier sert encore", lseek(fd, 5, SEEK_SET), 5);
	errno = 0;
	ok("   plus le second", read(second, text, 1) == -1 && errno == EBADF, 1);

	second = dup(fd);
	f = fdopen(second, "r");
	ok("fdopen() du second", f ? fgetc(f) : -1, '5');
	ok("   fclose() ne ferme que lui", fclose(f) == 0 && lseek(second, 0, SEEK_CUR) == -1 && lseek(fd, 0, SEEK_CUR) == 6, 1);

	/* le premier fermé avant les autres, avec un octet qui n'est pas encore écrit */
	third = open("h.bin", O_RDWR | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR);
	second = dup(third);
	write(third, "a", 1);
	close(third);
	third = dup(second);
	write(second, "b", 1);
	ok("dup(), puis close() du premier", close(second) == 0 && write(third, "c", 1) == 1 && lseek(third, 0, SEEK_SET) == 0, 1);
	memset(text, 0, sizeof text);
	ok("   tout est ecrit", read(third, text, 3) == 3 && !strcmp(text, "abc"), 1);
	ok("   close() du dernier", close(third), 0);
	errno = 0;
	ok("   le fichier est ferme", close(third) == -1 && errno == EBADF && close(second) == -1, 1);
	f = fopen("h.bin", "rb");
	ok("   sa taille", f && fread(text, 1, 4, f) == 3, 1);
	fclose(f);
	remove("h.bin");
	lseek(fd, 5, SEEK_SET);
}
static void files(void) {
	struct stat st;
	char text[16];
	off_t where;
	FILE* f;
	int fd = open("g.bin", O_WRONLY | O_CREAT, S_IRUSR | S_IWUSR);

	/* Un second fichier, qui reste jusqu'à la fin : stat() ne cherche ainsi jamais dans un dossier vide */
	close(fd);
	fd = open("f.bin", O_RDWR | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR);
	ok("droits : S_IRWXU, S_IRWXG et S_IRWXO reunissent les neuf autres", (S_IRUSR | S_IWUSR | S_IXUSR) == S_IRWXU &&
	    (S_IRGRP | S_IWGRP | S_IXGRP) == S_IRWXG && (S_IROTH | S_IWOTH | S_IXOTH) == S_IRWXO &&
	    (S_IRWXU | S_IRWXG | S_IRWXO) == 0777, 1);
	write(fd, "0123456789", 10);
	ok("fstat() : taille d'un fichier en cours d'ecriture", fstat(fd, &st) == 0 && S_ISREG(st.st_mode) ? st.st_size : -1, 10);
	ok("fstat() laisse la position a la fin", lseek(fd, 0, SEEK_CUR), 10);
	lseek(fd, 4, SEEK_SET);
	ok("fstat() au milieu du fichier", fstat(fd, &st) == 0 ? st.st_size : -1, 10);
	ok("fstat() laisse la position au milieu", read(fd, text, 1) == 1 ? text[0] : -1, '4');
	ok("fsync()", fsync(fd), 0);
	twice(fd);
	ok("le fichier sert encore ensuite", read(fd, text, 1) == 1 ? text[0] : -1, '5');
	close(fd);
	errno = 0;
	ok("fstat() d'un fichier ferme", fstat(fd, &st) == -1 && errno == EBADF, 1);
	errno = 0;
	ok("fsync() d'un fichier ferme", fsync(fd) == -1 && errno == EBADF, 1);
	errno = 0;
	ok("dup() d'un fichier ferme", dup(fd) == -1 && errno == EBADF, 1);

	fd = open("f.bin", O_RDONLY);
	f = fdopen(fd, "rb");
	fread(text, 1, sizeof text, f);
	ok("fstat() apres la fin du fichier", fstat(fd, &st) == 0 ? st.st_size : -1, 10);
	ok("fstat() garde ce que dit feof()", feof(f) != 0, 1);
	rewind(f);
	fstat(fd, &st);
	ok("fstat() au debut : feof() dit toujours non", feof(f), 0);
	ok("fseeko(SEEK_END)", fseeko(f, (off_t)-3, SEEK_END), 0);
	where = ftello(f);
	ok("ftello()", where, 7);
	ok("fseeko() : caractere suivant", fgetc(f), '7');
	ok("fseeko(SEEK_SET)", fseeko(f, (off_t)2, SEEK_SET) == 0 ? fgetc(f) : -1, '2');
	fclose(f);

	ok("access(F_OK) d'un fichier", access("f.bin", F_OK), 0);
	ok("access(R_OK | W_OK | X_OK) d'un fichier", access("f.bin", R_OK | W_OK | X_OK), 0);
	ok("access() d'un lecteur", access("a:\\", X_OK), 0);
	errno = 0;
	ok("access() d'un fichier absent", access("absent.bin", F_OK) == -1 && errno == ENOENT, 1);
	errno = 0;
	ok("access() avec un mode inconnu", access("f.bin", 8) == -1 && errno == EINVAL, 1);
	remove("f.bin");
	ok("access() d'un fichier supprime", access("f.bin", F_OK), -1);
}

/* ---- Dates ---- */

static void dates(void) {
	static const struct {
		long t;
		const char* text;
	} known[] = {{0, "Thu Jan  1 00:00:00 1970\n"}, {951782399, "Mon Feb 28 23:59:59 2000\n"},
	    {951782400, "Tue Feb 29 00:00:00 2000\n"}, {1230768000, "Thu Jan  1 00:00:00 2009\n"},
	    {2147483647, "Tue Jan 19 03:14:07 2038\n"}, {-1, "Wed Dec 31 23:59:59 1969\n"},
	    {-2147483647 - 1, "Fri Dec 13 20:45:52 1901\n"}};
	char text[32], name[64];
	struct tm before, *shared;
	time_t t;
	int i, bad = 0;
	for(i = 0; i < (int)(sizeof known / sizeof known[0]); i++) {
		t = known[i].t;
		sprintf(name, "ctime_r(%ld)", known[i].t);
		same(name, ctime_r(&t, text), known[i].text);
	}
	t = 86400;
	shared = localtime(&t);
	before = *shared;
	for(i = 0; i < 3000; i++) {
		memset(text, '#', sizeof text);
		t = (time_t)rnd();
		bad += ctime_r(&t, text) != text || text[26] != '#' || memcmp(&before, shared, sizeof before) != 0;
		bad += strcmp(text, ctime(&t)) != 0;
		t = 86400;
		localtime(&t);
	}
	ok("ctime_r() : 3000 dates comme ctime(), 26 octets ecrits, memoire de localtime() intacte", bad, 0);
}

/* ---- Arrondis ---- */

typedef union {
	double d;
	u64 u;
} double_bits;
typedef union {
	float f;
	u32 u;
} float_bits;

/* La définition de la norme C : l'entier le plus proche, le plus loin de zéro si x est au milieu, avec le signe de x.
 * floor(), fabs() et les soustractions sont exactes ici. */
static double model_round(double x) {
	double a = fabs(x), whole = floor(a);
	if(a - whole >= 0.5)
		whole += 1;
	return copysign(whole, x);
}
/* La même, avec les nombres double : ils contiennent sans erreur |x| + 0,5 */
static float model_roundf(float x) { return (float)copysign(floor(fabs((double)x) + 0.5), (double)x); }

static u32 rounded, bad_rounded;
static void check_round(u64 bits) {
	double_bits x, got, wanted;
	x.u = bits;
	got.d = round(x.d);
	wanted.d = model_round(x.d);
	rounded++;
	if(isnan(x.d) ? !isnan(got.d) : got.u != wanted.u) {
		char s[160];
		if(!bad_rounded++) {
			sprintf(s, "round(%.17g) : FAUX (obtenu %.17g, attendu %.17g)\n", x.d, got.d, wanted.d);
			out(2, s);
		}
	}
}
static void check_roundf(u32 bits) {
	float_bits x, got, wanted;
	x.u = bits;
	got.f = roundf(x.f);
	wanted.f = model_roundf(x.f);
	rounded++;
	if(isnan(x.f) ? !isnan(got.f) : got.u != wanted.u) {
		char s[160];
		if(!bad_rounded++) {
			sprintf(s, "roundf(%.9g) : FAUX (obtenu %.9g, attendu %.9g)\n", x.f, got.f, wanted.f);
			out(2, s);
		}
	}
}
/* Un nombre, ses deux voisins et leurs opposés */
static void around(u64 bits) {
	int i;
	for(i = -1; i <= 1; i++) {
		check_round(bits + i);
		check_round((bits + i) ^ 0x8000000000000000ull);
	}
}
static void aroundf(u32 bits) {
	int i;
	for(i = -1; i <= 1; i++) {
		check_roundf(bits + i);
		check_roundf((bits + i) ^ 0x80000000u);
	}
}
static void rounding(void) {
	static const double special[] = {0.0, 0.25, 0.49999999999999994, 0.5, 0.75, 1.0, 1.5, 2.5, 4503599627370495.5,
	    4503599627370496.0, 9007199254740991.0, 9007199254740992.0, 1e300, 4.9406564584124654e-324, 2.2250738585072014e-308};
	static const float specialf[] = {0.0f, 0.25f, 0.49999997f, 0.5f, 0.75f, 1.0f, 1.5f, 2.5f, 8388607.5f, 8388608.0f, 16777215.0f,
	    16777216.0f, 1e30f, 1.4e-45f, 1.17549435e-38f};
	char s[100];
	double_bits d;
	float_bits f;
	int e, i;

	ok("round(2.5)", (long)round(2.5), 3);
	ok("round(-2.5)", (long)round(-2.5), -3);
	ok("round(0.49999999999999994)", (long)round(0.49999999999999994), 0);
	ok("roundf(-0.5f)", (long)roundf(-0.5f), -1);
	ok("roundf(8388607.5f)", (long)roundf(8388607.5f), 8388608);

	/* double : pour chaque exposant, des entiers et des milieux au hasard, le premier et le dernier, et leurs voisins */
	for(e = 0; e < 64; e++) {
		u64 exponent = (u64)(1023 + e) << 52, unit = e < 52 ? 1ull << (52 - e) : 1, mask = (1ull << 52) - unit;
		for(i = 0; i < 40; i++) {
			u64 whole = i == 0 ? 0 : i == 1 ? mask : rnd64() & mask;
			around(exponent | whole);
			if(e < 52)
				around(exponent | whole | unit >> 1);
		}
	}
	for(i = 0; i < (int)(sizeof special / sizeof special[0]); i++) {
		d.d = special[i];
		around(d.u);
	}
	around(0x7FEFFFFFFFFFFFFFull); /* le plus grand, puis l'infini et un NaN */
	for(i = 0; i < 4000; i++)
		check_round(rnd64());
	sprintf(s, "round() : %u nombres, dont tous les cas de milieu par exposant", rounded);
	ok(s, bad_rounded, 0);

	/* float : tous les milieux jusqu'à 4096, puis comme ci-dessus */
	rounded = bad_rounded = 0;
	for(i = 0; i < 4096; i++) {
		f.f = (float)i + 0.5f;
		aroundf(f.u);
	}
	for(e = 0; e < 40; e++) {
		u32 exponent = (u32)(127 + e) << 23, unit = e < 23 ? 1u << (23 - e) : 1, mask = (1u << 23) - unit;
		for(i = 0; i < 200; i++) {
			u32 whole = i == 0 ? 0 : i == 1 ? mask : rnd() & mask;
			aroundf(exponent | whole);
			if(e < 23)
				aroundf(exponent | whole | unit >> 1);
		}
	}
	for(i = 0; i < (int)(sizeof specialf / sizeof specialf[0]); i++) {
		f.f = specialf[i];
		aroundf(f.u);
	}
	aroundf(0x7F7FFFFFu);
	for(i = 0; i < 4000; i++)
		check_roundf(rnd());
	sprintf(s, "roundf() : %u nombres, dont tous les milieux jusqu'a 4096", rounded);
	ok(s, bad_rounded, 0);
}

/* ---- libgcc ---- */

/* Appelées par leur nom : GCC 4.1.2 ne les appelle jamais de lui-même */
extern u32 __bswapsi2(u32);
extern u64 __bswapdi2(u64);
extern int __clrsbsi2(int);
extern int __clrsbdi2(s64);
extern double __floatundidf(u64);
extern float __floatundisf(u64);

/* Modèles. Les octets passent par la mémoire : le compilateur ne peut pas y reconnaître une de ses fonctions. */
u64 model_swap(u64 x, int bytes) {
	volatile u8 b[8];
	u64 r = 0;
	int i;
	for(i = 0; i < bytes; i++)
		b[i] = (u8)(x >> (8 * i));
	for(i = 0; i < bytes; i++)
		r = r << 8 | b[i];
	return r;
}
int model_sign_bits(s64 x, int bits) {
	volatile int n = 0;
	int i;
	for(i = bits - 2; i >= 0 && ((x >> i) & 1) == ((x >> (bits - 1)) & 1); i--)
		n++;
	return n;
}
/* x arrondi sur un nombre de bits donné, au plus proche, au pair s'il est au milieu : les bits du nombre flottant, dont
 * l'exposant commence au bit donné et vaut bias pour 1 */
u64 model_float(u64 x, int bits, int exponent_bit, int bias) {
	int n = 0; /* nombre de bits de x */
	u64 m;
	if(!x)
		return 0;
	while(n < 64 && (x >> n) != 0)
		n++;
	if(n > bits) {
		u64 unit = 1ull << (n - bits), rest = x % unit;
		m = x / unit;
		if(rest * 2 > unit || (rest * 2 == unit && (m & 1)))
			m++;
		if(m >> bits) {
			m >>= 1;
			n++;
		}
	} else
		m = x << (bits - n);
	return ((u64)(bias + n - 1) << exponent_bit) | (m & ((1ull << (bits - 1)) - 1));
}

static void helpers(void) {
	double_bits d;
	float_bits f;
	char s[120];
	int i, k, bad[6] = {0, 0, 0, 0, 0, 0}, count = 0;

	ok("__bswapsi2(0x12345678)", __bswapsi2(0x12345678) == 0x78563412, 1);
	ok("__bswapdi2(0x0123456789ABCDEF)", __bswapdi2(0x0123456789ABCDEFull) == 0xEFCDAB8967452301ull, 1);
	ok("__clrsbsi2(0), (-1), (1), (0x80000000)", __clrsbsi2(0) * 1000000 + __clrsbsi2(-1) * 10000 + __clrsbsi2(1) * 100 +
	    __clrsbsi2((int)0x80000000), 31313000);
	ok("__clrsbdi2(0), (-1), (1 << 32)", __clrsbdi2(0) * 10000 + __clrsbdi2(-1) * 100 + __clrsbdi2(1ll << 32), 636330);
	d.d = __floatundidf(0xFFFFFFFFFFFFFFFFull);
	ok("__floatundidf(2^64 - 1) donne 2^64", d.u == 0x43F0000000000000ull, 1);
	f.f = __floatundisf(0xFFFFFFFFFFFFFFFFull);
	ok("__floatundisf(2^64 - 1) donne 2^64", f.u, 0x5F800000);
	f.f = __floatundisf(0x8000008000000000ull);
	ok("__floatundisf() : au milieu, vers le nombre pair", f.u, 0x5F000000);
	f.f = __floatundisf(0x8000008000000001ull);
	ok("__floatundisf() : juste apres le milieu", f.u, 0x5F000001);

	/* Toutes les longueurs de 1 à 64 bits. Pour chacune : des nombres au hasard, puis des milieux entre deux nombres
	 * flottants, pour float et pour double, avec leurs voisins */
	for(i = 0; i < 64; i++)
		for(k = 0; k < 120; k++) {
			u64 x = rnd64() >> i;
			int n = 64 - i, kind = k % 6, cut = kind < 3 ? 24 : 53;
			if(k >= 60 && n > cut) {
				x = (x >> (n - cut) << (n - cut)) | 1ull << (n - cut - 1); /* milieu */
				x += kind % 3 - 1;
			}
			x = hidden(x);
			count++;
			bad[0] += __bswapsi2((u32)x) != (u32)model_swap((u32)x, 4);
			bad[1] += __bswapdi2(x) != model_swap(x, 8);
			bad[2] += __clrsbsi2((int)x) != model_sign_bits((int)x, 32) || __clrsbsi2(~(int)x) != model_sign_bits(~(int)x, 32);
			bad[3] += __clrsbdi2((s64)x) != model_sign_bits((s64)x, 64) || __clrsbdi2(~(s64)x) != model_sign_bits(~(s64)x, 64);
			d.d = __floatundidf(x);
			bad[4] += d.u != model_float(x, 53, 52, 1023);
			f.f = __floatundisf(x);
			bad[5] += f.u != (u32)model_float(x, 24, 23, 127);
		}
	sprintf(s, "__bswapsi2(), __bswapdi2(), __clrsbsi2(), __clrsbdi2(), __floatundidf(), __floatundisf() sur %d nombres", count);
	ok(s, bad[0] * 100000 + bad[1] * 10000 + bad[2] * 1000 + bad[3] * 100 + bad[4] * 10 + bad[5], 0);
}

/* ---- __sync ---- */

/* Les fonctions de libgcc, sous un autre nom : les compilateurs connaissent le leur */
#define SYNC(name) sync_##name(int*, int) __asm__("__sync_" #name "_4")
extern int SYNC(fetch_and_add), SYNC(fetch_and_sub), SYNC(fetch_and_or), SYNC(fetch_and_and), SYNC(fetch_and_xor);
extern int SYNC(add_and_fetch), SYNC(sub_and_fetch), SYNC(or_and_fetch), SYNC(and_and_fetch), SYNC(xor_and_fetch);
extern int SYNC(lock_test_and_set);
extern int sync_bool_compare_and_swap(int*, int, int) __asm__("__sync_bool_compare_and_swap_4");
extern int sync_val_compare_and_swap(int*, int, int) __asm__("__sync_val_compare_and_swap_4");

static void atomics(void) {
	static const struct {
		const char* name;
		int (*fetch_first)(int*, int);
		int (*fetch_last)(int*, int);
	} table[5] = {{"add", sync_fetch_and_add, sync_add_and_fetch}, {"sub", sync_fetch_and_sub, sync_sub_and_fetch},
	    {"or", sync_fetch_and_or, sync_or_and_fetch}, {"and", sync_fetch_and_and, sync_and_and_fetch},
	    {"xor", sync_fetch_and_xor, sync_xor_and_fetch}};
	char s[100];
	int i, k, v, bad;
	for(i = 0; i < 5; i++) {
		for(k = bad = 0; k < 200; k++) {
			int a = (int)rnd(), b = (int)rnd(), wanted = i == 0 ? (int)((u32)a + b) : i == 1 ? (int)((u32)a - b) : i == 2 ? a | b :
			    i == 3 ? a & b : a ^ b;
			v = a;
			bad += table[i].fetch_first(&v, b) != a || v != wanted;
			v = a;
			bad += table[i].fetch_last(&v, b) != wanted || v != wanted;
		}
		sprintf(s, "__sync_fetch_and_%s_4() rend l'ancienne valeur, __sync_%s_and_fetch_4() la nouvelle", table[i].name,
		    table[i].name);
		ok(s, bad, 0);
	}
	v = 5;
	ok("__sync_bool_compare_and_swap_4() : valeur attendue", sync_bool_compare_and_swap(&v, 5, 9) == 1 && v == 9, 1);
	ok("__sync_bool_compare_and_swap_4() : autre valeur", sync_bool_compare_and_swap(&v, 5, 7) == 0 && v == 9, 1);
	ok("__sync_val_compare_and_swap_4() : valeur attendue", sync_val_compare_and_swap(&v, 9, 4) == 9 && v == 4, 1);
	ok("__sync_val_compare_and_swap_4() : autre valeur", sync_val_compare_and_swap(&v, 9, 6) == 4 && v == 4, 1);
	ok("__sync_lock_test_and_set_4()", sync_lock_test_and_set(&v, 1) == 4 && v == 1, 1);
	/* Ce que le compilateur fait de ses fonctions intégrées : des appels avec GCC 4.1.2, des instructions avec GCC 12 */
	v = (int)hidden(10);
	ok("__sync_fetch_and_add()", __sync_fetch_and_add(&v, 5) == 10 && v == 15, 1);
	ok("__sync_fetch_and_sub()", __sync_fetch_and_sub(&v, 7) == 15 && v == 8, 1);
	ok("__sync_add_and_fetch()", __sync_add_and_fetch(&v, 2) == 10 && v == 10, 1);
	ok("__sync_bool_compare_and_swap()", __sync_bool_compare_and_swap(&v, 10, 3) && v == 3, 1);
	/* Le mini-firmware refuse d'attendre si les interruptions sont restées coupées */
	OSTimeDly(1);
	out(2, "les interruptions sont retablies : ok\n");
}

int main(void) {
	texts();
	files();
	dates();
	rounding();
	helpers();
	atomics();
	compiler_calls();
	return 0;
}
