/* Fichiers : suites d'opérations au hasard comparées à un modèle, puis appels au firmware et durée des lectures
 * par petits morceaux (partie 4). */
#include "bench.h"
#define FILE_MAX 40000
#include "fsys.h"
#define TEXT 4000
static u8 want[FILE_MAX], buf[9000], mem[FILE_MAX];
static u32 pos, size;
static bool eof;
static u32 below(u32 n) { return n ? rnd() % n : 0; }
/* Une opération au hasard, avec les mêmes effets sur le modèle. Renvoie false si les résultats diffèrent. */
static bool step(FILE* f, u32 limit) {
	static char own[1024];
	u32 s = 1 + below(8), n = below(rnd() & 1 ? 40 : 1000), i, r;
	switch(below(14)) {
	case 0:
	case 1:
	case 2:
		for(i = 0; i < s * n + 8; i++)
			buf[i] = 0x55;
		r = s * n > size - pos ? (size - pos) / s : n;
		if(fread(buf, s, n, f) != r)
			return false;
		for(i = 0; i < r * s; i++)
			if(buf[i] != want[pos + i])
				return false;
		for(i = s * n; i < s * n + 8; i++)
			if(buf[i] != 0x55)
				return false;
		pos += r * s;
		eof |= r < n;
		if(r < n) { /* la position n'est pas définie après un élément incomplet */
			if(feof(f) == 0)
				return false;
			pos = below(size + 1);
			eof = false;
			return fseek(f, pos, SEEK_SET) == 0;
		}
		return true;
	case 3:
	case 4:
		eof |= pos >= size;
		return fgetc(f) == (pos < size ? want[pos++] : EOF);
	case 5:
	case 6: {
		char* got = fgets((char*)buf, n = 1 + below(60), f);
		for(i = 0; i < n - 1; i++) {
			eof |= pos >= size;
			if(pos >= size)
				break;
			if(got == NULL || buf[i] != want[pos])
				return false;
			if(want[pos++] == '\n') {
				i++;
				break;
			}
		}
		return n > 1 && i == 0 ? got == NULL : got == (char*)buf && buf[i] == 0;
	}
	case 7:
		eof = false;
		pos = below(size + 1);
		return fseek(f, pos, SEEK_SET) == 0;
	case 8:
		eof = false;
		i = pos;
		pos = below(size + 1);
		return fseek(f, (long)pos - (long)i, SEEK_CUR) == 0;
	case 9:
		eof = false;
		pos = below(size + 1);
		return fseek(f, (long)pos - (long)size, SEEK_END) == 0;
	case 10:
	case 11:
		if(n > (limit - pos) / s)
			n = (limit - pos) / s;
		for(i = 0; i < s * n; i++)
			want[pos + i] = buf[i] = below(8) ? rnd() : '\n';
		pos += s * n;
		if(pos > size)
			size = pos;
		return fwrite(buf, s, n, f) == n;
	case 12:
		setbuf(f, rnd() & 1 ? NULL : own);
		return true;
	default:
		clearerr(f);
		eof = false;
		return fflush(f) == 0;
	}
}
static void test(const char* name, FILE* f, u8* data, u32 limit) {
	u32 i, bad = 0;
	pos = 0;
	eof = false;
	for(i = 0; i < 6000; i++) {
		bool ok = step(f, limit);
		if(!ok || (u32)ftell(f) != pos || !feof(f) != !eof) {
			bad++; /* repart d'un état connu */
			fseek(f, 0, SEEK_SET);
			clearerr(f);
			pos = 0;
			eof = false;
		}
	}
	fclose(f);
	out(1, name);
	outu(1, bad, 0);
	out(1, " erreurs sur 6000 operations, contenu ");
	out(1, memcmp(data, want, size) ? "faux\n" : "juste\n");
}
static void fill(u8* data, u32 n) {
	u32 i;
	size = file_size = n;
	for(i = 0; i < n; i++)
		want[i] = data[i] = i % 40 == 39 ? '\n' : 'a' + rnd() % 26;
}
#define READ(name, code)                    \
	do {                                    \
		FILE* f = fopen("/texte.txt", "r");  \
		u32 c, a;                           \
		file_calls = 0;                     \
		COLDRUN(c, code);                   \
		a = file_calls;                     \
		fclose(f);                          \
		row(name ", 4000 octets", c);       \
		out(1, name " : ");                 \
		outu(1, a, 0);                      \
		out(1, " appels au firmware\n");    \
	} while(0)
int main(void) {
	u32 n = 0;
	static u8 all[TEXT];
	fill(file, 3000);
	test("fichier            : ", fopen("/texte.txt", "r+"), file, 12000);
	fill(mem, 3000);
	test("fichier en memoire : ", fmemopen(mem, 3000, "rw"), mem, 3000);
	fill(file, TEXT);
	READ("fgetc", while(fgetc(f) != EOF) n++);
	READ("fgets", while(fgets((char*)buf, 80, f)) n++);
	READ("fread de 2 octets", while(fread(buf, 2, 1, f)) n++);
	READ("fread de 4000 octets", n += fread(all, 1, TEXT, f));
	out(1, n == 4000 + 100 + 2000 + 4000 && !memcmp(all, want, TEXT) ? "lectures justes\n" : "lectures fausses\n");
	return 0;
}
