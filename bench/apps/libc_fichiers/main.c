/* Fichiers de la bibliothèque C : modes de open(), petites écritures regroupées, fichiers en mémoire, et plus de huit fichiers
 * ouverts à la fois. Tous les fichiers sont créés par le programme. */
#include "bench.h"
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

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

static void put(const char* name, const char* content) {
	FILE* f = fopen(name, "wb");
	fwrite(content, 1, strlen(content), f);
	fclose(f);
}
static const char* get(const char* name) {
	static char text[64];
	FILE* f = fopen(name, "rb");
	if(!f)
		return "(absent)";
	text[fread(text, 1, sizeof text - 1, f)] = 0;
	fclose(f);
	return text;
}
static int change(int flags, const char* content) {
	int fd = open("a.txt", flags);
	if(fd < 0)
		return -1;
	write(fd, content, strlen(content));
	return close(fd);
}

static void open_modes(void) {
	put("a.txt", "0123456789");
	change(O_WRONLY, "AB");
	same("open(O_WRONLY) garde le reste du fichier", get("a.txt"), "AB23456789");
	change(O_WRONLY | O_APPEND, "CD");
	same("open(O_APPEND) ajoute a la fin", get("a.txt"), "AB23456789CD");
	put("a.txt", "0123456789");
	ok("open(O_CREAT | O_EXCL) refuse un fichier qui existe", change(O_WRONLY | O_CREAT | O_EXCL, "EF"), -1);
	same("open(O_CREAT | O_EXCL) ne l'efface pas", get("a.txt"), "0123456789");
	change(O_RDWR | O_CREAT, "GH");
	same("open(O_RDWR)", get("a.txt"), "GH23456789");
	change(O_RDWR | O_TRUNC, "I");
	same("open(O_TRUNC) efface le contenu", get("a.txt"), "I");
	remove("a.txt");
	ok("open(O_WRONLY) d'un fichier absent", change(O_WRONLY, "J"), -1);
	change(O_WRONLY | O_CREAT, "K");
	same("open(O_CREAT) cree le fichier", get("a.txt"), "K");
}

static void writes(void) {
	char line[32], wanted[32];
	int i, good;
	u32 c;
	FILE* f = fopen("a.txt", "wb");
	c = CYC();
	for(i = good = 0; i < 4096; i++)
		good += fputc((char)i, f) == (i & 255);
	row("4096 x fputc()", CYC() - c);
	ok("fputc() rend l'octet ecrit", good, 4096);
	ok("ftell() pendant les ecritures", ftell(f), 4096);
	fclose(f);

	f = fopen("a.txt", "wb");
	c = CYC();
	for(i = 0; i < 500; i++)
		fprintf(f, "%d %d\n", i, i * i);
	row("500 x fprintf()", CYC() - c);
	fclose(f);
	f = fopen("a.txt", "rb");
	for(i = good = 0; i < 500 && fgets(line, sizeof line, f); i++) {
		sprintf(wanted, "%d %d\n", i, i * i);
		good += strcmp(line, wanted) == 0;
	}
	ok("500 lignes ecrites puis relues", good, 500);
	ok("rien apres la derniere ligne", fgetc(f), EOF);
	fclose(f);

	/* Lecture et écriture dans le même fichier */
	put("a.txt", "0123456789");
	f = fopen("a.txt", "rb+");
	fread(line, 1, 3, f);
	fseek(f, 0, SEEK_CUR);
	fputs("xy", f);
	fseek(f, 0, SEEK_CUR);
	ok("lecture apres une ecriture", fgetc(f), '5');
	fseek(f, -1, SEEK_END);
	fputc('z', f);
	fclose(f);
	same("ecritures au milieu et a la fin", get("a.txt"), "012xy5678z");
	f = fopen("a.txt", "ab+");
	fputc('!', f);
	rewind(f);
	ok("relecture d'un fichier ouvert en ajout", fgetc(f), '0');
	fclose(f);
	same("fopen(\"ab+\")", get("a.txt"), "012xy5678z!");

	i = open("a.txt", O_RDWR);
	ok("write() de zero octet", write(i, "", 0), 0);
	close(i);
}

static void memory_files(void) {
	char b[12] = "0123456789", c[4] = "";
	FILE* f = fmemopen(b, 10, "r+");
	ok("fmemopen(\"r+\") : lecture", fread(c, 1, 3, f), 3);
	ok("fmemopen(\"r+\") : ecriture", fwrite("xy", 1, 2, f), 2);
	fclose(f);
	same("fmemopen(\"r+\") : contenu", b, "012xy56789");
	memset(b, 0, sizeof b);
	strcpy(b, "01234");
	f = fmemopen(b, 10, "a");
	ok("fmemopen(\"a\") : ecriture", fwrite("ab", 1, 2, f), 2);
	fclose(f);
	same("fmemopen(\"a\") : contenu", b, "01234ab");
}

static void many_files(void) {
	char name[8] = "0", b[2] = "";
	int i, good, fd[10];
	for(i = 0; i < 10; i++) {
		name[0] = '0' + i;
		put(name, name);
	}
	for(i = 0; i < 20; i++)
		fclose(fdopen(open("0", O_RDONLY), "rb"));
	i = open("0", O_RDONLY);
	ok("open() reprend la place rendue par fdopen() et fclose()", i, 0);
	close(i);
	for(i = 0; i < 10; i++) {
		name[0] = '0' + i;
		fd[i] = open(name, O_RDONLY);
	}
	for(i = good = 0; i < 10; i++)
		good += read(fd[i], b, 1) == 1 && b[0] == '0' + i;
	ok("10 fichiers ouverts a la fois avec open()", good, 10);
	for(i = 0; i < 10; i++)
		close(fd[i]);
	/* Le mini-firmware vérifie à la fin que rien n'a été écrit hors des blocs de mémoire. */
}

int main(void) {
	open_modes();
	writes();
	memory_files();
	many_files();
	return 0;
}
