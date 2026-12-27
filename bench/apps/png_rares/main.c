/* PNG : fonctions et fichiers peu courants. Petites images fabriquées ici, morceau par morceau (les 8 premières couleurs d'une palette,
 * avec leur transparence), relues avec chaque transformation : la ligne reçue doit avoir la taille annoncée et les bonnes valeurs.
 * Ensuite les textes quand la mémoire manque, et des morceaux abîmés. */
#include "bench.h"
#include <png.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define W 8
#define H 3

/* Un fichier PNG en mémoire */
static u8 file[8000];
static u32 size, at;
static void chunk(const char* name, const void* data, u32 n) {
	u32 c, k;
	for(k = 0; k < 4; k++)
		file[size + k] = n >> (24 - 8 * k);
	memcpy(file + size + 4, name, 4);
	if(n)
		memcpy(file + size + 8, data, n);
	c = crc32(0, file + size + 4, n + 4);
	for(k = 0; k < 4; k++)
		file[size + 8 + n + k] = c >> (24 - 8 * k);
	size += n + 12;
}
static void header(int type, int depth) {
	static const u8 magic[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
	u8 d[13] = { 0, 0, 0, W, 0, 0, 0, H, 0, 0, 0, 0, 0 };
	d[8] = depth, d[9] = type;
	memcpy(file, magic, 8);
	size = 8;
	chunk("IHDR", d, 13);
}
/* Gris de 10 à 220 pour les 8 premières couleurs, et leur transparence */
#define GRAY(i) (10 + 30 * (i))
#define ALPHA(i) (i < 6 ? 250 - 40 * (i) : 255)
static void palette(u32 colors) {
	u8 d[256 * 3];
	u32 k;
	for(k = 0; k < colors * 3; k++)
		d[k] = GRAY(k / 3);
	chunk("PLTE", d, colors * 3);
}
static void transparency(void) {
	u8 d[6];
	int k;
	for(k = 0; k < 6; k++)
		d[k] = ALPHA(k);
	chunk("tRNS", d, 6);
}
static void pixels(int depth) {
	u8 raw[H * (W + 1)], z[200];
	uLongf n = sizeof z;
	int x, y, line = 1 + W * depth / 8;
	memset(raw, 0, sizeof raw);
	for(y = 0; y < H; y++)
		for(x = 0; x < W; x++)
			raw[y * line + 1 + x * depth / 8] |= ((x + y) % (depth == 8 ? 8 : 1 << depth)) << (8 - depth - x * depth % 8);
	compress(z, &n, raw, H * line);
	chunk("IDAT", z, n);
	chunk("IEND", NULL, 0);
}

/* Lecture. Chaque bloc de mémoire a 16 espaces juste avant lui ; fail_size : la prochaine demande de cette taille est refusée */
static u32 fail_size, fails, blocks;
static png_voidp get_memory(png_structp p, png_alloc_size_t n) {
	u8* b;
	if(n == fail_size) {
		fails++, fail_size = 0;
		return NULL;
	}
	b = malloc(n + 16);
	memset(b, ' ', 16);
	blocks++;
	return b + 16;
}
static u32 crushed;
static void free_memory(png_structp p, png_voidp b) {
	u8* a = (u8*)b - 16;
	int k;
	for(k = 0; k < 16; k++)
		if(a[k] != ' ')
			crushed++;
	blocks--;
	free(a);
}
static void get(png_structp p, png_bytep d, png_size_t n) {
	if(at + n > size)
		png_error(p, "fin");
	memcpy(d, file + at, n);
	at += n;
}
static void stop(png_structp p, png_const_charp text) { longjmp(png_jmpbuf(p), 1); }
static void ignore(png_structp p, png_const_charp text) {}

static png_structp png;
static png_infop info;
static int open_file(void) {
	at = 0;
	png = png_create_read_struct_2(PNG_LIBPNG_VER_STRING, NULL, stop, ignore, NULL, get_memory, free_memory);
	info = png_create_info_struct(png);
	if(setjmp(png_jmpbuf(png)))
		return 0;
	png_set_read_fn(png, NULL, get);
	png_read_info(png, info);
	return 1;
}
static void close_file(void) { png_destroy_read_struct(&png, &info, NULL); }

static void check(const char* name, int value, int wanted) {
	out(2, name), out(2, " : ");
	if(value == wanted)
		outu(2, value, 0), out(2, "  ok\n");
	else {
		out(2, "FAUX (obtenu ");
		if(value < 0)
			out(2, "-"), value = -value;
		outu(2, value, 0), out(2, ", attendu "), outu(2, wanted, 0), out(2, ")\n");
	}
}

/* Les lignes : octets écrits après la taille annoncée, et valeurs fausses. want(x, c) : la valeur du canal c pour la couleur x */
static u8 line[256];
static void lines(const char* name, int rowbytes, int channels, int (*want)(int, int)) {
	int y, k, past = 0, wrong = 0, bytes;
	png_read_update_info(png, info);
	bytes = png_get_rowbytes(png, info);
	out(2, name), out(2, ", ");
	check("octets par ligne", bytes, rowbytes);
	if(setjmp(png_jmpbuf(png))) {
		out(2, name), out(2, " : FAUX (image refusee)\n");
		return;
	}
	for(y = 0; y < H; y++) {
		memset(line, 0x5A, sizeof line);
		png_read_row(png, line, NULL);
		for(k = bytes; k < sizeof line; k++)
			past += line[k] != 0x5A;
		for(k = 0; k < W * channels; k++)
			wrong += line[k] != want((k / channels + y) % 8, k % channels);
	}
	out(2, name), out(2, ", ");
	check("octets ecrits apres", past, 0);
	out(2, name), out(2, ", ");
	check("valeurs fausses", wrong, 0);
	png_read_end(png, NULL);
}
static int gray_alpha(int x, int c) { return c ? ALPHA(x) : GRAY(x); }
static int color_alpha(int x, int c) { return c == 3 ? ALPHA(x) : GRAY(x); }
static int color(int x, int c) { return GRAY(x); }
static int shifted(int x, int c) { return c == 3 ? ALPHA(x) : c == 1 ? GRAY(x) >> 2 : GRAY(x) >> 3; }

static void image(int with_alpha, int with_bits) {
	static const u8 bits[3] = { 5, 6, 5 };
	header(PNG_COLOR_TYPE_PALETTE, 8);
	if(with_bits)
		chunk("sBIT", bits, 3);
	palette(8);
	if(with_alpha)
		transparency();
	pixels(8);
}

static void transformations(void) {
	png_color_8p bits;
	png_colorp colors;
	int n;
	image(1, 0);
	if(open_file()) {
		png_set_rgb_to_gray(png, 1, -1, -1);
		lines("palette transparente en gris", W * 2, 2, gray_alpha);
	}
	close_file();
	if(open_file()) {
		png_set_expand_gray_1_2_4_to_8(png);
		lines("palette transparente en couleurs", W * 4, 4, color_alpha);
	}
	close_file();
	image(0, 0);
	if(open_file()) {
		png_set_rgb_to_gray(png, 1, -1, -1);
		lines("palette en gris", W, 1, color);
	}
	close_file();
	if(open_file()) {
		png_set_expand(png);
		lines("palette en couleurs", W * 3, 3, color);
	}
	close_file();
	image(0, 1);
	if(open_file()) {
		png_get_sBIT(png, info, &bits);
		png_set_expand(png);
		png_set_shift(png, bits);
		lines("palette en couleurs de 5, 6 et 5 bits", W * 3, 3, shifted);
	}
	close_file();
	image(1, 1);
	if(open_file()) {
		png_get_sBIT(png, info, &bits);
		png_set_expand(png);
		png_set_shift(png, bits);
		lines("la meme avec transparence", W * 4, 4, shifted);
	}
	close_file();
	image(0, 1);
	if(open_file()) {
		png_get_sBIT(png, info, &bits);
		png_set_shift(png, bits);
		png_read_update_info(png, info);
		png_get_PLTE(png, info, &colors, &n);
		check("couleurs de 5, 6 et 5 bits dans la palette",
		    colors[7].red == GRAY(7) >> 3 && colors[7].green == GRAY(7) >> 2 && colors[7].blue == GRAY(7) >> 3, 1);
	}
	close_file();
}

static void texts(void) {
	png_text t, * list;
	int k, n, good;
	char data[20] = "Titre0\0texte0";
	memset(&t, 0, sizeof t);
	t.compression = PNG_TEXT_COMPRESSION_NONE;
	t.key = "Titre", t.text = "texte", t.text_length = 5;
	image(0, 0);
	if(open_file()) {
		png_set_text(png, info, &t, 1);
		png_free_data(png, info, PNG_FREE_TEXT, -1);
		png_set_text(png, info, &t, 1);
		n = png_get_text(png, info, &list, &k);
		check("un texte apres les avoir tous liberes", n == 1 && !strcmp(list[0].text, "texte"), 1);
	}
	close_file();
	/* 12 textes ; la mémoire manque quand la liste, prévue pour 9, doit grandir */
	header(PNG_COLOR_TYPE_PALETTE, 8);
	palette(8);
	for(k = 0; k < 12; k++) {
		data[5] = data[12] = 'a' + k;
		chunk("tEXt", data, 13);
	}
	pixels(8);
	fail_size = 18 * sizeof(png_text);
	fails = 0;
	n = good = 0;
	if(open_file()) {
		n = png_get_text(png, info, &list, NULL);
		for(k = 0; k < n; k++)
			good += list[k].key[5] == 'a' + (k < 9 ? k : k + 1) && list[k].text[5] == list[k].key[5];
	}
	close_file();
	check("la memoire a manque", fails, 1);
	check("textes lus ensuite", n, 11);
	check("textes justes", good, 11);
	check("blocs de memoire restants", blocks, 0);
}

static void damaged(void) {
	static const u8 no_month[7] = { 2010 >> 8, 2010 & 255, 0, 1, 12, 0, 0 }, date[7] = { 2010 >> 8, 2010 & 255, 6, 26, 12, 0, 0 };
	static const char months[] = "Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec";
	u8 use[17];
	png_time t, * when;
	png_colorp colors;
	int n, k;
	char* text;
	char month[4];
	header(PNG_COLOR_TYPE_PALETTE, 1);
	palette(256);
	pixels(1);
	n = 0;
	if(open_file())
		png_get_PLTE(png, info, &colors, &n);
	close_file();
	check("couleurs d'une image de 1 bit qui en donne 256", n, 2);
	for(k = 0; k < 2; k++) {
		header(PNG_COLOR_TYPE_PALETTE, 8);
		palette(8);
		chunk("tIME", k ? no_month : date, 7);
		pixels(8);
		n = open_file() ? png_get_tIME(png, info, &when) != 0 : -1;
		close_file();
		check(k ? "date avec un mois 0" : "date juste", n, !k);
	}
	memset(&t, 0, sizeof t);
	t.year = 2010, t.day = 1;
	image(0, 0);
	if(open_file()) {
		text = png_convert_to_rfc1123(png, &t);
		memcpy(month, text + 2, 3), month[3] = 0;
		check("mois 0 ecrit avec un nom de mois", strstr(months, month) != NULL, 1);
	}
	close_file();
	header(PNG_COLOR_TYPE_PALETTE, 8);
	palette(8);
	memset(use, 0, sizeof use);
	chunk("hIST", use, 17);
	pixels(8);
	if(open_file()) {
		png_set_rgb_to_gray(png, 1, -1, -1);
		lines("image avec 17 octets pour 8 nombres", W, 1, color);
	} else
		out(2, "image avec 17 octets pour 8 nombres : FAUX (refusee)\n");
	close_file();
	for(k = 0; k < 4; k++) { /* échelle sans ses deux nombres : ignorée */
		header(PNG_COLOR_TYPE_PALETTE, 8);
		palette(8);
		chunk("sCAL", "\1\0\0", k);
		pixels(8);
		if(!open_file() || png_get_valid(png, info, PNG_INFO_sCAL))
			out(2, "image avec une echelle vide : FAUX\n");
		close_file();
	}
	check("blocs de memoire restants", blocks, 0);
}

static void put(png_structp p, png_bytep d, png_size_t n) {
	memcpy(file + size, d, n);
	size += n;
}
static void flush(png_structp p) {}
static int written(int colors, const char* key) {
	png_structp p = png_create_write_struct_2(PNG_LIBPNG_VER_STRING, NULL, stop, ignore, NULL, get_memory, free_memory);
	png_infop i = png_create_info_struct(p);
	png_color c[256];
	png_text t;
	int good = 0;
	memset(c, 0, sizeof c);
	memset(&t, 0, sizeof t);
	t.compression = PNG_TEXT_COMPRESSION_NONE;
	t.key = (char*)key, t.text = "texte";
	size = 0;
	if(!setjmp(png_jmpbuf(p))) {
		png_set_write_fn(p, NULL, put, flush);
		png_set_IHDR(p, i, W, H, 4, PNG_COLOR_TYPE_PALETTE, 0, 0, 0);
		png_set_PLTE(p, i, c, colors);
		if(key)
			png_set_text(p, i, &t, 1);
		png_write_info(p, i);
		good = 1;
	}
	png_destroy_write_struct(&p, &i);
	return good;
}
static void writing(void) {
	check("ecriture de 16 couleurs en 4 bits", written(16, NULL), 1);
	check("ecriture de 17 couleurs en 4 bits", written(17, NULL), 0);
	crushed = 0;
	check("ecriture d'un texte dont le titre n'est que des espaces", written(16, "   "), 1);
	check("octets changes avant un bloc de memoire", crushed, 0);
	check("blocs de memoire restants", blocks, 0);
}

int main(void) {
	transformations();
	damaged();
	writing();
	texts();
	return 0;
}
