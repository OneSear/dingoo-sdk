/* Fichiers rangés dans l'application, ouverts par fopen("res:nom"). Le firmware est remplacé par une petite liste de
 * fichiers, et l'allocation peut échouer sur demande. */
#include "bench.h"
#define FILE_MAX 16
#include "fsys.h"
#include <dingoo/dl.h>
static const struct stored {
	const char* name;
	const char* data;
	u32 size;
} stored[] = {{"texte.txt", "Bonjour\nle monde", 16}, {"vide.txt", "", 0}, {"notes.v2.txt", "ok", 2}};
static u32 opened, reads;
int errno;
static bool wrong;
void* get_dl_handle(void) { return (void*)stored; }
void* dl_res_open(void* dl, int a, const char* name, int b) {
	u32 i;
	wrong |= dl != stored || a || b;
	for(i = 0; i < sizeof stored / sizeof stored[0]; i++)
		if(strcmp(name, stored[i].name) == 0) {
			opened++;
			return (void*)&stored[i];
		}
	return NULL;
}
int dl_res_get_size(void* r) { return ((struct stored*)r)->size; }
int dl_res_get_data(void* r, void* p, size_t size, size_t n) {
	reads++;
	wrong |= size * n != ((struct stored*)r)->size;
	memcpy(p, ((struct stored*)r)->data, size * n);
	return n;
}
int dl_res_close(void* r) {
	(void)r;
	opened--;
	return 0;
}

static u8 heap[1 << 16] __attribute__((aligned(8)));
static u32 used, blocks, fail; /* fail : numéro de l'allocation qui échouera, 0 = aucun */
void* _malloc(size_t n) {
	u8* p = heap + used;
	if(fail && --fail == 0)
		return NULL;
	used += (n + 7) & ~7;
	blocks++;
	return p;
}
void* _realloc(void* p, size_t n) {
	(void)n; /* ne sert qu'à raccourcir un nom */
	return p;
}
void _free(void* p) { blocks -= p != NULL; }

static void check(const char* name, bool ok) {
	ok &= !wrong && opened == 0;
	out(1, name);
	out(1, ok ? " : juste\n" : " : FAUX\n");
	wrong = false;
	opened = 0;
}
/* Le fichier contient-il ce texte ? */
static bool contains(const char* path, const char* text) {
	char got[32];
	u32 n = strlen(text);
	FILE* f = fopen(path, "rb");
	bool ok = f != NULL && fseek(f, 0, SEEK_END) == 0 && (u32)ftell(f) == n && fseek(f, 0, SEEK_SET) == 0 &&
	          fread(got, 1, sizeof got, f) == n && memcmp(got, text, n) == 0 && feof(f);
	if(f)
		fclose(f);
	return ok && blocks == 0;
}
int main(void) {
	static const char* const modes[] = {"w", "wb", "a", "r+", "rb+", "w+"};
	char line[32];
	FILE* f;
	u32 i;
	bool ok;
	check("lecture", contains("res:texte.txt", stored[0].data) && reads == 1);
	check("majuscules", contains("res:Texte.TXT", stored[0].data));
	check("dossiers", contains("res:data/texte.txt", stored[0].data) && contains("res:a\\b/texte.txt", stored[0].data));
	check("plusieurs points", contains("res:notes.v2.txt", "ok"));
	check("fichier vide", contains("res:vide.txt", ""));

	f = fopen("res:texte.txt", "r");
	ok = fgets(line, sizeof line, f) && strcmp(line, "Bonjour\n") == 0 && fgetc(f) == 'l' &&
	     fgets(line, sizeof line, f) && strcmp(line, "e monde") == 0 && fgets(line, sizeof line, f) == NULL;
	fseek(f, 0, SEEK_SET);
	ok &= fwrite("xxx", 1, 3, f) == 0 && fseek(f, 0, SEEK_SET) == 0 && fgetc(f) == 'B';
	fclose(f);
	check("texte ligne par ligne, puis ecriture refusee", ok && blocks == 0);

	check("fichier absent", fopen("res:absent.txt", "rb") == NULL && fopen("res:", "rb") == NULL &&
	                            fopen("res:data/", "rb") == NULL && blocks == 0);
	for(ok = true, i = 0; i < sizeof modes / sizeof modes[0]; i++)
		ok &= fopen("res:texte.txt", modes[i]) == NULL;
	check("ouverture en ecriture refusee", ok && blocks == 0);
	for(ok = true, i = 1; i <= 3; i++) {
		fail = i;
		ok &= fopen("res:texte.txt", "rb") == NULL && fail == 0;
	}
	check("memoire pleine", ok && blocks == 0);
	check("autre fichier", (f = fopen("a:\\res.txt", "rb")) != NULL && fclose(f) == 0);
	return 0;
}
