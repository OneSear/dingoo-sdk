/* Fonctions de texte de la bibliothèque C : classes de caractères, strtok(), sscanf(), nombres lus dans un texte, asprintf(), gets(),
 * setlocale(). Les résultats attendus viennent de la bibliothèque de Linux. */
#include "bench.h"
#include "memoire.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <locale.h>
#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#undef getc
#undef getchar

static void check(const char* what, int good) { out(2, what), out(2, good ? " : ok\n" : " : FAUX\n"); }
static u32 sum(const void* data, int size) {
	const u8* p = data;
	u32 h = 2166136261u;
	while(size--)
		h = (h ^ *p++) * 16777619u;
	return h;
}

static void classes(void) { /* les fonctions que le fichier d'en-tête met à la place des appels, puis celles de la bibliothèque */
	int (*volatile function)(int);
	u32 h, g;
	int i;
#define CLASS(f, wanted) \
	for(h = g = 2166136261u, function = f, i = -1; i < 256; i++) \
		h = (h ^ (f(i) != 0)) * 16777619u, g = (g ^ (function(i) != 0)) * 16777619u; \
	check(#f "()", h == wanted && g == wanted);
#define VALUES(f, wanted) \
	for(h = g = 2166136261u, function = f, i = 0; i < 256; i++) \
		h = (h ^ (u32)f(i)) * 16777619u, g = (g ^ (u32)function(i)) * 16777619u; \
	check(#f "()", h == wanted && g == wanted);
	CLASS(isalnum, 0x5ADB2B0D)
	CLASS(isalpha, 0xD1F5B52B)
	CLASS(iscntrl, 0x67C8CBAC)
	CLASS(isdigit, 0x5EA2AF01)
	CLASS(isgraph, 0x4FDEE2D1)
	CLASS(islower, 0xEFE819A5)
	CLASS(isprint, 0x445DBFEC)
	CLASS(ispunct, 0xDC8BDCA7)
	CLASS(isspace, 0xB45C5961)
	CLASS(isupper, 0xB7CAD4A5)
	CLASS(isxdigit, 0x0BC72A55)
	VALUES(toupper, 0xAAECC285)
	VALUES(tolower, 0x1F877305)
	for(h = i = 0; i < 256; i++)
		h += isbdigit(i) != 0, h += isodigit(i) ? 100 : 0, h += isascii(i) ? 10000 : 0, h += toascii(i) == (i & 127) ? 0 : 1;
	check("isbdigit(), isodigit(), isascii(), toascii()", h == 1280802);
}

static void reading(void) {
	static const struct {
		const char *text, *format;
		int count;
		u32 sum;
	} cases[] = {
#define CASE(text, format, count, sum) {text, format, count, sum},
#include "lectures.h"
	};
	static double places[5][4];
	long double precise = 0;
	int i, n, bad = 0;
	u32 s;
	for(i = 0; i < (int)(sizeof cases / sizeof *cases); i++) {
		memset(places, 0xAA, sizeof places);
		n = sscanf(cases[i].text, cases[i].format, places[0], places[1], places[2], places[3], places[4]);
		s = sum(places, sizeof places);
		if(n == cases[i].count && s == cases[i].sum)
			continue;
		bad++;
		out(2, "   sscanf(\""), out(2, cases[i].text), out(2, "\", \""), out(2, cases[i].format), out(2, "\") : FAUX, rend ");
		if(n < 0)
			out(2, "-");
		outu(2, n < 0 ? -n : n, 0), out(2, n == cases[i].count ? ", valeurs differentes\n" : "\n");
	}
	outu(2, i, 0), out(2, " lectures de sscanf()"), out(2, bad ? " : FAUX\n" : " : ok\n");
	check("sscanf(\"%Lf\")", sscanf("0.1", "%Lf", &precise) == 1 && precise == 0.1);
}

static void words(void) {
	char text[] = "  un, deux,,trois ;", *list[5];
	int i;
	list[0] = strtok(text, " ,");
	for(i = 1; i < 5; i++)
		list[i] = strtok(NULL, i < 3 ? " ," : ";");
	check("strtok()", !strcmp(list[0], "un") && !strcmp(list[1], "deux") && !strcmp(list[2], "trois") && list[3] == NULL && list[4] == NULL);
}

static void numbers(void) {
	char* end;
	div_t d = div(-17, 5);
	ldiv_t l = ldiv(17, -5);
	check("strtoul()", strtoul(" 4294967295x", &end, 10) == 4294967295u && *end == 'x' && strtoul("0xFf", &end, 0) == 255 && *end == 0 &&
	    strtoul("-1", 0, 10) == 4294967295u && strtoul("z", 0, 36) == 35 && strtoul("0x", &end, 16) == 0 && *end == 'x');
	errno = 0;
	check("strtoul(), trop grand", strtoul("4294967296", &end, 10) == ULONG_MAX && errno == ERANGE && *end == 0);
	errno = 0;
	check("strtol(), trop petit", strtol("-2147483649", &end, 10) == LONG_MIN && errno == ERANGE && strtol("-2147483648", 0, 10) == LONG_MIN);
	check("strtol(), rien a lire", strtol("  +x", &end, 10) == 0 && *end == ' ');
	check("atoll()", atoll(" -9000000000x") == -9000000000ll && atoll("+12") == 12);
	check("strtoll()", strtoll(" -1234567890123 x", &end, 10) == -1234567890123ll && *end == ' ' && strtoll("0x7fffffffffffffff", &end, 0) == LLONG_MAX && *end == 0
	    && strtoll("-zz", 0, 36) == -1295 && strtoll("  -", &end, 10) == 0 && *end == ' ');
	errno = 0;
	check("strtoll(), trop grand, trop petit", strtoll("9223372036854775808", &end, 10) == LLONG_MAX && errno == ERANGE && *end == 0 &&
	    strtoll("-9223372036854775809", 0, 10) == LLONG_MIN);
	errno = 0;
	check("strtoll(), le plus petit", strtoll("-9223372036854775808", 0, 10) == LLONG_MIN && errno == 0);
	check("strtoull()", strtoull("18446744073709551615", &end, 10) == ULLONG_MAX && errno == 0 && *end == 0 && strtoull("-1", 0, 10) == ULLONG_MAX && errno == 0);
	check("strtoull(), trop grand, base refusee", strtoull("18446744073709551616", 0, 10) == ULLONG_MAX && errno == ERANGE && strtoull("12", &end, 1) == 0 && errno == EINVAL && *end == '1');
	check("div(), ldiv(), labs()", d.quot == -3 && d.rem == -2 && l.quot == -3 && l.rem == 2 && labs(-7) == 7);
}

static int by_list(char** text, const char* format, ...) {
	va_list ap;
	int n;
	va_start(ap, format);
	n = vasprintf(text, format, ap);
	va_end(ap);
	return n;
}

static void allocated(void) {
	u32 before = memory();
	char *a = 0, *b = 0;
	int n = asprintf(&a, "%s-%05d", "abc", 42), m = by_list(&b, "%300d|", 7);
	void* page;
	check("asprintf()", n == 9 && !strcmp(a, "abc-00042"));
	check("vasprintf(), 301 caracteres", m == 301 && strlen(b) == 301 && !strcmp(b + 298, " 7|"));
	free(a), free(b);
	page = valloc(100);
	check("valloc()", page != 0 && ((u32)page & 4095) == 0);
	free(page);
	check("memoire rendue", memory() == before);
}

static void lines(void) {
	static char line[64];
	FILE* f = fopen("texte.txt", "w");
	int fd;
	fputs("premiere ligne\n\nfin", f);
	fclose(f);
	f = fopen("texte.txt", "r");
	check("getc()", getc(f) == 'p' && getc(f) == 'r');
	check("ferror(), rien", ferror(f) == 0);
	fclose(f);
	if(freopen("texte.txt", "r", stdin) == NULL)
		out(2, "stdin ne peut pas venir d'un fichier\n");
	else {
		check("gets()", gets(line) && !strcmp(line, "premiere ligne") && gets(line) && line[0] == 0 && getchar() == 'f' && gets(line) &&
		    !strcmp(line, "in") && gets(line) == 0);
	}
	fd = open("texte.txt", O_RDWR | O_APPEND);
	check("fcntl(F_GETFL)", fcntl(fd, F_GETFL) == (O_RDWR | O_APPEND));
	check("fcntl(F_SETFL)", fcntl(fd, F_SETFL, O_APPEND | O_NONBLOCK) == 0 && fcntl(fd, F_GETFL) == (O_RDWR | O_APPEND | O_NONBLOCK));
	errno = 0;
	check("   sans O_APPEND, choisi a l'ouverture : refuse", fcntl(fd, F_SETFL, O_NONBLOCK) == -1 && errno == EINVAL);
	errno = 0;
	check("fcntl(F_DUPFD) : refuse", fcntl(fd, F_DUPFD, 0) == -1 && errno == EINVAL);
	errno = 0;
	check("isatty() : non", isatty(fd) == 0 && errno == ENOTTY);
	close(fd);
	errno = 0;
	check("fcntl() d'un fichier ferme", fcntl(fd, F_GETFL) == -1 && errno == EBADF);
}

static void timing(void) {
	int a, b, c, d;
	float x, y;
	char name[32];
	u32 t;
#define TIME(what, code) \
	WARMRUN(t, code); \
	row(what, t);
	TIME("sscanf(), quatre entiers", sscanf("640 480 256 1", "%d %d %d %d", &a, &b, &c, &d))
	TIME("sscanf(), un nom et un nombre", sscanf("resolution = 320", "%s = %d", name, &a))
	TIME("sscanf(), une couleur en hexadecimal", sscanf("FF8040", "%x", &a))
	TIME("sscanf(), deux nombres a virgule", sscanf("1.25 -3.5", "%f %f", &x, &y))
}

int main(int argc, char** argv) {
	const char* name;
	classes();
	reading();
	words();
	numbers();
	allocated();
	lines();
	name = setlocale(LC_ALL, NULL);
	check("setlocale()", name && !strcmp(name, "C") && setlocale(LC_ALL, "") && setlocale(LC_NUMERIC, "fr_FR") == NULL);
	check("localeconv()", !strcmp(localeconv()->decimal_point, "."));
	timing();
	return 0;
}
