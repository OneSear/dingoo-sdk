/* Chemins et dossiers de la bibliothèque C : "..", nom de lecteur seul, dossier courant, parcours d'un dossier, ce qui n'existe pas
 * et le numéro d'erreur qui le dit : un programme porté crée son dossier quand stat() ou opendir() donnent ENOENT.
 * Le mini-firmware vérifie à la fin que la recherche ouverte par opendir() a été fermée. */
#include "bench.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <dingoo/fsys.h>

static void ok(const char* what, long got, long wanted) {
	char s[160];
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

static void put(const char* name, const char* text) {
	FILE* f = fopen(name, "wb");
	fputs(text, f);
	fclose(f);
}
static const char* get(const char* name) {
	static char text[40];
	FILE* f = fopen(name, "rb");
	text[0] = 0;
	if(f) {
		text[fread(text, 1, sizeof text - 1, f)] = 0;
		fclose(f);
	}
	return f ? text : "absent";
}
static int count_files(void) {
	DIR* d = opendir(".");
	int n = 0;
	while(readdir(d))
		n++;
	closedir(d);
	return n;
}
/* Le firmware n'arrive plus à donner son nouveau nom à un fichier, une fois l'ancien mis de côté */
extern void __dcache_writeback_all(void);
extern void __icache_invalidate_all(void);
static int (*real_rename)(const char*, const char*);
static int bad_rename(const char* from, const char* to) {
	return strstr(from, ".tmp") ? -1 : real_rename(from, to);
}
static void renaming(void) {
	u32* jump = (u32*)fsys_rename;
	u32 real = *jump;
	int files;
	put("partie.dat", "ancienne");
	files = count_files();
	put("partie.tmp", "nouvelle");
	ok("rename() vers un fichier qui existe", rename("partie.tmp", "partie.dat"), 0);
	same("   il est remplace", get("partie.dat"), "nouvelle");
	same("   l'ancien nom n'existe plus", get("partie.tmp"), "absent");
	ok("   aucun autre fichier ne reste", count_files(), files);
	ok("rename() vers le meme nom", rename("partie.dat", "partie.dat"), 0);
	ok("rename() vers le meme nom en majuscules", rename("partie.dat", "PARTIE.DAT"), 0);
	same("   le fichier est toujours la", get("partie.dat"), "nouvelle");
	put("partie.tmp", "suivante");
	put("partie.dat~0", "autre");
	ok("rename() quand le nom provisoire est pris", rename("partie.tmp", "partie.dat"), 0);
	same("   le fichier est remplace", get("partie.dat"), "suivante");
	same("   celui qui avait ce nom garde son contenu", get("partie.dat~0"), "autre");
	remove("partie.dat~0");

	real_rename = (int (*)(const char*, const char*))(0x80000000 | (real & 0x03FFFFFF) << 2);
	*jump = 0x08000000 | ((u32)bad_rename >> 2 & 0x03FFFFFF);
	__dcache_writeback_all();
	__icache_invalidate_all();
	put("partie.tmp", "perdue ?");
	errno = 0;
	ok("rename() quand le firmware refuse au dernier moment", rename("partie.tmp", "partie.dat") == -1 && errno == EACCES, 1);
	same("   l'ancien fichier est toujours la", get("partie.dat"), "suivante");
	same("   le nouveau aussi", get("partie.tmp"), "perdue ?");
	*jump = real;
	__dcache_writeback_all();
	__icache_invalidate_all();
	remove("partie.tmp");
	remove("partie.dat");
}

int main(void) {
	static char path[256], long_name[700];
	struct stat st;
	struct dirent* e;
	DIR *d, *second;
	char* here;
	FILE* f;
	int files, found;

	same("realpath(\"image.png\")", realpath("image.png", path), "A:\\GAME\\image.png");
	same("realpath(\"../image.png\")", realpath("../image.png", path), "A:\\image.png");
	same("realpath(\"b:/x/y/../z/./image.png\")", realpath("b:/x/y/../z/./image.png", path), "b:\\x\\z\\image.png");
	same("realpath(\"a:\")", realpath("a:", path), "a:\\");

	f = fopen("un.txt", "wb");
	fputs("12345", f);
	fclose(f);
	ok("stat() d'un fichier", stat("un.txt", &st) == 0 && S_ISREG(st.st_mode) ? st.st_size : -1, 5);
	rename("un.txt", "deux.txt");

	d = opendir(".");
	for(files = found = 0; d && (e = readdir(d)) != NULL; files++)
		found += strcmp(e->d_name, "deux.txt") == 0;
	ok("readdir() voit tout le dossier", ALONE ? files : files > 0, 1);
	ok("readdir() trouve le fichier renomme", found, 1);
	ok("closedir()", closedir(d), 0);

	errno = 0;
	ok("stat() de ce qui n'existe pas", stat("absent", &st) == -1 && errno == ENOENT, 1);
	errno = 0;
	d = opendir("absent");
	ok("opendir() de ce qui n'existe pas : NULL", d == NULL && errno == ENOENT, 1);
	if(d)
		closedir(d);
	errno = 0;
	d = opendir("deux.txt");
	ok("opendir() d'un fichier : NULL", d == NULL && errno == ENOTDIR, 1);
	if(d)
		closedir(d);
	errno = 0;
	ok("chdir() vers ce qui n'existe pas", chdir("absent") == -1 && errno == ENOENT, 1);
	errno = 0;
	ok("chdir() vers un fichier", chdir("deux.txt") == -1 && errno == ENOTDIR, 1);
	ok("mkdir()", mkdir("sauvegardes", 0755), 0);
	ok("   stat() y voit un dossier", stat("sauvegardes", &st) == 0 && S_ISDIR(st.st_mode), 1);
	errno = 0;
	ok("mkdir() d'un dossier qui existe", mkdir("sauvegardes", 0755) == -1 && errno == EEXIST, 1);
	d = opendir("sauvegardes");
	ok("opendir() d'un dossier vide", d != NULL, 1);
	ok("   readdir() n'y trouve rien", d && readdir(d) == NULL, 1);
	second = opendir(".");
	ok("   un autre dossier ouvert en meme temps", second && readdir(second) != NULL, 1);
	if(d)
		closedir(d);
	if(second)
		closedir(second);
	/* Le firmware couperait ces chemins à 260 caractères : remove() effacerait un autre fichier */
	memset(long_name, 'n', 600);
	errno = 0;
	ok("stat() d'un chemin de 600 caracteres : refuse", stat(long_name, &st) == -1 && errno == ENAMETOOLONG, 1);
	errno = 0;
	ok("chdir() vers un chemin de 600 caracteres : refuse", chdir(long_name) == -1 && errno == ENAMETOOLONG, 1);
	errno = 0;
	ok("mkdir() d'un chemin de 600 caracteres : refuse", mkdir(long_name, 0755) == -1 && errno == ENAMETOOLONG, 1);
	long_name[300] = 0;
	errno = 0;
	ok("remove() d'un chemin de 300 caracteres : refuse", remove(long_name) == -1 && errno == ENAMETOOLONG, 1);
	errno = 0;
	ok("remove() de ce qui n'existe pas", remove("absent") != 0 && errno == ENOENT, 1);
	errno = 0;
	ok("rename() de ce qui n'existe pas", rename("absent", "autre") != 0 && errno == ENOENT, 1);

	renaming();

	here = realpath("/x", NULL);
	same("realpath(\"/x\", NULL) donne un bloc de malloc()", here, "/x");
	free(here);
	same("getcwd()", getcwd(path, sizeof path), "A:\\GAME");
	errno = 0;
	ok("getcwd() sans la place du dernier octet", getcwd(path, 7) == NULL && errno == ERANGE, 1);
	same("getcwd() avec la place juste", getcwd(path, 8), "A:\\GAME");
	ok("chdir(\"..\")", chdir(".."), 0);
	same("   getcwd()", getcwd(path, sizeof path), "A:\\");
	ok("chdir(\"..\") depuis la racine de A: : l'autre lecteur", chdir(".."), 0);
	same("   getcwd()", getcwd(path, sizeof path), "b:\\");
	ok("chdir(\"a:\")", chdir("a:"), 0);
	same("getcwd()", getcwd(path, sizeof path), "a:\\");
	here = getcwd(NULL, 0);
	same("getcwd(NULL, 0) donne un bloc de malloc()", here ? here : "NULL", "a:\\");
	free(here);
	return 0;
}
