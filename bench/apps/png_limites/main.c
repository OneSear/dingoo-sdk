/* PNG : fichiers abîmés, tableaux rendus à la bibliothèque et mémoire qui manque.
 * - Un tableau donné par png_get_xxx() puis rendu à png_set_xxx() doit garder ses valeurs.
 * - png_set_quantize() réduit des palettes au hasard ; les sommes attendues sont celles de libpng 1.6.59. Un point qui n'est pas
 *   dans la palette reste ce qu'il est.
 * - Une image qui a tous les morceaux facultatifs (textes, profil, palettes proposées...) est écrite, lue, et lue par morceaux
 *   en refusant chaque demande de mémoire à son tour : tout doit être rendu, une seule fois, et ce qui est écrit ou lu sans
 *   erreur doit être juste. Un morceau facultatif trop grand pour la mémoire est sauté.
 * - Un nom fait d'espaces n'est pas un nom : le morceau n'est pas écrit. */
#include "bench.h"
#include <png.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define W 24
#define H 16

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

/* La mémoire de libpng : des blocs pris à la suite dans pool[], avec leur marque devant. Une marque absente quand le bloc est
 * rendu : il l'a déjà été, ou n'en est pas un. refused : numéro de la demande refusée ; refused_size : ou sa taille. */
static u32 pool[600000 / 4], pool_used;
static u32 calls, refused, refused_size, blocks, wrong_frees;
#define MARK 0xB10C5EA1
static png_voidp get_memory(png_structp p, png_alloc_size_t n) {
	u32* b = pool + pool_used;
	u32 words = (n + 3) / 4;
	if(++calls == refused || (refused_size && n == refused_size))
		return NULL;
	if(pool_used + words + 2 > sizeof pool / 4) {
		out(2, "FAUX : pool[] trop petit\n");
		exit(1);
	}
	pool_used += (words + 2 + 1) & ~1;
	b[0] = MARK, b[1] = n;
	memset(b + 2, 0xA5, words * 4); /* une valeur jamais écrite se verra */
	blocks++;
	return b + 2;
}
static void free_memory(png_structp p, png_voidp memory) {
	u32* b = (u32*)memory - 2;
	if(b < pool || b >= pool + pool_used || ((u32)memory & 3) || *b != MARK) {
		wrong_frees++;
		return;
	}
	*b = 0, blocks--;
	memset(b + 2, 0x5A, b[1]); /* ce qui est relu après avoir été rendu aussi */
}

static u8 file[30000];
static u32 size, at;
static void put(png_structp p, png_bytep d, png_size_t n) {
	memcpy(file + size, d, n);
	size += n;
}
static void get(png_structp p, png_bytep d, png_size_t n) {
	if(at + n > size)
		png_error(p, "fin");
	memcpy(d, file + at, n);
	at += n;
}
static void flush(png_structp p) {}
static void stop(png_structp p, png_const_charp text) { longjmp(png_jmpbuf(p), 1); }
static void ignore(png_structp p, png_const_charp text) {}

/* L'image : 16 couleurs, une transparence, un histogramme, et un exemplaire de chaque morceau facultatif */
#define COLORS 16
static u8 pixel(int x, int y) { return (x * 5 + y * 3) % COLORS; }
static char long_text[3001];
static png_color colors[256];
static u8 alphas[COLORS - 1];
static png_uint_16 counts[COLORS];
/* Les deux premières réservations de png_create_write_struct() ne préviennent pas : libpng arrête alors l'application */
#define FIRST 5
static int write_image(void) {
	static png_sPLT_entry entries[5];
	static char profile[600];
	png_text t[4];
	png_sPLT_t p2[2];
	png_unknown_chunk unknown[1];
	png_structp p;
	png_infop volatile kept;
	png_infop i;
	u8 row[W];
	char* params[2] = { "1.0", "2.0" };
	int k, x, y;

	size = pool_used = calls = blocks = 0;
	p = png_create_write_struct_2(PNG_LIBPNG_VER_STRING, NULL, stop, ignore, NULL, get_memory, free_memory);
	if(!p)
		return 0;
	kept = i = png_create_info_struct(p);
	if(!i || setjmp(png_jmpbuf(p))) {
		i = kept;
		png_destroy_write_struct(&p, &i);
		return 0;
	}
	for(k = 0; k < COLORS; k++) {
		colors[k].red = k * 15, colors[k].green = 255 - k * 15, colors[k].blue = k * 40;
		counts[k] = 3 * k + 1;
		if(k < COLORS - 1)
			alphas[k] = k * 9;
	}
	memset(long_text, 'a', sizeof long_text - 1);
	png_set_write_fn(p, NULL, put, flush);
	png_set_IHDR(p, i, W, H, 8, PNG_COLOR_TYPE_PALETTE, PNG_INTERLACE_NONE, 0, 0);
	png_set_PLTE(p, i, colors, COLORS);
	png_set_tRNS(p, i, alphas, COLORS - 1, NULL);
	png_set_hIST(p, i, counts);
	memset(t, 0, sizeof t);
	for(k = 0; k < 4; k++) {
		static const int kinds[4] = { PNG_TEXT_COMPRESSION_NONE, PNG_TEXT_COMPRESSION_zTXt, PNG_ITXT_COMPRESSION_NONE,
		    PNG_ITXT_COMPRESSION_zTXt };
		t[k].key = "Title", t[k].text = long_text, t[k].compression = kinds[k], t[k].lang = "fr", t[k].lang_key = "Titre";
	}
	png_set_text(p, i, t, 2);
	png_set_text(p, i, t + 2, 2);
	for(k = 0; k < 600; k++)
		profile[k] = k * 7;
	profile[0] = profile[1] = 0, profile[2] = 600 / 256, profile[3] = 600 % 256;
	png_set_iCCP(p, i, "profil", 0, profile, 600);
	for(k = 0; k < 5; k++)
		entries[k].red = k, entries[k].green = 2 * k, entries[k].blue = 3 * k, entries[k].alpha = 255, entries[k].frequency = k;
	p2[0].name = "couleurs", p2[0].depth = 8, p2[0].entries = entries, p2[0].nentries = 5;
	p2[1] = p2[0], p2[1].name = "autres";
	png_set_sPLT(p, i, p2, 2);
	png_set_pCAL(p, i, "calibre", 0, 100, 0, 2, "m", params);
	png_set_keep_unknown_chunks(p, PNG_HANDLE_CHUNK_ALWAYS, NULL, 0);
	memcpy(unknown[0].name, "teSt", 5);
	unknown[0].data = alphas, unknown[0].size = COLORS - 1, unknown[0].location = PNG_HAVE_IHDR;
	png_set_unknown_chunks(p, i, unknown, 1);
	png_set_unknown_chunk_location(p, i, 0, PNG_HAVE_IHDR);
	png_set_compression_level(p, 1);
	png_write_info(p, i);
	for(y = 0; y < H; y++) {
		for(x = 0; x < W; x++)
			row[x] = pixel(x, y);
		png_write_row(p, row);
	}
	png_write_end(p, i);
	png_destroy_write_struct(&p, &i);
	return 1;
}

static png_structp png;
static png_infop info;
static int open_file(void) {
	at = pool_used = calls = blocks = 0;
	info = NULL;
	png = png_create_read_struct_2(PNG_LIBPNG_VER_STRING, NULL, stop, ignore, NULL, get_memory, free_memory);
	if(!png)
		return 0;
	info = png_create_info_struct(png);
	if(!info || setjmp(png_jmpbuf(png))) {
		png_destroy_read_struct(&png, info ? &info : NULL, NULL);
		return 0;
	}
	png_set_read_fn(png, NULL, get);
	png_set_keep_unknown_chunks(png, PNG_HANDLE_CHUNK_ALWAYS, NULL, 0);
	png_read_info(png, info);
	return 1;
}
static u8 line[4096];
static void start_writing(int kind) {
	pool_used = blocks = size = 0;
	png = png_create_write_struct_2(PNG_LIBPNG_VER_STRING, NULL, stop, ignore, NULL, get_memory, free_memory);
	info = png_create_info_struct(png);
	png_set_write_fn(png, NULL, put, flush);
	png_set_IHDR(png, info, W, H, 8, kind, PNG_INTERLACE_NONE, 0, 0);
}
static void write_lines(void) {
	int x, y;
	for(y = 0; y < H; y++) {
		for(x = 0; x < W; x++)
			line[x] = pixel(x, y);
		png_write_row(png, line);
	}
	png_write_end(png, info);
	png_destroy_write_struct(&png, &info);
}
/* Lit les lignes et la fin du fichier ; rend le nombre de points faux, ou -1 si l'image est refusée */
static int read_image(void) {
	int x, y, wrong = 0;
	if(setjmp(png_jmpbuf(png))) {
		png_destroy_read_struct(&png, &info, NULL);
		return -1;
	}
	png_read_update_info(png, info);
	for(y = 0; y < H; y++) {
		png_read_row(png, line, NULL);
		for(x = 0; x < W; x++)
			wrong += line[x] != pixel(x, y);
	}
	png_read_end(png, info);
	png_destroy_read_struct(&png, &info, NULL);
	return wrong;
}

/* png_get_xxx() puis png_set_xxx() avec le même tableau */
static void give_back(void) {
	png_colorp c;
	png_bytep a;
	png_uint_16p h;
	png_textp t;
	png_sPLT_tp s;
	png_unknown_chunkp u;
	int n, wrong;
	open_file();
	png_get_PLTE(png, info, &c, &n);
	png_set_PLTE(png, info, c, n);
	png_get_PLTE(png, info, &c, &n);
	check("Palette rendue, difference", memcmp(c, colors, COLORS * 3) != 0, 0);
	png_get_tRNS(png, info, &a, &n, NULL);
	png_set_tRNS(png, info, a, n, NULL);
	png_get_tRNS(png, info, &a, &n, NULL);
	check("Transparence rendue, difference", memcmp(a, alphas, COLORS - 1) != 0, 0);
	png_get_hIST(png, info, &h);
	png_set_hIST(png, info, h);
	png_get_hIST(png, info, &h);
	check("Histogramme rendu, difference", memcmp(h, counts, sizeof counts) != 0, 0);
	n = png_get_sPLT(png, info, &s);
	png_set_sPLT(png, info, s, n);
	n = png_get_sPLT(png, info, &s);
	check("Palettes proposees, apres en avoir rendu 2", n, 4);
	check("Palettes proposees, difference", strcmp(s[2].name, "couleurs") || s[3].nentries != 5 || s[3].entries[4].blue != 12, 0);
	n = png_get_text(png, info, &t, NULL);
	png_set_text(png, info, t, n);
	n = png_get_text(png, info, &t, NULL);
	check("Textes, apres en avoir rendu 4", n, 8);
	for(wrong = 0; n--;)
		wrong += strcmp(t[n].key, "Title") || strcmp(t[n].text, long_text);
	check("Textes, differences", wrong, 0);
	n = png_get_unknown_chunks(png, info, &u);
	png_set_unknown_chunks(png, info, u, n);
	n = png_get_unknown_chunks(png, info, &u);
	check("Morceaux inconnus, apres en avoir rendu 1", n, 2);
	check("Morceaux inconnus, difference", memcmp(u[1].name, "teSt", 5) || memcmp(u[1].data, alphas, COLORS - 1), 0);
	check("Points faux ensuite", read_image(), 0);
	check("Blocs perdus", blocks, 0);
	check("Mauvaises liberations", wrong_frees, 0);
}

/* Réduction de palettes au hasard ; la somme porte sur les palettes obtenues et sur les couleurs données à une image */
static u32 seed;
static u32 any(void) {
	seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
	return seed;
}
static void quantize(int histogram, int full, u32 expected) {
	static png_color c[256];
	static png_uint_16 h[256];
	u32 sum = 0, damaged = 0;
	int t, k;
	seed = 1;
	if(full) {
		start_writing(PNG_COLOR_TYPE_RGB);
		png_write_info(png, info);
		for(t = 0; t < H; t++) {
			for(k = 0; k < W * 3; k++)
				line[k] = any();
			png_write_row(png, line);
		}
		png_write_end(png, info);
		png_destroy_write_struct(&png, &info);
	}
	for(t = 0; t < 12; t++) {
		int colors_before = 2 + any() % 60, colors_after = 1 + any() % colors_before, kind = any() % 4;
		for(k = 0; k < 256; k++) {
			c[k].red = kind ? (any() & 1) * 255 : any(), c[k].green = kind > 1 ? (any() & 1) * 255 : any();
			c[k].blue = kind > 2 ? (any() & 1) * 255 : any(), h[k] = any() % 100;
		}
		open_file();
		png_set_quantize(png, c, colors_before, colors_after, histogram ? h : NULL, full);
		if(!full) /* appelée deux fois : rien ne doit se perdre */
			png_set_quantize(png, c, colors_after, colors_after, NULL, 0);
		png_read_update_info(png, info);
		png_read_row(png, line, NULL);
		for(k = 0; k < colors_after; k++)
			sum = sum * 31 + c[k].red * 65536 + c[k].green * 256 + c[k].blue;
		for(k = 0; k < W; k++)
			sum = sum * 31 + line[k];
		png_destroy_read_struct(&png, &info, NULL);
		damaged += blocks + wrong_frees;
	}
	out(2, "Palettes reduites"), out(2, histogram ? ", selon l'histogramme" : ""), out(2, full ? ", image en couleurs" : "");
	check(", somme", sum & 0xFFFFFF, expected);
	check("  blocs perdus et mauvaises liberations", damaged, 0);
}

/* Lecture par morceaux */
static int push_wrong;
static void push_info(png_structp p, png_infop i) { png_read_update_info(p, i); }
static void push_row(png_structp p, png_bytep row, png_uint_32 y, int pass) {
	int x;
	for(x = 0; x < W; x++)
		push_wrong += row[x] != pixel(x, y);
}
static void push_end(png_structp p, png_infop i) {}
static int push_image(int step) {
	u32 volatile done;
	pool_used = calls = blocks = push_wrong = 0;
	info = NULL;
	png = png_create_read_struct_2(PNG_LIBPNG_VER_STRING, NULL, stop, ignore, NULL, get_memory, free_memory);
	if(!png)
		return 0;
	info = png_create_info_struct(png);
	if(!info || setjmp(png_jmpbuf(png))) {
		png_destroy_read_struct(&png, info ? &info : NULL, NULL);
		return 0;
	}
	png_set_progressive_read_fn(png, NULL, push_info, push_row, push_end);
	for(done = 0; done < size; done += step) {
		int n = size - done < step ? size - done : step;
		memcpy(line, file + done, n);
		png_process_data(png, info, line, n);
	}
	png_destroy_read_struct(&png, &info, NULL);
	return 1;
}

/* Un morceau de plus, placé avant la fin de l'image ou après son en-tête */
static void insert(const char* name, const u8* data, u32 n, int before_end) {
	u32 where = before_end ? size - 12 : 8 + 25, c, k;
	memmove(file + where + n + 12, file + where, size - where);
	for(k = 0; k < 4; k++)
		file[where + k] = n >> (24 - 8 * k);
	memcpy(file + where + 4, name, 4);
	memcpy(file + where + 8, data, n);
	c = crc32(0, file + where + 4, n + 4);
	for(k = 0; k < 4; k++)
		file[where + 8 + n + k] = c >> (24 - 8 * k);
	size += n + 12;
}

int main(int argc, char** argv) {
	int n, lost, damaged, done, wrong;

	check("Image ecrite", write_image(), 1);
	check("Image lue", open_file(), 1);
	check("Points faux", read_image(), 0);
	check("Blocs perdus", blocks, 0);
	give_back();

	quantize(0, 0, 13964097);
	quantize(1, 0, 5257789);
	quantize(0, 1, 4231893);
	/* Un point 200 alors que la palette a 16 couleurs : il garde sa valeur */
	{
		u8 raw[H * (W + 1)], z[400], ihdr[8 + 25];
		uLongf length = sizeof z;
		u8 rgb[COLORS * 3];
		memcpy(ihdr, file, sizeof ihdr);
		memset(raw, 0, sizeof raw), memset(raw + 1, 200, W), memset(rgb, 99, sizeof rgb);
		compress(z, &length, raw, sizeof raw);
		memcpy(file, ihdr, sizeof ihdr), size = sizeof ihdr;
		memcpy(file + size, "\0\0\0\0IEND\xAE\x42\x60\x82", 12), size += 12;
		insert("PLTE", rgb, sizeof rgb, 1), insert("IDAT", z, length, 1);
		open_file();
		{
			png_color c[COLORS];
			memset(c, 99, sizeof c);
			png_set_quantize(png, c, COLORS, 8, NULL, 0);
		}
		png_read_update_info(png, info);
		png_read_row(png, line, NULL);
		check("Point hors de la palette", line[0], 200);
		png_destroy_read_struct(&png, &info, NULL);
	}
	/* Un nombre de bits significatifs nul : les points ne changent pas */
	{
		png_color_8 none = { 0, 0, 0, 0, 0 };
		start_writing(PNG_COLOR_TYPE_GRAY);
		png_write_info(png, info);
		if(!setjmp(png_jmpbuf(png)))
			png_set_shift(png, &none);
		write_lines();
		check("Decalage de 0 bit, points faux", open_file() ? read_image() : -1, 0);
	}
	/* Des noms faits d'espaces */
	{
		png_text t[3];
		png_sPLT_t p;
		png_sPLT_entry entry;
		int k;
		wrong_frees = 0;
		memset(&entry, 0, sizeof entry), memset(t, 0, sizeof t);
		start_writing(PNG_COLOR_TYPE_GRAY);
		for(k = 0; k < 3; k++)
			t[k].key = "   ", t[k].text = "un texte", t[k].lang = t[k].lang_key = " ";
		t[0].compression = PNG_TEXT_COMPRESSION_NONE, t[1].compression = PNG_TEXT_COMPRESSION_zTXt;
		t[2].compression = PNG_ITXT_COMPRESSION_zTXt;
		png_set_text(png, info, t, 3);
		p.name = " ", p.depth = 8, p.entries = &entry, p.nentries = 1;
		png_set_sPLT(png, info, &p, 1);
		png_set_pCAL(png, info, "  ", 0, 100, 0, 0, "m", NULL);
		png_write_info(png, info);
		write_lines();
		check("Noms faits d'espaces, blocs perdus", blocks, 0);
		check("  mauvaises liberations", wrong_frees, 0);
		check("  points faux", open_file() ? read_image() : -1, 0);
	}

	/* La mémoire manque : chaque demande refusée à son tour */
	for(lost = damaged = wrong = done = 0, n = FIRST; !done; n++) {
		refused = n, wrong_frees = 0;
		done = write_image();
		lost += blocks > 0, damaged += wrong_frees;
		if(done) { /* le fichier n'a pas forcément tous ses textes, mais il est lisible */
			done = calls < refused, refused = 0;
			wrong += !open_file() || read_image();
		}
	}
	refused = 0;
	check("Ecriture sans assez de memoire, fois ou des blocs sont perdus", lost, 0);
	check("  mauvaises liberations", damaged, 0);
	check("  fichiers illisibles ou faux", wrong, 0);
	write_image();
	for(lost = damaged = done = 0, n = 1; !done; n++) {
		int k;
		refused = n, wrong_frees = 0;
		if(open_file()) {
			k = read_image();
			done = calls < refused;
			if(k > 0)
				damaged++;
		}
		lost += blocks > 0, damaged += wrong_frees;
	}
	refused = 0;
	check("Lecture sans assez de memoire, fois ou des blocs sont perdus", lost, 0);
	check("  points faux et mauvaises liberations", damaged, 0);
	for(damaged = wrong = done = 0, n = 1; !done; n++) {
		refused = n, wrong_frees = 0;
		done = push_image(50) && calls < refused;
		damaged += wrong_frees, wrong += push_wrong;
	}
	refused = 0;
	check("Lecture par morceaux sans assez de memoire, mauvaises liberations", damaged, 0);
	check("  points faux", wrong, 0);
	push_image(50);
	check("Lecture par morceaux, blocs perdus", blocks, 0);

	/* Des morceaux facultatifs trop grands pour la mémoire : l'image reste lisible */
	{
		static const char names[6][5] = { "tEXt", "zTXt", "iTXt", "pCAL", "iCCP", "sPLT" };
		static u8 data[2000];
		int k, end;
		for(k = 0; k < 6; k++)
			for(end = 0; end < (k < 3 ? 2 : 1); end++) {
				write_image();
				/* le profil, les palettes et le calibre du fichier sont renommés, pour que celui-ci soit le premier */
				if(k >= 3) {
					u32 a;
					for(a = 8; a < size; a += 12 + (file[a + 2] << 8 | file[a + 3]))
						if(!memcmp(file + a + 4, names[k], 4)) {
							u32 length = file[a + 2] << 8 | file[a + 3], c, b;
							file[a + 5] |= 32;
							c = crc32(0, file + a + 4, length + 4);
							for(b = 0; b < 4; b++)
								file[a + 8 + length + b] = c >> (24 - 8 * b);
						}
				}
				memset(data, 'x', sizeof data);
				insert(names[k], data, sizeof data, end);
				refused_size = sizeof data + 1;
				wrong = open_file() ? read_image() : -1;
				refused_size = 0;
				out(2, names[k]), out(2, end ? " a la fin" : ""), check(" sans memoire, points faux", wrong, 0);
			}
	}
	/* Textes et profil dont les données compressées s'arrêtent trop tôt */
	{
		u8 data[60];
		int k;
		for(k = 0; k < 2; k++) {
			uLongf length = 40;
			write_image();
			memcpy(data, "Title\0\0", 7);
			compress(data + 7, &length, (const Bytef*)"un texte qui sera coupe", 23);
			insert("zTXt", data, 7 + length - 12, k);
			wrong = open_file() ? read_image() : -1;
			out(2, "zTXt coupe"), out(2, k ? ", a la fin" : ""), check(", points faux", wrong, 0);
			check("  blocs perdus et mauvaises liberations", blocks + wrong_frees, 0);
		}
	}
	return 0;
}
