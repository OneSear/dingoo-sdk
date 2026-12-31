/* Toutes les fonctions de texte et de mémoire, comparées au hasard aux mêmes fonctions écrites octet par octet (partie 3.1). */
#include "bench.h"
#include <string.h>
#include <strings.h>
#define ZONE 4096
/* D reçoit le résultat, E ce qu'il devrait être : elles sont comparées en entier, pour voir aussi les débordements */
static u8 D[ZONE] __attribute__((aligned(32))), E[ZONE] __attribute__((aligned(32))), S[ZONE] __attribute__((aligned(32)));

static int n_memcmp(const u8* a, const u8* b, u32 n) {
	for(; n; n--, a++, b++)
		if(*a != *b)
			return *a - *b;
	return 0;
}
static u32 n_strlen(const char* s) {
	u32 n = 0;
	while(s[n])
		n++;
	return n;
}
static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int n_compare(const char* a, const char* b, u32 n, bool letters) {
	for(; n; n--, a++, b++) {
		int x = (u8)*a, y = (u8)*b;
		if(letters) {
			x = lower(x);
			y = lower(y);
		}
		if(x != y || !x)
			return x - y;
	}
	return 0;
}
static char* n_find(const char* s, int c, bool last) {
	const char* found = 0;
	for(;; s++) {
		if(*s == (char)c) {
			found = s;
			if(!last)
				break;
		}
		if(!*s)
			break;
	}
	return (char*)found;
}
static u32 n_span(const char* s, const char* set, bool in) {
	u32 n = 0;
	while(s[n] && (n_find(set, s[n], false) != 0) == in)
		n++;
	return n;
}
static char* n_strstr(const char* s, const char* f) {
	u32 n = n_strlen(f);
	for(;; s++) {
		if(!n_compare(s, f, n, false))
			return (char*)s;
		if(!*s)
			return 0;
	}
}

static const char* const names[] = {"memcpy", "memmove", "memset", "memcmp", "memchr", "strlen", "strcpy", "strncpy", "strcat",
	"strncat", "strcmp", "strncmp", "stricmp", "strnicmp", "strchr", "strrchr", "strstr", "strspn", "strcspn", "strpbrk", "ffs"};
enum {MEMCPY, MEMMOVE, MEMSET, MEMCMP, MEMCHR, STRLEN, STRCPY, STRNCPY, STRCAT, STRNCAT, STRCMP, STRNCMP, STRICMP, STRNICMP,
	STRCHR, STRRCHR, STRSTR, STRSPN, STRCSPN, STRPBRK, FFS, NUMBER};
static u32 tests[NUMBER], bad[NUMBER];
static void check(u32 f, bool good) {
	tests[f]++;
	bad[f] += !good;
}
static void check_zone(u32 f, bool good) {
	const u32 *a = (const u32*)D, *b = (const u32*)E;
	u32 i, c = 0;
	for(i = 0; i < ZONE / 4; i++)
		c |= a[i] ^ b[i];
	check(f, good && c == 0);
	if(c)
		for(i = 0; i < ZONE; i++)
			E[i] = D[i];
}

static u32 size(void) { /* surtout des petites, parfois plus de 512 octets */
	u32 r = rnd();
	return (r >> 3) % ((r & 7) < 4 ? 20 : (r & 7) < 6 ? 80 : (r & 7) < 7 ? 400 : 1800);
}
static u32 place(u32 n) { /* un multiple de 4 une fois sur deux */
	u32 r = rnd();
	return (r >> 1) % (ZONE - n) & ((r & 1) ? ~3 : ~0);
}
static void text(char* s, u32 n, u32 kind) { /* n'importe quoi, peu de lettres différentes, ou des majuscules et des minuscules */
	u32 i;
	for(i = 0; i < n; i++) {
		u32 r = rnd();
		s[i] = kind == 0 ? 1 + r % 255 : kind == 1 ? 'a' + r % 3 : 'A' + (r & 1) * 32 + (r >> 8) % 2;
	}
	s[n] = 0;
}
static int sign(int v) { return (v > 0) - (v < 0); }

static void memory(void) {
	u32 n = size(), d = place(n), s = place(n), i, v = rnd(), e;
	for(i = 0; i < n; i++)
		E[d + i] = S[s + i] = rnd();
	check_zone(MEMCPY, memcpy(D + d, S + s, n) == D + d);

	s = d + (rnd() & 1 ? 1 : -1) * (rnd() % (rnd() & 1 ? 80 : 8)); /* zones qui se chevauchent */
	if(s < ZONE - n) {
		static u8 T[ZONE];
		for(i = 0; i < n; i++)
			T[i] = E[s + i];
		for(i = 0; i < n; i++)
			E[d + i] = T[i];
		check_zone(MEMMOVE, memmove(D + d, D + s, n) == D + d);
	}

	for(i = 0; i < n; i++)
		E[d + i] = v;
	check_zone(MEMSET, memset(D + d, v, n) == D + d);

	s = place(n);
	for(i = 0; i < n; i++)
		S[s + i] = D[d + i] = E[d + i] = rnd();
	if(n && (rnd() & 3))
		S[s + rnd() % n] ^= 1 << (rnd() & 7);
	check(MEMCMP, sign(memcmp(D + d, S + s, n)) == sign(n_memcmp(D + d, S + s, n)));

	if(n && (rnd() & 1))
		v = S[s + rnd() % n];
	for(e = 0; e < n && S[s + e] != (u8)v; e++);
	check(MEMCHR, memchr(S + s, v, n) == (e < n ? S + s + e : 0));
}

static void strings(u32 kind) {
	u32 n = size() % 300, m = rnd() & 3 ? n : size() % 300, l = rnd() % 5 ? rnd() % 400 : n, i, d;
	char *a = (char*)S + place(n + 1) % 2000, *b = (char*)S + 2048 + place(m + 1) % 1700, f[8];
	int c;
	text(a, n, kind);
	text(b, m, kind);
	if(rnd() & 3) { /* deux textes qui commencent pareil */
		for(i = 0; i < n && i < m; i++)
			b[i] = a[i];
		if(m && (rnd() & 1)) {
			i = rnd() % m;
			b[i] = b[i] == 32 ? 33 : b[i] ^ 32;
		}
	}
	check(STRLEN, strlen(a) == n && strlen(b) == m);
	check(STRCMP, sign(strcmp(a, b)) == sign(n_compare(a, b, -1, false)));
	check(STRNCMP, sign(strncmp(a, b, l)) == sign(n_compare(a, b, l, false)));
	check(STRICMP, sign(_stricmp(a, b)) == sign(n_compare(a, b, -1, true)));
	check(STRNICMP, sign(_strnicmp(a, b, l)) == sign(n_compare(a, b, l, true)));
	c = !(rnd() & 15) ? 0 : n && (rnd() & 3) ? a[rnd() % n] : rnd();
	check(STRCHR, strchr(a, c) == n_find(a, c, false));
	check(STRRCHR, strrchr(a, c) == n_find(a, c, true));
	i = rnd() % 6;
	text(f, i, kind);
	check(STRSPN, strspn(a, f) == n_span(a, f, true));
	check(STRCSPN, strcspn(a, f) == n_span(a, f, false));
	check(STRPBRK, strpbrk(a, f) == (a[n_span(a, f, false)] ? a + n_span(a, f, false) : 0));
	if(n > 8 && (rnd() & 1)) {
		u32 from = rnd() % (n - 6);
		for(d = 0; d < i; d++)
			f[d] = a[from + d];
	}
	check(STRSTR, strstr(a, f) == n_strstr(a, f));

	d = place(n + 1);
	for(i = 0; i <= n; i++)
		E[d + i] = a[i];
	check_zone(STRCPY, strcpy((char*)D + d, a) == (char*)D + d);
	d = place(l);
	for(i = 0; i < l; i++)
		E[d + i] = i < n ? a[i] : 0;
	check_zone(STRNCPY, strncpy((char*)D + d, a, l) == (char*)D + d);
	d = place(n + m + 1);
	for(i = 0; i <= m; i++)
		D[d + i] = E[d + i] = b[i];
	for(i = 0; i <= n; i++)
		E[d + m + i] = a[i];
	check_zone(STRCAT, strcat((char*)D + d, a) == (char*)D + d);
	D[d + m] = 0;
	for(i = 0; i < n; i++)
		D[d + m + 1 + i] = E[d + m + 1 + i] = 7;
	for(i = 0; i < n && i < l; i++)
		E[d + m + i] = a[i];
	E[d + m + i] = 0;
	check_zone(STRNCAT, strncat((char*)D + d, a, l) == (char*)D + d);
}

/* Grandes copies, et vers une zone qui commence juste avant la leur : memmove() s'en sert, et réserve les lignes par huit */
#define LARGE 49152
static void large(u32 trials) {
	static u8 a[LARGE] __attribute__((aligned(32))), b[LARGE] __attribute__((aligned(32))), e[LARGE] __attribute__((aligned(32)));
	u32 i, k, c, wrong[2] = {0, 0};
	for(i = 0; i < LARGE; i++)
		a[i] = b[i] = e[i] = rnd();
	for(k = 0; k < 2 * trials; k++) {
		u32 r = rnd(), n = r & 3 ? 8192 + (r >> 4) % 40 * 256 - 3 + (r >> 20) % 7 : 7000 + (r >> 4) % 34000;
		u32 d = 64 + rnd() % 64, s = rnd() % 128, near = r & 4 ? 1 + rnd() % 40 : r & 8 ? 1 + rnd() % 600 : 32 + rnd() % 20 * 32;
		if(r >> 31)
			d &= ~31;
		if(r >> 30 & 1)
			s &= ~3;
		if(k & 1) {
			n = d + near + n > LARGE ? LARGE - d - near : n;
			for(i = 0; i < n; i++)
				e[d + i] = e[d + near + i];
			c = memmove(b + d, b + d + near, n) != b + d;
		} else {
			for(i = 0; i < n; i++)
				e[d + i] = a[s + i];
			c = memcpy(b + d, a + s, n) != b + d;
		}
		for(i = 0; i < LARGE / 4; i++) {
			c |= ((u32*)b)[i] ^ ((u32*)e)[i];
			((u32*)b)[i] = ((u32*)e)[i];
		}
		wrong[k & 1] += c != 0;
	}
	for(k = 0; k < 2; k++) {
		out(1, k ? "memmove, plus de 7 Ko : " : "memcpy, plus de 7 Ko : ");
		outu(1, trials, 0);
		out(1, " essais, ");
		outu(1, wrong[k], 0);
		out(1, " faux\n");
	}
}

int main(void) {
	u32 k, i;
	for(i = 0; i < ZONE; i++)
		D[i] = E[i] = rnd();
	for(k = 0; k < 1500; k++) {
		memory();
		strings(k % 3);
	}
	for(k = 0; k < 2000; k++) {
		u32 v = k ? rnd() << (rnd() & 31) : 0;
		for(i = 0; i < 32 && !(v >> i & 1); i++);
		check(FFS, ffs(v) == (v ? (int)i + 1 : 0));
	}
	for(i = 0; i < NUMBER; i++) {
		out(1, names[i]);
		out(1, " : ");
		outu(1, tests[i], 0);
		out(1, " essais, ");
		outu(1, bad[i], 0);
		out(1, " faux\n");
	}
	large(200);
	return 0;
}
