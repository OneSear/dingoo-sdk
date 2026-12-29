/* Fichiers .gz de zlib (gzopen(), gzread(), gzseek()...), comme les lisent les émulateurs pour les jeux compressés, et compression en
 * mémoire (compress(), uncompress()), comme pour les sauvegardes : contenu, positions, fin de fichier, fichiers coupés ou abîmés,
 * octets rendus avant toute lecture, tampons de toutes les tailles, parties vides, et mémoire refusée. */
#include "bench.h"
#include "memoire.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zlib.h>

#define SIZE 100000
static u8 data[SIZE], back[SIZE + 100], packed[SIZE + 2000];

static void result(const char* what, int got, int expected) {
	out(2, what);
	if(got == expected)
		out(2, " : ok\n");
	else
		out(2, " : FAUX (obtenu "), outu(2, got, 0), out(2, ", attendu "), outu(2, expected, 0), out(2, ")\n");
}
static void fill(void) { /* du texte, des zones vides et un peu de hasard */
	static const char words[] = "console dingoo a320 jeu image son couleur vitesse processeur memoire ";
	int i;
	for(i = 0; i < SIZE; i++)
		data[i] = i / 5000 % 3 == 0 ? words[(i * 7 + i / 90) % (sizeof words - 1)] : i / 5000 % 3 == 1 ? 0 : i % 17 ? i >> 6 : rnd();
}
static void write_gz(const char* name, const char* mode, int from, int to, int step) {
	gzFile f = gzopen(name, mode);
	int i, bad = f == 0;
	for(i = from; i < to && !bad; i += step) {
		int n = to - i < step ? to - i : step;
		bad = gzwrite(f, data + i, n) != n;
	}
	if(f)
		bad |= gzclose(f) != Z_OK;
	if(bad)
		out(2, name), out(2, " : FAUX (ecriture)\n");
}
/* Lit tout le fichier par morceaux et le compare à data[] */
static const char* same_gz(const char* name, int size, int step) {
	gzFile f = gzopen(name, "rb");
	int n, total = 0;
	if(!f)
		return "ouverture";
	memset(back, 0xEE, sizeof back);
	while((n = gzread(f, back + total, step)) > 0)
		total += n;
	if(n < 0)
		return "lecture";
	if(!gzeof(f))
		return "gzeof()";
	if(gzclose(f) != Z_OK)
		return "gzclose()";
	return total != size ? "taille" : memcmp(back, data, size) ? "contenu" : 0;
}
static void check(const char* what, const char* problem) {
	out(2, what), out(2, problem ? " : FAUX (" : " : ok"), out(2, problem ? problem : ""), out(2, problem ? ")\n" : "\n");
}

static void positions(const char* name, const char* what) {
	gzFile f = gzopen(name, "rb");
	const char* problem = f ? 0 : "ouverture";
	int i;
	out(2, what), out(2, " :\n");
	for(i = 0; i < 40 && !problem; i++) {
		int at = rnd() % SIZE, n = rnd() % 3000;
		if(i % 4 == 3) { /* depuis la position courante */
			at = gztell(f) + n;
			if(gzseek(f, n, SEEK_CUR) != at)
				problem = "gzseek(SEEK_CUR)";
		} else if(gzseek(f, at, SEEK_SET) != at)
			problem = "gzseek(SEEK_SET)";
		if(!problem && gztell(f) != at)
			problem = "gztell()";
		if(problem || at >= SIZE)
			continue;
		if(n > SIZE - at)
			n = SIZE - at;
		if(gzread(f, back, n) != n || memcmp(back, data + at, n))
			problem = "contenu";
	}
	check("   40 positions au hasard", problem);
	if(!f)
		return;
	problem = 0;
	gzrewind(f);
	if(gzgetc(f) != data[0] || gzgetc(f) != data[1] || gztell(f) != 2)
		problem = "gzgetc()";
	else if(gzungetc('?', f) != '?' || gzgetc(f) != '?' || gzgetc(f) != data[2])
		problem = "gzungetc()";
	check("   retour au debut, puis octet par octet", problem);
	gzseek(f, SIZE - 10, SEEK_SET);
	result("   10 octets demandes juste avant la fin", gzread(f, back, 10), 10);
	result("   gzeof() : pas encore, rien ne manque", gzeof(f) != 0, 0);
	result("   lecture suivante", gzread(f, back, 10), 0);
	result("   gzeof()", gzeof(f) != 0, 1);
	gzseek(f, 5, SEEK_SET);
	result("   gzeof() apres un retour en arriere", gzeof(f) != 0, 0);
	result("   gzgetc()", gzgetc(f), data[5]);
	result("   gzseek() avant le debut : refuse", gzseek(f, -1, SEEK_SET), -1);
	result("   gzclose()", gzclose(f), Z_OK);
}

/* Ce que l'on fait juste après gzopen(), ou avec un tampon choisi */
static void just_opened(void) {
	static const int sizes[] = {1, 2, 5, 8, 9, 10, 11, 13, 100, 8192};
	gzFile f;
	int i, k, bad, n;
	const char* problem;
	char line[20];

	for(n = 20; n < 252; n += 8) { /* la mémoire que gzopen() va recevoir contient n'importe quoi */
		void* old = malloc(n);
		memset(old, 0x5A, n);
		free(old);
	}
	f = gzopen("essai.gz", "rb");
	result("gzungetc() juste apres gzopen()", gzungetc('A', f), 'A');
	result("   lu ensuite", gzgetc(f) == 'A' && gzgetc(f) == data[0] && gzgetc(f) == data[1], 1);
	gzclose(f);
	f = gzopen("essai.gz", "rb");
	result("gzdirect() juste apres gzopen()", gzdirect(f), 0);
	for(n = bad = 0; (i = gzgetc(f)) >= 0; n++)
		bad += n >= SIZE || i != data[n];
	result("gzgetc(), tout le fichier", n == SIZE && !bad && gztell(f) == SIZE && gzeof(f), 1);
	result("   gzungetc() a la fin", gzungetc('Z', f) == 'Z' && !gzeof(f) && gzgetc(f) == 'Z' && gzgetc(f) == -1, 1);
	gzclose(f);

	/* gzflush() avec un très petit tampon : ne finissait pas, et remplissait la carte */
	problem = 0;
	for(k = 0; k < sizeof sizes / sizeof *sizes && !problem; k++)
		for(i = 0; i < 4 && !problem; i++) {
			static const int flushes[] = {Z_PARTIAL_FLUSH, Z_SYNC_FLUSH, Z_FULL_FLUSH, Z_FINISH};
			int total = 0;
			f = gzopen("petit.gz", "wb");
			gzbuffer(f, sizes[k]);
			while(total < 3000 && !problem) {
				n = 1 + rnd() % 300;
				if(gzwrite(f, data + total, n) != n || gzflush(f, flushes[i]) != Z_OK)
					problem = "ecriture";
				total += n;
			}
			if(gzclose(f) != Z_OK)
				problem = "gzclose()";
			f = gzopen("petit.gz", "rb");
			gzbuffer(f, sizes[k]);
			if(!problem && (gzread(f, back, SIZE) != total || memcmp(back, data, total)))
				problem = "contenu";
			gzclose(f);
		}
	check("tampon de 1 a 8192 octets, 4 sortes de vidange", problem);

	/* Un fichier vidé avec Z_FINISH est fini : rien à ajouter en le fermant */
	f = gzopen("fini.gz", "wb");
	gzwrite(f, data, 1000);
	gzflush(f, Z_FINISH);
	n = gzoffset(f);
	gzclose(f);
	{
		FILE* raw = fopen("fini.gz", "rb");
		fseek(raw, 0, SEEK_END);
		result("gzflush(Z_FINISH) puis gzclose() : octets de trop", (int)ftell(raw) - n, 0);
		fclose(raw);
	}
	f = gzopen("fini.gz", "ab");
	result("gzoffset() d'un fichier ouvert pour y ajouter", (int)gzoffset(f), n);
	gzputc(f, 0xFF00 | '+');
	gzclose(f);
	f = gzopen("fini.gz", "rb");
	result("   octet ajoute", gzread(f, back, SIZE) == 1001 && back[1000] == '+', 1);
	gzclose(f);

	/* Un saut avant la première écriture met des zéros */
	f = gzopen("zeros.gz", "wb");
	gzseek(f, 5000, SEEK_SET);
	gzputs(f, "suite");
	gzclose(f);
	memset(back, 1, 5000);
	f = gzopen("zeros.gz", "rb");
	n = gzread(f, back, SIZE);
	gzclose(f);
	for(i = bad = 0; i < 5000; i++)
		bad += back[i] != 0;
	result("gzseek() avant la premiere ecriture", n == 5005 && !bad && !memcmp(back + 5000, "suite", 5), 1);

	/* Une partie vide entre deux autres n'est pas la fin du fichier */
	f = gzopen("vide.gz", "wb"), gzputs(f, "avant "), gzclose(f);
	for(i = 0; i < 3; i++) {
		static const u8 nothing[] = {31, 139, 8, 0, 0, 0, 0, 0, 0, 3, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0};
		FILE* raw = fopen("vide.gz", "ab");
		fwrite(nothing, 1, sizeof nothing, raw);
		fclose(raw);
	}
	f = gzopen("vide.gz", "ab"), gzputs(f, "apres"), gzclose(f);
	f = gzopen("vide.gz", "rb");
	result("gzgets() a travers trois parties vides", gzgets(f, line, sizeof line) && !strcmp(line, "avant apres"), 1);
	gzclose(f);

	/* Un fichier coupé rend ce qu'il a, et gzclose() le dit */
	{
		FILE* raw = fopen("texte.gz", "rb");
		n = fread(packed, 1, 1000, raw);
		fclose(raw);
		raw = fopen("coupe.gz", "wb");
		fwrite(packed, 1, n - 9, raw);
		fclose(raw);
	}
	f = gzopen("coupe.gz", "rb");
	n = gzread(f, back, 1000);
	result("fichier coupe : octets rendus", n, 43);
	result("   gzclose()", gzclose(f), Z_BUF_ERROR);
}

/* gzopen() à gzclose() avec de moins en moins de mémoire : une erreur, jamais un bloc rendu deux fois */
static void no_memory(void) {
	static void* blocks[3000];
	int left, n = 0, i, failed = 0, wrote = 0;
	for(left = 0; left < 16; left++) {
		gzFile f;
		for(n = 0; n < 3000 && (blocks[n] = malloc(n < 1000 ? 30000 : 4000)); n++) {
		}
		for(i = 0; i < left * 5 && n; i++)
			free(blocks[--n]);
		f = gzopen("memoire.gz", left & 1 ? "wb" : "ab");
		if(f) {
			i = gzwrite(f, data, 100);
			wrote += i == 100;
			failed += (gzclose(f) != Z_OK) == (i == 100);
		}
		while(n)
			free(blocks[--n]);
	}
	result("memoire presque pleine : ecritures reussies", wrote > 0 && wrote < 16, 1);
	result("   gzclose() d'accord avec gzwrite()", failed, 0);
}

int main(int argc, char** argv) {
	static const int levels[4] = {1, 6, 9, 0};
	gzFile f;
	FILE* raw;
	uLongf length;
	u32 before, start;
	int i, n, size, bad;
	char line[60];

	fill();
	fclose(fopen("essai.gz", "wb")); /* les fichiers ont quelques octets qui restent réservés après le premier */
	close(open("essai.gz", O_RDONLY));
	before = memory();
	start = CYC();
	write_gz("essai.gz", "wb6", 0, SIZE, 3000);
	row("ecriture de 100 000 octets par 3000", CYC() - start);
	check("relu par 1", same_gz("essai.gz", SIZE, 1));
	check("relu par 700", same_gz("essai.gz", SIZE, 700));
	start = CYC();
	check("relu d'un coup", same_gz("essai.gz", SIZE, SIZE + 100));
	row("lecture de 100 000 octets d'un coup", CYC() - start);
	positions("essai.gz", "positions dans le fichier compresse");

	/* Un fichier qui n'est pas compressé se lit tel quel */
	raw = fopen("brut.bin", "wb");
	fwrite(data, 1, SIZE, raw);
	fclose(raw);
	check("fichier non compresse, relu par 700", same_gz("brut.bin", SIZE, 700));
	positions("brut.bin", "positions dans un fichier non compresse");

	/* Ajout à la fin : deux parties compressées à la suite */
	write_gz("suite.gz", "wb9", 0, 40000, 40000);
	write_gz("suite.gz", "ab1", 40000, SIZE, 1000);
	check("fichier en deux parties", same_gz("suite.gz", SIZE, 4096));

	/* Texte */
	f = gzopen("texte.gz", "wb");
	result("gzputs()", gzputs(f, "une ligne\n"), 10);
	result("gzprintf()", gzprintf(f, "%s %d %05.1f\n", "nombre", -12, 3.14159), 17);
	result("gzputc()", gzputc(f, 'z'), 'z');
	result("gzflush()", gzflush(f, Z_SYNC_FLUSH), Z_OK);
	gzputs(f, "fin sans retour");
	gzclose(f);
	f = gzopen("texte.gz", "rb");
	result("gzgets(), premiere ligne", !strcmp(gzgets(f, line, sizeof line), "une ligne\n"), 1);
	result("gzgets(), seconde ligne", !strcmp(gzgets(f, line, sizeof line), "nombre -12 003.1\n"), 1);
	result("gzgets(), 5 caracteres au plus", !strcmp(gzgets(f, line, 6), "zfin "), 1);
	result("gzgets(), fin", !strcmp(gzgets(f, line, sizeof line), "sans retour"), 1);
	result("gzgets(), apres la fin", gzgets(f, line, sizeof line) == NULL, 1);
	gzclose(f);

	/* Descripteur déjà ouvert, au milieu d'un fichier */
	raw = fopen("milieu.bin", "wb");
	fwrite("entete", 1, 6, raw);
	fclose(raw);
	n = open("milieu.bin", O_WRONLY | O_APPEND);
	f = gzdopen(n, "ab");
	gzwrite(f, data, 5000);
	result("gzdopen(), ecriture", gzclose(f), Z_OK);
	n = open("milieu.bin", O_RDONLY);
	lseek(n, 6, SEEK_SET);
	f = gzdopen(n, "rb");
	n = gzread(f, back, 6000);
	result("gzdopen(), lecture apres 6 octets", n == 5000 && !memcmp(back, data, 5000), 1);
	gzrewind(f);
	result("gzrewind() : revient apres ces 6 octets", gzread(f, back, 100) == 100 && !memcmp(back, data, 100), 1);
	gzclose(f);
	raw = fopen("milieu.bin", "rb");
	fseek(raw, 6, SEEK_SET);
	f = gzdopen(dup(fileno(raw)), "rb");
	result("gzdopen(dup(fileno()))", gzread(f, back, 6000) == 5000 && !memcmp(back, data, 5000) && gzclose(f) == Z_OK, 1);
	fseek(raw, 0, SEEK_SET);
	result("   le fichier sert encore apres gzclose()", fread(back, 1, 6, raw) == 6 && !memcmp(back, "entete", 6) && !fclose(raw), 1);

	just_opened();
	no_memory();

	errno = 0;
	result("fichier absent", gzopen("absent.gz", "rb") == NULL && errno == ENOENT, 1);

	/* Fichier coupé, puis abîmé */
	raw = fopen("essai.gz", "rb");
	size = fread(packed, 1, sizeof packed, raw);
	fclose(raw);
	raw = fopen("coupe.gz", "wb");
	fwrite(packed, 1, size / 2, raw);
	fclose(raw);
	f = gzopen("coupe.gz", "rb");
	for(n = 0; (i = gzread(f, back + n, 5000)) > 0; n += i) {
	}
	gzerror(f, &bad);
	result("fichier coupe : le debut est bon", n > 20000 && !memcmp(back, data, n), 1);
	result("   puis une erreur", i < 0 || bad == Z_BUF_ERROR, 1);
	gzclose(f);
	packed[size / 2] ^= 0x55, packed[size / 2 + 1] ^= 0x33;
	raw = fopen("abime.gz", "wb");
	fwrite(packed, 1, size, raw);
	fclose(raw);
	f = gzopen("abime.gz", "rb");
	for(n = 0; (i = gzread(f, back, 5000)) > 0; n += i) {
	}
	gzerror(f, &bad);
	result("fichier abime : erreur", i < 0 && bad == Z_DATA_ERROR, 1);
	gzclose(f);
	result("memoire rendue", memory() - before, 0);

	f = gzopen("essai.gz", "rb");
	start = CYC();
	for(n = 0; (i = gzgetc(f)) >= 0; n += i) {
	}
	row("gzgetc(), 100 000 octets", CYC() - start);
	gzclose(f);

	/* En mémoire */
	for(i = 0; i < 4; i++) {
		length = compressBound(SIZE);
		bad = length > sizeof packed;
		start = CYC();
		bad |= compress2(packed, &length, data, SIZE, levels[i]) != Z_OK;
		start = CYC() - start;
		size = length;
		sprintf(line, "compress2(), niveau %d", levels[i]);
		row(line, start);
		outu(2, size, 0), out(2, " octets\n");
		length = SIZE;
		memset(back, 0, SIZE);
		start = CYC();
		bad |= uncompress(back, &length, packed, size) != Z_OK || length != SIZE || memcmp(back, data, SIZE);
		start = CYC() - start;
		row("   uncompress()", start);
		result("   contenu", bad, 0);
		length = SIZE - 1;
		result("   place trop petite", uncompress(back, &length, packed, size), Z_BUF_ERROR);
		length = SIZE;
		result("   donnees coupees", uncompress(back, &length, packed, size - 10) != Z_OK, 1);
	}
	result("memoire rendue", memory() - before, 0);
	return 0;
}
