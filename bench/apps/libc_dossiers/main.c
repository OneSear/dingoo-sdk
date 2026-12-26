/* Chemins et dossiers de la bibliothèque C : "..", nom de lecteur seul, dossier courant, parcours d'un dossier.
 * Le mini-firmware vérifie à la fin que la recherche ouverte par opendir() a été fermée. */
#include "bench.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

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

int main(void) {
	static char path[256];
	struct stat st;
	struct dirent* e;
	DIR* d;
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
	ok("readdir() voit tout le dossier", files, 1);
	ok("readdir() trouve le fichier renomme", found, 1);
	ok("closedir()", closedir(d), 0);

	ok("chdir(\"a:\")", chdir("a:"), 0);
	same("getcwd()", getcwd(path, sizeof path), "a:\\");
	return 0;
}
