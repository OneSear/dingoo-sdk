/* Images PNG de toutes les sortes (couleurs, profondeurs, filtres, entrelacées ou non), créées en mémoire puis relues : les points
 * doivent être ceux d'origine. Les filtres sont aussi essayés un par un : résultat exact et durée. */
#include "bench.h"
#include <png.h>
#include <stdlib.h>
#include <string.h>

static u8 file[60000];
static u32 size, at;
static void put(png_structp p, png_bytep d, png_size_t n) {
	memcpy(file + size, d, n);
	size += n;
}
static void get(png_structp p, png_bytep d, png_size_t n) {
	memcpy(d, file + at, n);
	at += n;
}
static void flush(png_structp p) {}

#define MAX_H 96
static u8 src[MAX_H][640 + 1], dst[MAX_H][640 + 1];
static png_bytep rows[MAX_H];

/* filter : 0 à 4 (le même pour toutes les lignes) ou 5 (chacun son tour ; choisi par libpng si l'image est entrelacée) */
static void write_image(u32 w, u32 h, int type, int depth, int interlaced, int filter) {
	png_structp p = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
	png_infop i = png_create_info_struct(p);
	png_color colors[256];
	int pass, y;
	size = 0;
	png_set_write_fn(p, NULL, put, flush);
	png_set_IHDR(p, i, w, h, depth, type, interlaced ? PNG_INTERLACE_ADAM7 : PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT,
	    PNG_FILTER_TYPE_DEFAULT);
	if(type == PNG_COLOR_TYPE_PALETTE) {
		for(y = 0; y < 256; y++)
			colors[y].red = y, colors[y].green = y * 3, colors[y].blue = 255 - y;
		png_set_PLTE(p, i, colors, 1 << depth);
	}
	png_set_compression_level(p, 3);
	/* La mémoire libérée ne resert pas dans le simulateur : peu à chaque image */
	png_set_compression_window_bits(p, 10);
	png_set_compression_mem_level(p, 4);
	png_set_filter(p, 0, PNG_ALL_FILTERS);
	png_write_info(p, i);
	pass = png_set_interlace_handling(p);
	while(pass--)
		for(y = 0; y < h; y++) {
			if(filter < 5 || !interlaced)
				png_set_filter(p, 0, PNG_FILTER_NONE << (filter < 5 ? filter : y % 5));
			png_write_row(p, src[y]);
		}
	png_write_end(p, i);
	png_destroy_write_struct(&p, &i);
}
static int bgr; /* comme SDL_image : rouge et bleu échangés */
static u32 read_image(void) {
	png_structp p = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
	png_infop i = png_create_info_struct(p);
	u32 t = CYC();
	at = 0;
	if(setjmp(png_jmpbuf(p)))
		return 0;
	png_set_read_fn(p, NULL, get);
	png_read_info(p, i);
	if(bgr)
		png_set_strip_16(p), png_set_packing(p), png_set_bgr(p);
	png_read_image(p, rows);
	png_read_end(p, i);
	png_destroy_read_struct(&p, &i, NULL);
	t = CYC() - t;
	return t ? t : 1; /* l'horloge de la console avance parfois par pas */
}
/* Dégradé avec un peu de hasard */
static void draw(u32 h, u32 bytes) {
	u32 x, y;
	for(y = 0; y < h; y++)
		for(x = 0; x < bytes; x++)
			src[y][x] = x * 3 + y * 5 + (rnd() % 8 ? 0 : rnd());
}

/* Les filtres, comme dans la norme PNG */
extern void png_read_filter_row(png_structp p, png_row_infop i, png_bytep row, png_bytep prev, int filter);
static void simple_filter(u8* row, const u8* prev, u32 n, u32 bpp, int filter) {
	u32 x;
	for(x = 0; x < n; x++) {
		int a = x < bpp ? 0 : row[x - bpp], b = prev[x], c = x < bpp ? 0 : prev[x - bpp];
		int pa = abs(b - c), pb = abs(a - c), pc = abs(a + b - 2 * c);
		row[x] += filter == 1 ? a : filter == 2 ? b : filter == 3 ? (a + b) / 2 : pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
	}
}

int main(void) {
	static const u8 kinds[15][2] = { { 0, 1 }, { 0, 2 }, { 0, 4 }, { 0, 8 }, { 0, 16 }, { 2, 8 }, { 2, 16 }, { 3, 1 }, { 3, 2 }, { 3, 4 },
		{ 3, 8 }, { 4, 8 }, { 4, 16 }, { 6, 8 }, { 6, 16 } };
	static const u8 channels[7] = { 1, 0, 3, 1, 2, 0, 4 };
	static const char* names[7] = { "gris", "", "couleur", "palette", "gris et alpha", "", "couleur et alpha" };
	static const char* filters[5] = { "aucun", "Sub", "Up", "Average", "Paeth" };
	/* Cycles pour 1200 octets, au plus (0 : pas de limite) : entre l'ancienne valeur et la nouvelle */
	static const u16 limits[5][3] = { { 0 }, { 11500, 5000, 4800 }, { 5800, 5800, 5800 }, { 0, 14500, 12000 }, { 39000, 25800, 25900 } };
	static const u8 sizes[6] = { 1, 2, 3, 4, 6, 8 };
	static u8 a[1300], b[1300], prev[1300];
	u32 k, i, f, wrong, y, t;
	for(y = 0; y < MAX_H; y++)
		rows[y] = dst[y];
	for(k = 0; k < 15; k++) {
		u32 type = kinds[k][0], depth = kinds[k][1], w = 37, h = 21, bits = w * channels[type] * depth, bytes = (bits + 7) / 8;
		wrong = 0;
		for(i = 0; i < 12; i++) {
			draw(h, bytes);
			for(y = 0; y < h; y++)
				src[y][bytes - 1] &= 0xFF << (bytes * 8 - bits);
			memset(dst, 0, sizeof dst);
			write_image(w, h, type, depth, i % 2, i / 2);
			if(!read_image())
				wrong++;
			else
				for(y = 0; y < h; y++) {
					dst[y][bytes - 1] &= 0xFF << (bytes * 8 - bits);
					if(memcmp(src[y], dst[y], bytes)) {
						wrong++;
						break;
					}
				}
		}
		out(2, "PNG "), out(2, names[type]), outu(2, depth, 3), out(2, " bits : ");
		if(!wrong)
			out(2, "12 images relues  ok\n");
		else
			out(2, "FAUX (obtenu "), outu(2, wrong, 0), out(2, " images fausses, attendu 0)\n");
	}
	for(i = wrong = 0, bgr = 1; i < 48; i++) {
		static const u8 types[3] = { PNG_COLOR_TYPE_RGB_ALPHA, PNG_COLOR_TYPE_RGB, PNG_COLOR_TYPE_PALETTE };
		u32 type = types[i % 3], bpp = channels[type], w = 1 + rnd() % 100, h = 1 + rnd() % 16, n = w * bpp;
		draw(h, n);
		memset(dst, 0x5A, sizeof dst);
		for(y = 0; y < h; y++)
			rows[y] = dst[y] + 32 + i / 3;
		write_image(w, h, type, 8, 0, i % 6);
		if(!read_image())
			wrong++;
		for(y = 0; y < h; y++) {
			for(k = 0; k < 641; k++)
				a[k] = 0x5A;
			for(k = 0; k < n; k++)
				a[32 + i / 3 + k] = src[y][bpp < 3 ? k : k % bpp == 0 ? k + 2 : k % bpp == 2 ? k - 2 : k];
			if(memcmp(a, dst[y], 641)) {
				wrong++;
				break;
			}
		}
	}
	bgr = 0;
	for(y = 0; y < MAX_H; y++)
		rows[y] = dst[y];
	out(2, "Rouge et bleu echanges, lignes a des adresses quelconques : ");
	if(!wrong)
		out(2, "48 images relues  ok\n");
	else
		out(2, "FAUX (obtenu "), outu(2, wrong, 0), out(2, " images fausses, attendu 0)\n");
	for(f = 1; f < 5; f++) {
		wrong = 0;
		for(i = 0; i < 600; i++) {
			png_row_info info;
			u32 bpp = sizes[i % 6], n = bpp * (1 + rnd() % 30), o = rnd() % 4, q = rnd() % 4;
			info.pixel_depth = bpp * 8;
			info.rowbytes = n;
			for(k = 0; k < n; k++)
				a[o + k] = b[k] = rnd() >> 8, prev[q + k] = rnd() >> 8;
			if(i % 4 == 1) /* petites valeurs : égalités dans le choix de Paeth */
				for(k = 0; k < n; k++)
					a[o + k] = b[k] &= 3, prev[q + k] &= 3;
			if(i % 30 == 3) /* premier point du dessus : 01 00 00 00 */
				memset(prev + q, 0, 4), prev[q] = 1;
			a[o + n] = 0x5A;
			png_read_filter_row(NULL, &info, a + o, prev + q, f);
			simple_filter(b, prev + q, n, bpp, f);
			wrong += memcmp(a + o, b, n) != 0 || a[o + n] != 0x5A;
		}
		out(2, "Filtre "), out(2, filters[f]), out(2, " : ");
		if(!wrong)
			out(2, "600 lignes exactes  ok\n");
		else
			out(2, "FAUX (obtenu "), outu(2, wrong, 0), out(2, " lignes fausses, attendu 0)\n");
	}
	for(f = 1; f < 5; f++)
		for(i = 0; i < 3; i++) {
			static const char* points[3] = { " (1 octet par point)", " (3 octets par point)", " (4 octets par point)" };
			static const u8 bpp[3] = { 1, 3, 4 };
			char name[60];
			png_row_info info;
			info.pixel_depth = bpp[i] * 8;
			info.rowbytes = 1200;
			for(k = 0; k < 1200; k++)
				a[k + 1] = rnd() >> 8, prev[k + 1] = rnd() >> 8;
			WARMRUN(t, png_read_filter_row(NULL, &info, a + 1, prev + 1, f));
			strcpy(name, filters[f]);
			strcat(name, points[i]);
			if(ALONE && limits[f][i]) { /* l'horloge de la console ne compte que les microsecondes */
				out(2, "Filtre "), out(2, name), out(2, ", 1200 octets : ");
				if(t <= limits[f][i])
					out(2, "assez rapide  ok\n");
				else
					out(2, "FAUX (obtenu "), outu(2, t, 0), out(2, " cycles, attendu "), outu(2, limits[f][i], 0), out(2, " au plus)\n");
			}
			strcpy(name, "filtre PNG "), strcat(name, filters[f]), strcat(name, points[i]);
			row(name, t);
		}
	for(f = 0; f < 6; f++) {
		char name[60];
		draw(96, 128 * 4);
		write_image(128, 96, PNG_COLOR_TYPE_RGB_ALPHA, 8, 0, f);
		COLD();
		t = read_image();
		strcpy(name, "PNG 128x96 RGBA, filtre "), strcat(name, f < 5 ? filters[f] : "varie");
		row(name, t);
	}
	return 0;
}
