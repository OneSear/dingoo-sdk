/* Fichiers de la bibliothèque C : modes de open(), petites écritures regroupées, fichiers en mémoire, et plus de huit fichiers
 * ouverts à la fois. Tous les fichiers sont créés par le programme, sauf ceux du lecteur caché z:. */
#include "bench.h"
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <dingoo/fsys.h>
#include "polices.h"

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

	/* Le contenu s'arrête à ce qui a été écrit, et son dernier octet est suivi d'un zéro s'il y a la place */
	memset(b, '#', sizeof b);
	f = fmemopen(b, 10, "w+");
	ok("fmemopen(\"w+\") : rien a lire", fgetc(f), EOF);
	ok("fmemopen(\"w+\") : ecriture", fprintf(f, "%d", 1234), 4);
	fflush(f);
	same("fmemopen(\"w+\") : contenu", b, "1234");
	rewind(f);
	memset(c, 0, sizeof c);
	ok("fmemopen(\"w+\") : lecture de ce qui a ete ecrit", fseek(f, -2, SEEK_END) * 100 + fgetc(f) * 10 + fgetc(f), '3' * 10 + '4');
	ok("fmemopen(\"w+\") : rien apres", fgetc(f) == EOF && feof(f), 1);
	ok("fmemopen(\"w+\") : position apres le contenu", fseek(f, 7, SEEK_SET) * 100 + fgetc(f), EOF);
	ok("fmemopen(\"w+\") : position apres le tampon", fseek(f, 11, SEEK_SET), -1);
	fclose(f);
	memcpy(b, "0123456789#", 12);
	f = fmemopen(b, 10, "a+");
	setbuf(f, NULL);
	ok("fmemopen(\"a+\") : tampon deja plein", fwrite("ab", 1, 2, f) + ftell(f), 10);
	fclose(f);
	same("fmemopen(\"a+\") : tampon intact", b, "0123456789#");
	b[4] = 0;
	f = fmemopen(b, 10, "a+");
	rewind(f);
	ok("fmemopen(\"a+\") : lecture du debut", fgetc(f), '0');
	fseek(f, 1, SEEK_SET);
	fputs("xy", f);
	fclose(f);
	same("fmemopen(\"a+\") : ecriture a la fin", b, "0123xy");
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

/* Les modes que reçoit le firmware : l'application l'appelle à travers un saut, qui est remplacé */
extern void __dcache_writeback_all(void);
extern void __icache_invalidate_all(void);
static void* (*real_open)(const char*, const char*);
static char modes[64];
static void* my_open(const char* path, const char* mode) {
	if(strlen(modes) + strlen(mode) + 2 < sizeof modes) {
		strcat(modes, modes[0] ? " " : "");
		strcat(modes, mode);
	}
	return real_open(path, mode);
}
static const char* given(const char* name, const char* mode) {
	FILE* f;
	modes[0] = 0;
	f = fopen(name, mode);
	if(f)
		fclose(f);
	return modes;
}
static void firmware_modes(void) {
	u32* jump = (u32*)fsys_fopen;
	char name[400];
	struct stat st;
	FILE* f;
	real_open = (void*)(0x80000000 | (*jump & 0x03FFFFFF) << 2);
	*jump = 0x08000000 | ((u32)my_open >> 2 & 0x03FFFFFF);
	__dcache_writeback_all();
	__icache_invalidate_all();

	put("a.txt", "0123456789");
	same("fopen(\"r\") : le firmware garde la place de chaque morceau du fichier", given("a.txt", "r"), "rbf");
	same("fopen(\"rb\")", given("a.txt", "rb"), "rbf");
	same("fopen(\"r+\")", given("a.txt", "r+"), "rb+");
	same("fopen(\"a+b\")", given("a.txt", "a+b"), "ab+");
	same("fopen() avec un mode de 30 caracteres", given("a.txt", "rb,ccs=UTF-8,ccs=UTF-8,ccs=UTF"), "rbf");
	same("fopen(\"x\") : mode inconnu, refuse sans appeler le firmware", given("a.txt", "x"), "");
	/* Le firmware ne vide pas le fichier avec « w+ » : la bibliothèque le vide, puis l'ouvre pour lire et écrire */
	f = fopen("a.txt", "w+");
	fwrite("AB", 1, 2, f);
	rewind(f);
	ok("fopen(\"w+\") : relecture de ce qui vient d'etre ecrit", fgetc(f), 'A');
	fclose(f);
	same("fopen(\"w+\") efface l'ancien contenu", get("a.txt"), "AB");
	same("  modes donnes au firmware", given("a.txt", "w+"), "wb rb+");
	/* Il renvoie -1, et non NULL, quand la mémoire lui manque */
	ok("fopen() quand le firmware manque de memoire", fopen("sans_memoire", "rb") == NULL, 1);
	ok("  et en ecriture", fopen("sans_memoire", "w+") == NULL, 1);
	/* Il recopie le chemin dans 260 caractères sans contrôle */
	memset(name, 'n', 300);
	strcpy(name + 300, ".txt");
	errno = 0;
	ok("fopen() d'un chemin de 300 caracteres : refuse", fopen(name, "wb") == NULL && errno == ENAMETOOLONG, 1);
	ok("stat() d'un chemin de 300 caracteres : refuse", stat(name, &st), -1);
	ok("opendir() d'un chemin de 300 caracteres : refuse", opendir(name) == NULL, 1);
	ok("open() d'un chemin de 300 caracteres : refuse", open(name, O_WRONLY | O_CREAT), -1);
	remove("a.txt");
	*jump = 0x08000000 | ((u32)real_open >> 2 & 0x03FFFFFF);
	__dcache_writeback_all();
	__icache_invalidate_all();
}

/* printf() et les messages d'erreur ne vont nulle part sur la console : freopen() les envoie dans un fichier */
static char name_[4];
static int syncs;
static int (*real_sync)(void);
static int my_sync(void) {
	syncs++;
	return real_sync();
}
static void outputs(void) {
	u32* jump = (u32*)fsys_flush_cache;
	u32 real = *jump;
	FILE* f;
	real_sync = (int (*)(void))(0x80000000 | (real & 0x03FFFFFF) << 2);
	*jump = 0x08000000 | ((u32)my_sync >> 2 & 0x03FFFFFF);
	__dcache_writeback_all();
	__icache_invalidate_all();

	ok("printf() sans fichier : nombre de caracteres rendu", printf("perdu %d\n", 1), 8);
	ok("freopen(stdout)", freopen("sortie.txt", "w", stdout) == stdout, 1);
	printf("valeur %d\n", 42);
	puts("ligne");
	putchar('x');
	fflush(stdout);
	ok("  fflush() ne fait pas ecrire tous les disques", syncs, 0);
	real_sync(); /* sans quoi un second fopen() ne voit pas la nouvelle taille du fichier */
	same("printf(), puts() et putchar() : au firmware apres fflush()", get("sortie.txt"), "valeur 42\nligne\nx");
	ok("fclose(stdout)", fclose(stdout), 0);
	ok("  printf() ensuite : nulle part, sans plantage", printf("perdu\n"), 6);
	same("  le fichier n'a pas change", get("sortie.txt"), "valeur 42\nligne\nx");

	ok("freopen(stderr)", freopen("erreurs.txt", "w", stderr) == stderr, 1);
	errno = ENOENT;
	perror("ouverture");
	fprintf(stderr, "code %d\n", 7);
	same("perror() et fprintf(stderr) : dans le fichier sans fflush()", get("erreurs.txt"),
	     "ouverture: No such file or directory\ncode 7\n");
	ok("  et le firmware ecrit les disques apres chacun des deux", syncs, 2);
	ok("freopen(stderr) une seconde fois, vers un autre fichier", freopen("erreurs2.txt", "w", stderr) == stderr, 1);
	fputs("suite\n", stderr);
	same("  le premier fichier garde son contenu", get("erreurs.txt"), "ouverture: No such file or directory\ncode 7\n");
	same("  le second recoit la suite", get("erreurs2.txt"), "suite\n");
	/* un fichier ordinaire change de fichier lui aussi */
	f = fopen("a.txt", "w");
	fputs("un", f);
	ok("freopen() d'un fichier ouvert", freopen("b.txt", "w", f) == f, 1);
	fputs("deux", f);
	fclose(f);
	same("  ce qui etait ecrit avant reste dans le premier", get("a.txt"), "un");
	same("  la suite va dans le second", get("b.txt"), "deux");
	/* le meme fichier, pour lire ce qui vient d'y etre ecrit, puis pour le recommencer */
	f = fopen("a.txt", "w");
	fputs("bonjour", f);
	f = freopen("a.txt", "r", f);
	{
		char line[20] = "";
		if(f)
			fgets(line, sizeof line, f);
		same("freopen() du meme fichier : ce qui y etait ecrit se lit", line, "bonjour");
	}
	f = freopen("a.txt", "w", f);
	fputs("oui", f);
	fclose(f);
	same("  puis en ecriture : le fichier repart de zero", get("a.txt"), "oui");
	errno = 0;
	ok("freopen() d'un fichier qui n'existe pas, en lecture", freopen("absent.txt", "r", stdout) == NULL && errno == ENOENT, 1);
	errno = 0;
	ok("fopen() d'un fichier qui n'existe pas, en lecture", fopen("absent.txt", "r") == NULL && errno == ENOENT, 1);
	/* Une position avant le debut du fichier est refusee, et ne change rien : le firmware irait a la fin */
	f = fopen("d.txt", "wb+");
	fputs("0123456789", f);
	fseek(f, 4, SEEK_SET);
	errno = 0;
	ok("fseek(-1, SEEK_SET)", fseek(f, -1, SEEK_SET) != 0 && errno == EINVAL && ftell(f) == 4, 1);
	ok("fseek(-5, SEEK_CUR) depuis 4", fseek(f, -5, SEEK_CUR) != 0 && ftell(f) == 4, 1);
	ok("fseek(-11, SEEK_END) d'un fichier de 10 octets", fseek(f, -11, SEEK_END) != 0 && ftell(f) == 4, 1);
	ok("  la lecture reprend au meme endroit", fgetc(f), '4');
	ok("fseek(-5, SEEK_CUR) depuis 5, octets lus en avance", fseek(f, -5, SEEK_CUR) == 0 && fgetc(f) == '0', 1);
	ok("fseek(-6, SEEK_CUR) depuis 1, octets lus en avance", fseek(f, -6, SEEK_CUR) != 0 && ftell(f) == 1, 1);
	ok("fseek(-10, SEEK_END)", fseek(f, -10, SEEK_END) == 0 && fgetc(f) == '0', 1);
	fclose(f);
	remove("d.txt");
	errno = 0;
	ok("lseek(), read(), write() et close() d'un numero faux : EBADF",
	    lseek(77, 0, SEEK_SET) == -1 && errno == EBADF && (errno = 0, read(77, name_, 1)) == -1 && errno == EBADF &&
	        (errno = 0, write(77, name_, 1)) == -1 && errno == EBADF && (errno = 0, close(77)) == -1 && errno == EBADF, 1);
	/* Un fichier de fopen() reçoit un numéro quand on le demande : fstat() donne sa taille, fsync() l'écrit sur le disque */
	{
		struct stat st;
		int fd, again;
		f = fopen("a.txt", "w");
		fputs("sept...", f);
		fd = fileno(f);
		ok("fileno() d'un fichier de fopen() : un numero", fd >= 0, 1);
		ok("  le meme a chaque appel", fileno(f), fd);
		ok("fstat(fileno(f))", fstat(fd, &st), 0);
		ok("  taille du fichier, octets en attente compris", st.st_size, 7);
		syncs = 0;
		ok("fsync(fileno(f))", fsync(fd), 0);
		ok("  le firmware ecrit les disques", syncs, 1);
		fclose(f);
		ok("  apres fclose(), le numero n'est plus celui d'un fichier", fsync(fd), -1);
		f = fopen("a.txt", "r");
		again = fileno(f);
		fclose(f);
		ok("  et il ressert pour le fichier suivant", again, fd);
		ok("fileno(stdout), qui n'est pas un fichier", fileno(stdout), -1);
	}
	/* stderr reste ouvert : la bibliothèque le ferme à la fin de l'application */
	*jump = real;
	__dcache_writeback_all();
	__icache_invalidate_all();
}

/* Le lecteur caché z:, où la console garde ce qu'il lui faut pour démarrer : ses fichiers ne sont pas comme les autres pour le
 * firmware, qui ne sait pas dire s'ils sont finis, et la bibliothèque refuse d'y écrire */
static void hidden_drive(void) {
	static const char path[] = "Z:/system/font/cp1252_16.bmf";
	static const char* const writing[] = {"w", "wb", "a", "r+", "rb+", "w+", "a+"};
	static u8 all[6000];
	const police_t* p = polices;
	struct stat st;
	FILE* f = fopen(path, "rb");
	u32 i, size, good;
	int fd;
	ok("fopen() dans z:", f != NULL, 1);
	if(!f)
		return;
	while(p->page != 1252)
		p++;
	size = police_size(p);
	ok("fread() de tout le fichier, et au-dela", fread(all, 1, sizeof all, f), size);
	for(i = good = 0; i < size; i++)
		good += all[i] == police_byte(p, i) || !ALONE; /* la vraie console a la vraie police */
	ok("  octets justes", good, size);
	ok("  feof() et ferror()", feof(f) && !ferror(f) && fgetc(f) == EOF, 1);
	rewind(f);
	ok("rewind()", !feof(f) && ftell(f) == 0 && fgetc(f) == 'B' && ftell(f) == 1, 1);
	ok("fread() par morceaux de 100 octets", fread(all + 1, 100, 59, f), (size - 1) / 100);
	clearerr(f);
	ok("fseek(SEEK_SET)", fseek(f, 1000, SEEK_SET) == 0 && fgetc(f) == all[1000] && ftell(f) == 1001, 1);
	ok("fseek(SEEK_CUR)", fseek(f, -500, SEEK_CUR) == 0 && fgetc(f) == all[501], 1);
	ok("fseek(SEEK_END)", fseek(f, -2, SEEK_END) == 0 && fgetc(f) == all[size - 2], 1);
	ok("  avant le debut : refuse, sans changer de place", fseek(f, -(long)size - 1, SEEK_END) != 0 && ftell(f) == size - 1, 1);
	ok("  au debut", fseek(f, -(long)size, SEEK_END) == 0 && fgetc(f) == 'B', 1);
	ok("  apres la fin : plus rien a lire, sans erreur", fseek(f, 9, SEEK_END) == 0 && fgetc(f) == EOF && feof(f) && !ferror(f), 1);
	ok("  taille par ftell()", fseek(f, 0, SEEK_END) == 0 && ftell(f) == size, 1);
	f = freopen(path, "r", f);
	ok("freopen()", f && fgetc(f) == 'B' && fgetc(f) == 'F', 1);
	fclose(f);
	fd = open(path, O_RDONLY);
	ok("open(), fstat() et read()", fd >= 0 && fstat(fd, &st) == 0 && st.st_size == size && read(fd, all, 2) == 2 && all[1] == 'F', 1);
	close(fd);
	errno = 0;
	ok("fichier absent de z:", fopen("z:/system/font/absent.bmf", "r") == NULL && errno == ENOENT, 1);
	for(i = good = 0; i < 7; i++) {
		errno = 0;
		good += fopen(path, writing[i]) == NULL && errno == EROFS;
	}
	ok("fopen() dans z: avec un mode qui ecrit : refuse sans appeler le firmware", good, 7);
	same("  message", strerror(EROFS), "Read-only file system");
}

int main(void) {
	open_modes();
	firmware_modes();
	hidden_drive();
	outputs();
	writes();
	memory_files();
	many_files();
	return 0;
}
