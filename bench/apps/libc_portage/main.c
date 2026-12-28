/* Ce que les émulateurs portés demandent en plus à la libc : fscanf() (lectures.c), mmap() et ses proches, <wchar.h>, la section
 * .jit et du code fabriqué pendant que le programme tourne (code.S). */
#include "bench.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>
#include <dingoo/cache.h>
#include <sys/mman.h>
#include <sys/stat.h>

void text(const char* s) { out(2, s); }
static void ok(const char* what, long got, long wanted) {
	char s[200];
	if(got == wanted)
		sprintf(s, "%s : ok\n", what);
	else
		sprintf(s, "%s : FAUX (obtenu %ld, attendu %ld)\n", what, got, wanted);
	text(s);
}
extern void readings(void); /* lectures.c */

/* ---- mmap() ---- */
#define PAGE 4096
static long zeros(const uint8_t* p, long n) { /* nombre d'octets différents de zéro */
	long i, wrong = 0;
	for(i = 0; i < n; i++)
		wrong += p[i] != 0;
	return wrong;
}
static void maps(void) {
	size_t before = malloc_available();
	uint8_t *p, *q;
	long i, wrong;
	int fd;
	FILE* f;

	p = mmap(NULL, 100001, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	ok("mmap() de 100 001 octets : adresse multiple de 4096", p != MAP_FAILED && (long)p % PAGE == 0, 1);
	ok("  des zeros, jusqu'a la fin de la derniere page", zeros(p, 102400), 0);
	for(i = 0; i < 102400; i++)
		p[i] = i * 7;
	q = mremap(p, 100001, 300000, MREMAP_MAYMOVE);
	for(i = wrong = 0; i < 100001; i++)
		wrong += q[i] != (uint8_t)(i * 7);
	ok("mremap() plus grand : contenu garde", q != MAP_FAILED ? wrong : -1, 0);
	ok("  la suite est a zero", zeros(q + 102400, 300000 - 102400), 0);
	ok("mremap() plus petit : a la meme place", mremap(q, 300000, 5000, 0) == q, 1);
	ok("mremap() plus grand sans MREMAP_MAYMOVE : refuse", mremap(q, 5000, 9000, 0) == MAP_FAILED && errno == ENOMEM, 1);
	ok("munmap()", munmap(q, 5000), 0);
	ok("munmap() une seconde fois : refuse", munmap(q, 5000) == -1 && errno == EINVAL, 1);

	/* un bloc deux fois trop grand, dont les bouts sont rendus pour garder une adresse multiple de 64 Ko */
	p = mmap(NULL, 0x20000, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
	q = (uint8_t*)(((long)p + 0xFFFF) & ~0xFFFFL);
	if(q > p)
		munmap(p, q - p);
	if(q + 0x10000 < p + 0x20000)
		munmap(q + 0x10000, p + 0x10000 - q);
	memset(q, 0x5A, 0x10000);
	ok("bouts rendus d'abord", mprotect(q, 0x10000, PROT_READ | PROT_EXEC) == 0 && q[0xFFFF] == 0x5A, 1);
	ok("  puis le milieu", munmap(q, 0x10000), 0);

	f = fopen("carte.bin", "wb");
	for(i = 0; i < 10000; i++)
		fputc(i * 13 >> 3, f);
	fclose(f);
	fd = open("carte.bin", O_RDONLY);
	lseek(fd, 77, SEEK_SET);
	p = mmap(NULL, 9000, PROT_READ, MAP_PRIVATE, fd, 1000);
	for(i = wrong = 0; i < 9000; i++)
		wrong += p[i] != (uint8_t)((i + 1000) * 13 >> 3);
	ok("un fichier, a partir de l'octet 1000", p != MAP_FAILED ? wrong : -1, 0);
	ok("  des zeros apres sa fin", zeros(p + 9000, 12288 - 9000), 0);
	ok("  sa position ne change pas", lseek(fd, 0, SEEK_CUR), 77);
	munmap(p, 9000);
	p = mmap(NULL, 20000, PROT_READ, MAP_SHARED, fd, 0);
	ok("plus que sa taille : des zeros a la fin", p != MAP_FAILED ? zeros(p + 10000, 10480) : -1, 0);
	munmap(p, 20000);
	ok("ecrire dans un fichier par la memoire : refuse",
		mmap(NULL, 100, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0) == MAP_FAILED && errno == EINVAL, 1);
	close(fd);
	remove("carte.bin");
	ok("longueur nulle : refusee", mmap(NULL, 0, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) == MAP_FAILED && errno == EINVAL, 1);
	ok("adresse imposee : refusee",
		mmap((void*)0x2000000, 100, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED && errno == EINVAL, 1);
	ok("trop grand : refuse",
		mmap(NULL, 0x40000000, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) == MAP_FAILED && errno == ENOMEM, 1);
	ok("toute la memoire est rendue", malloc_available(), before);
}

/* ---- <wchar.h> ---- */
static void wide(void) {
	static const wchar_t hello[] = {'b', 'o', 'n', 'j', 'o', 'u', 'r', 0}, low[] = {'a', 0x3042, 0}, high[] = {'a', 0x3043, 0};
	wchar_t s[32], *p;
	int i;
	ok("wcslen()", wcslen(hello), 7);
	ok("wcscpy() rend la destination", wcscpy(s, hello) == s && wmemcmp(s, hello, 8) == 0, 1);
	ok("wcscat()", wcslen(wcscat(s, hello)) == 14 && s[7] == 'b' && s[14] == 0, 1);
	ok("wcscmp()", wcscmp(low, low) == 0 && wcscmp(low, high) < 0 && wcscmp(high, low) > 0 && wcscmp(hello, low) > 0, 1);
	ok("wcsncmp()", wcsncmp(low, high, 1) == 0 && wcsncmp(low, high, 2) < 0 && wcsncmp(low, low, 9) == 0 && wcsncmp(low, hello, 0) == 0, 1);
	ok("wcschr()", wcschr(s, 'o') == s + 1 && wcschr(s, 'z') == NULL && wcschr(s, 0) == s + 14, 1);
	ok("wcsrchr()", wcsrchr(s, 'o') == s + 11 && wcsrchr(s, 'z') == NULL && wcsrchr(s, 0) == s + 14, 1);
	for(i = 0; i < 32; i++)
		s[i] = 9;
	wcsncpy(s, hello, 10);
	ok("wcsncpy() complete avec des zeros", s[6] == 'r' && s[7] == 0 && s[9] == 0 && s[10] == 9, 1);
	wcsncpy(s, hello, 3);
	ok("wcsncpy() coupe sans zero", s[2] == 'n' && s[3] == 'j', 1);
	p = wmemset(s, 'x', 5);
	ok("wmemset()", p == s && s[0] == 'x' && s[4] == 'x' && s[5] == 'u', 1);
	wmemcpy(s, hello, 8);
	ok("wmemmove() vers la droite, blocs qui se couvrent", wmemmove(s + 2, s, 8) == s + 2 && wcscmp(s + 2, hello) == 0 && s[0] == 'b', 1);
	ok("wmemmove() vers la gauche", wmemmove(s, s + 2, 8) == s && wcscmp(s, hello) == 0, 1);
	ok("wmemchr()", wmemchr(hello, 'j', 8) == hello + 3 && wmemchr(hello, 'j', 3) == NULL, 1);
}

/* ---- Du code fabriqué par le programme ---- */
extern uint32_t _jit_place[0x20000 / 4]; /* code.S : 128 Ko dans la section .jit */
extern char _fbss[], _end[];
static void made(void) {
	uint32_t* code = _jit_place;
	int i;
	ok("section .jit : dans .bss, donc absente du fichier", (char*)_jit_place >= _fbss && (char*)_jit_place + 0x20000 <= _end, 1);
	ok("  a zero au depart", zeros((uint8_t*)_jit_place, 0x20000), 0);
	for(i = 1; i <= 3; i++) {
		code[0] = 0x24820000 | 1000 * i; /* addiu v0, a0, 1000 * i */
		code[1] = 0x03E00008;            /* jr ra */
		code[2] = 0;
		__dcache_writeback_all();
		__icache_invalidate_all();
		ok("  code ecrit, puis appele", ((int (*)(int))code)(i), 1001 * i);
	}
}

int main(void) {
	struct stat s;
	readings();
	maps();
	wide();
	made();
	mkdir("dossier", 0777);
	ok("stat() d'un dossier", stat("dossier", &s), 0);
	ok("un dossier n'est ni un lien, ni un tube", S_ISDIR(s.st_mode) && !S_ISLNK(s.st_mode) && !S_ISFIFO(s.st_mode) && !S_ISCHR(s.st_mode) &&
		!S_ISBLK(s.st_mode) && !S_ISSOCK(s.st_mode), 1);
	ok("DT_LNK, DT_DIR et DT_REG sont differents", DT_LNK != DT_DIR && DT_LNK != DT_REG && DT_FIFO != DT_SOCK, 1);
	return 0;
}
