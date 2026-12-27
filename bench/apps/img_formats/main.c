/* Images de SDL_image fabriquées en mémoire et dessinées sur un fond bleu : BMP 32 bits sans transparence et BMP à masques, PNG gris et à
 * palette avec transparence, PNG transparents dessinés par la voie rapide de SDL, TGA, message d'erreur des formats absents. Puis des
 * icônes et des pointeurs de Windows (.ico, .cur) de toutes les largeurs, dont chaque point est comparé, et leur durée. */
#include "bench.h"
#include <SDL.h>
#include <SDL_image.h>
#include <stdio.h>
#include <string.h>
#include <zlib.h>

static u8 file[50000];
static int size;
static SDL_Surface* screen;

static void le(u32 v, int n) {
	for(; n--; v >>= 8)
		file[size++] = v;
}
static void be(u32 v, int n) {
	while(n--)
		file[size++] = v >> 8 * n;
}
static void bytes(const void* p, int n) {
	memcpy(file + size, p, n);
	size += n;
}

/* BMP de 2 x 1 pixels */
static void make_bmp(int bits, int compression, int header, const u32* masks, int count, u32 a, u32 b) {
	int n = bits / 8, first = 14 + 40 + 4 * count;
	size = 0;
	bytes("BM", 2);
	le(first + 8, 4);
	le(0, 4);
	le(first, 4);
	le(header, 4);
	le(2, 4);
	le(1, 4);
	le(1, 2);
	le(bits, 2);
	le(compression, 4);
	le(8, 4);
	le(0, 16);
	while(count--)
		le(*masks++, 4);
	le(a, n);
	le(b, n);
	le(0, 8 - 2 * n);
}

static void chunk(const char* type, const void* data, int n) {
	int from = size + 4;
	be(n, 4);
	bytes(type, 4);
	bytes(data, n);
	be(crc32(0, file + from, n + 4), 4);
}
/* PNG sans compression. « rows » contient les octets des lignes, sans ceux des filtres. */
static void make_png(int w, int h, int bits, int color, const char* palette, int colors, const char* trns, int trns_size, const void* rows, int pitch) {
	static u8 raw[6000];
	int y, n = 7, length = h * (pitch + 1);
	u32 sum;
	u8 header[13] = {0, 0, 0, w, 0, 0, 0, h, bits, color, 0, 0, 0};
	raw[0] = 0x78;
	raw[1] = 0x01;
	raw[2] = 1;
	raw[3] = length;
	raw[4] = length >> 8;
	raw[5] = ~length;
	raw[6] = ~length >> 8;
	for(y = 0; y < h; y++) {
		raw[n++] = 0;
		memcpy(raw + n, (const u8*)rows + y * pitch, pitch);
		n += pitch;
	}
	sum = adler32(1, raw + 7, length);
	for(y = 24; y >= 0; y -= 8)
		raw[n++] = sum >> y;
	size = 0;
	bytes("\x89PNG\r\n\x1a\n", 8);
	chunk("IHDR", header, 13);
	if(palette)
		chunk("PLTE", palette, 3 * colors);
	if(trns)
		chunk("tRNS", trns, trns_size);
	chunk("IDAT", raw, n);
	chunk("IEND", "", 0);
}

/* Point d'une image TGA : des couleurs qui changent à chaque point une ligne sur trois, et tous les sept points sur les autres */
static u32 tga_pixel(int n, int w) { return n / w % 3 ? (n / 7) * 0x21436587u : n * 0x07050301u; }
/* TGA de w x h points, à partir de la ligne du bas. Les suites d'un même point continuent d'une ligne à l'autre. */
static void make_tga(int w, int h, int bits, int packed) {
	int n, i, k, bpp = bits / 8, mask = bits == 32 ? -1 : (1 << bits) - 1;
	size = 0;
	le(0, 1);
	le(bits == 8, 1);
	le((bits == 8 ? 1 : 2) + 8 * packed, 1);
	le(0, 2);
	le(bits == 8 ? 256 : 0, 2);
	le(bits == 8 ? 24 : 0, 1);
	le(0, 4);
	le(w, 2);
	le(h, 2);
	le(bits, 1);
	le(bits == 32 ? 8 : 0, 1);
	for(i = 0; bits == 8 && i < 256; i++)
		le(i * 0x010305, 3);
	for(i = 0; i < w * h; i += n) {
#define POINT(i) (tga_pixel(i, w) & mask)
		for(n = 1; n < 128 && i + n < w * h && POINT(i + n) == POINT(i); n++) {}
		if(!packed)
			n = 1;
		else if(n > 1)
			le(127 + n, 1);
		else {
			for(; n < 128 && i + n < w * h && POINT(i + n) != POINT(i + n - 1); n++) {}
			le(n - 1, 1);
			for(k = 0; k < n; k++)
				le(POINT(i + k), bpp);
			continue;
		}
		le(POINT(i), bpp);
	}
}
/* Points différents de ceux du fichier */
static int wrong_tga(SDL_Surface* s, int bits) {
	int x, y, n = 0;
	if(!s)
		return -1;
	for(y = 0; y < s->h; y++)
		for(x = 0; x < s->w; x++) {
			u32 v = tga_pixel((s->h - 1 - y) * s->w + x, s->w);
			n += memcmp((u8*)s->pixels + y * s->pitch + x * bits / 8, &v, bits / 8) != 0;
		}
	return n;
}

static void check(const char* what, const char* got, const char* expected) {
	char t[200];
	if(strcmp(got, expected) == 0)
		sprintf(t, "%s : ok\n", what);
	else
		sprintf(t, "%s : FAUX (obtenu %s, attendu %s)\n", what, got, expected);
	out(2, t);
}
static void check_int(const char* what, int got, int expected) {
	char g[16], e[16];
	sprintf(g, "%d", got);
	sprintf(e, "%d", expected);
	check(what, g, e);
}

static SDL_Surface* load(void) { return IMG_Load_RW(SDL_RWFromMem(file, size), 1); }

/* Fichier en mémoire : compte les lectures qui dépassent la fin */
static int late_reads;
static int SDLCALL counted_read(SDL_RWops* rw, void* p, int length, int n) {
	int left = rw->hidden.mem.stop - rw->hidden.mem.here;
	if(length * n > left) {
		late_reads++;
		return 0;
	}
	memcpy(p, rw->hidden.mem.here, length * n);
	rw->hidden.mem.here += length * n;
	return n;
}

/* Charge l'image et dessine ses deux premiers pixels sur un fond bleu (001f) */
static void draw(const char* what, const char* expected) {
	char got[40] = "refus";
	SDL_Surface* s = load();
	if(s) {
		SDL_Rect r = {0, 0, 0, 0};
		SDL_FillRect(screen, NULL, 0x001f);
		SDL_BlitSurface(s, NULL, screen, &r);
		sprintf(got, "%04x %04x", ((u16*)screen->pixels)[0], ((u16*)screen->pixels)[1]);
		SDL_FreeSurface(s);
	}
	check(what, got, expected);
}

/* Pixels différents de ceux du tableau (rouge, vert, bleu, opacité) */
static int differences(SDL_Surface* s, const u8* p) {
	int x, y, n = 0;
	for(y = 0; y < s->h; y++)
		for(x = 0; x < s->w; x++, p += 4) {
			Uint8 c[4];
			SDL_GetRGBA(((u32*)((u8*)s->pixels + y * s->pitch))[x], s->format, c, c + 1, c + 2, c + 3);
			n += memcmp(c, p, 4) != 0;
		}
	return n;
}

/* PNG à palette dont les numéros, les couleurs et les opacités sont au hasard. Rend le nombre de pixels faux. */
static u32 load_cycles;
static int random_palette(int w, int h, int bits) {
	static u8 rows[5000], expected[5000 * 4];
	u8 palette[768], trns[256];
	int pitch = (w * bits + 7) / 8, colors = 1 << bits, count = bits == 1 ? 2 : colors - 1, x, n;
	SDL_Surface* s;
	for(n = 0; n < pitch * h; n++)
		rows[n] = rnd() >> 24;
	for(n = 0; n < 3 * colors; n++)
		palette[n] = rnd() >> 24;
	for(n = 0; n < count; n++)
		trns[n] = n ? rnd() >> 24 : 100;
	for(n = 0; n < w * h; n++) {
		x = n % w * bits;
		x = rows[n / w * pitch + x / 8] >> (8 - bits - x % 8) & (colors - 1);
		memcpy(expected + 4 * n, palette + 3 * x, 3);
		expected[4 * n + 3] = x < count ? trns[x] : 255;
	}
	make_png(w, h, bits, 3, (char*)palette, colors, (char*)trns, count, rows, pitch);
	load_cycles = CYC();
	s = load();
	load_cycles = CYC() - load_cycles;
	n = s && s->format->BytesPerPixel == 4 ? differences(s, expected) : w * h;
	SDL_FreeSurface(s);
	return n;
}

/* Icône (type 1) ou pointeur de souris (type 2) de w x h points, de 1, 4, 8, 24 ou 32 bits. used : nombre de couleurs annoncé, 0 pour
 * toutes. alpha : les points de 32 bits ont le leur. first : octets avant l'icône dans le fichier. Une image plus petite et de moins
 * de couleurs, qui n'est pas écrite, est annoncée d'abord. */
static u32 icon_value(int x, int y, int bits, int used) { u32 v = (x * 7 + y * 13 + 1) * 0x9E3779B1u >> 4; return bits > 8 ? v ^ v << 13 : v >> 3 & ((1 << bits) - 1) % (used ? used : 256); }
static u32 icon_color(u32 v, int bits) { return (bits > 8 ? v : v * 0x3b5d1fu + 0x102030) & 0xffffff; }
#define HIDDEN(x, y) (((x) + 2 * (y)) % 5 == 0)
static void make_icon(int type, int w, int h, int bits, int used, int alpha, int first) {
	int x, y, i, n, line = (w * bits + 31) / 32 * 4;
	size = 0;
	while(size < first) le(size * 37, 1);
	le(0, 2); le(type, 2); le(2, 2);
	le(16, 1); le(16, 1); le(1, 2); le(1, 2); le(1, 2); le(100, 4); le(0x7fffffff, 4);
	le(w, 1); le(h, 1); le(bits < 8 ? 1 << bits : 0, 2); le(1, 2); le(bits, 2); le(40 + h * line, 4); le(38, 4);
	le(40, 4); le(w, 4); le(2 * h, 4); le(1, 2); le(bits, 2); le(0, 4); le(0, 4); le(0, 4); le(0, 4); le(used, 4); le(0, 4);
	for(i = 0; bits <= 8 && i < (used ? used : 1 << bits); i++) le(icon_color(i, bits), 4);
	for(y = h - 1; y >= 0; y--)
		for(x = n = 0; n < line; n++) {
			if(bits >= 24) {
				u32 v = icon_value(n / (bits / 8), y, bits, 0) & 0xffffff;
				if(alpha) v |= (n / 4 * 9 + y) << 24;
				le(n / (bits / 8) < w ? v >> n % (bits / 8) * 8 : 0, 1);
			} else {
				int b = 0;
				for(i = 0; i < 8; i += bits, x++) b = b << bits | (x < w ? icon_value(x, y, bits, used) : 0);
				le(b, 1);
			}
		}
	for(y = h - 1; y >= 0; y--)
		for(x = n = 0; n < (w + 31) / 32 * 4; n++) {
			int b = 0;
			for(i = 0; i < 8; i++, x++) b = b << 1 | (x < w && HIDDEN(x, y));
			le(b, 1);
		}
}
/* Points faux de l'icône lue : couleurs, et opacité */
static int wrong_icon(SDL_Surface* s, int w, int h, int bits, int used, int alpha) {
	int x, y, n = 0;
	if(!s) return -1;
	if(s->w != w || s->h != h) return -2;
	for(y = 0; y < h; y++)
		for(x = 0; x < w; x++) {
			Uint8 r, g, b, a;
			u32 c = icon_color(icon_value(x, y, bits, used), bits);
			SDL_GetRGBA(((u32*)((u8*)s->pixels + y * s->pitch))[x], s->format, &r, &g, &b, &a);
			if(alpha) n += a != ((x * 9 + y) & 255) || (r << 16 | g << 8 | b) != c;
			else n += HIDDEN(x, y) ? a != 0 : a != 255 || (r << 16 | g << 8 | b) != c;
		}
	return n;
}
static void icons(void) {
	static const u8 cases[][3] = {{1, 0, 0}, {4, 0, 0}, {8, 0, 0}, {1, 2, 0}, {4, 16, 0}, {4, 9, 0}, {8, 20, 0}, {24, 0, 0}, {32, 0, 0}, {32, 0, 1}};
	SDL_RWops* rw;
	SDL_Surface* s;
	char t[100];
	u32 c;
	int i, w, n;
	for(i = 0; i < 10; i++) {
		for(w = 1, n = 0; w <= 40 && n >= 0; w++) {
			int wrong;
			make_icon(1, w, 3, cases[i][0], cases[i][1], cases[i][2], 0);
			s = load();
			wrong = wrong_icon(s, w, 3, cases[i][0], cases[i][1], cases[i][2]);
			n = wrong < 0 ? wrong : n + wrong;
			SDL_FreeSurface(s);
		}
		sprintf(t, "icones de %d bits%s, largeurs de 1 a 40 : points faux", cases[i][0], cases[i][1] ? ", nombre de couleurs donne" : cases[i][2] ? ", avec leur transparence" : "");
		check_int(t, n, 0);
	}
	make_icon(2, 32, 32, 4, 0, 0, 0);
	s = load();
	check_int("pointeur de souris de 4 bits : points faux", wrong_icon(s, 32, 32, 4, 0, 0), 0);
	SDL_FreeSurface(s);
	make_icon(1, 32, 32, 8, 0, 0, 50);
	rw = SDL_RWFromMem(file, size);
	SDL_RWseek(rw, 50, RW_SEEK_SET);
	s = IMG_LoadICO_RW(rw);
	check_int("icone au milieu d'un fichier : points faux", wrong_icon(s, 32, 32, 8, 0, 0), 0);
	SDL_FreeSurface(s);
	SDL_RWclose(rw);
	for(i = 8; i <= 32; i += 24) {
		make_icon(1, 32, 32, i, 0, i == 32, 0);
		COLDRUN(c, s = load());
		sprintf(t, "icone 32x32 de %d bits", i);
		row(t, c);
		SDL_FreeSurface(s);
	}
	make_icon(1, 32, 32, 8, 0, 0, 0);
	n = size;
	for(size = i = 0; size < n; size += 7, SDL_FreeSurface(s)) i += (s = load()) != NULL;
	check_int("icone coupee, tous les 7 octets : images rendues", i, 0);
	make_icon(1, 8, 8, 8, 1000, 0, 0);
	s = load();
	check_int("icone de 1000 couleurs : refusee", s == NULL, 1);
	SDL_FreeSurface(s);
}

int main(int argc, char** argv) {
	static const u32 rgb565[3] = {0xf800, 0x07e0, 0x001f}, argb1555[4] = {0x7c00, 0x03e0, 0x001f, 0x8000}, argb[4] = {0xff0000, 0xff00, 0xff, 0xff000000};
	static const char colors[] = "\xff\0\0\0\xff\0\xff\xff\xff";
	static u8 sprite[32 * 32 * 4];
	static SDL_Surface* (SDLCALL* const absent[9])(SDL_RWops*) = {IMG_LoadGIF_RW, IMG_LoadJPG_RW, IMG_LoadLBM_RW, IMG_LoadPCX_RW, IMG_LoadPNM_RW,
		IMG_LoadTIF_RW, IMG_LoadXCF_RW, IMG_LoadXPM_RW, IMG_LoadXV_RW};
	SDL_Surface *s, *converted;
	SDL_RWops* rw;
	SDL_Rect r = {0, 0, 0, 0};
	char t[100];
	u32 c, sum[2];
	int i, k, w;

	SDL_Init(SDL_INIT_VIDEO);
	screen = SDL_SetVideoMode(320, 240, 16, SDL_SWSURFACE);

	/* Rouge et vert, puis rouge et transparent */
	make_bmp(24, 0, 40, NULL, 0, 0xff0000, 0x00ff00);
	draw("BMP 24 bits", "f800 07e0");
	make_bmp(32, 0, 40, NULL, 0, 0x00ff0000, 0x0000ff00);
	draw("BMP 32 bits, quatrieme octet a 0", "f800 07e0");
	make_bmp(32, 0, 40, NULL, 0, 0xffff0000, 0x0000ff00);
	draw("BMP 32 bits avec transparence", "f800 001f");
	make_bmp(16, 3, 40, rgb565, 3, 0xf800, 0x07e0);
	draw("BMP 16 bits, 3 masques", "f800 07e0");
	make_bmp(16, 3, 56, argb1555, 4, 0xfc00, 0x03e0);
	draw("BMP 16 bits, 4 masques, avec transparence", "f800 001f");
	make_bmp(32, 3, 40, argb, 3, 0x00ff0000, 0x0000ff00);
	draw("BMP 32 bits, 3 masques", "f800 07e0");
	make_bmp(32, 3, 56, argb, 4, 0xffff0000, 0x0000ff00);
	draw("BMP 32 bits, 4 masques, avec transparence", "f800 001f");

	make_png(2, 1, 8, 2, NULL, 0, NULL, 0, colors, 6);
	draw("PNG RVB", "f800 07e0");
	make_png(2, 1, 8, 2, NULL, 0, "\0\0\0\xff\0\0", 6, colors, 6);
	draw("PNG RVB, une couleur transparente", "f800 001f");
	make_png(2, 1, 8, 3, colors, 3, NULL, 0, "\0\1", 2);
	draw("PNG a palette", "f800 07e0");
	make_png(2, 1, 8, 3, colors, 3, "\xff\xff\xff", 3, "\0\1", 2);
	draw("PNG a palette, tRNS opaque", "f800 07e0");
	make_png(2, 1, 8, 3, colors, 3, "\xff\0\xff", 3, "\0\1", 2);
	draw("PNG a palette, une couleur transparente", "f800 001f");
	make_png(2, 1, 8, 3, colors, 3, "\xff\0\0", 3, "\0\1", 2);
	draw("PNG a palette, deux couleurs transparentes", "f800 001f");
	make_png(2, 1, 8, 0, NULL, 0, NULL, 0, "\xff\x80", 2);
	draw("PNG gris", "ffff 8410");
	make_png(2, 1, 8, 0, NULL, 0, "\0\x80", 2, "\xff\x80", 2);
	draw("PNG gris, un gris transparent", "ffff 001f");
	make_png(2, 1, 4, 0, NULL, 0, "\0\5", 2, "\xf5", 1);
	draw("PNG gris de 4 bits, un gris transparent", "ffff 001f");
	make_png(2, 1, 8, 4, NULL, 0, NULL, 0, "\xff\xff\x80\0", 4);
	draw("PNG gris avec transparence", "ffff 001f");
	make_png(2, 1, 8, 6, NULL, 0, NULL, 0, "\xff\0\0\xff\0\xff\0\0", 8);
	draw("PNG RVB avec transparence", "f800 001f");

	for(i = 1, k = 0; i <= 8; i *= 2)
		for(w = 1; w <= 70; w++)
			k += random_palette(w, 2, i);
	check_int("PNG a palette transparente, largeurs de 1 a 70 : pixels faux", k, 0);
	random_palette(64, 64, 8);
	row("PNG a palette transparente 64x64, sans compression", load_cycles);

	for(i = 8; i <= 32; i += 8)
		for(k = 0; k < 2; k++) {
			make_tga(101, 37, i, k);
			s = IMG_LoadTGA_RW(SDL_RWFromMem(file, size));
			sprintf(t, "TGA %d bits%s : points faux", i, k ? ", compresse" : "");
			check_int(t, wrong_tga(s, i), 0);
			SDL_FreeSurface(s);
		}
	for(k = 0; k < 2; k++) {
		make_tga(160, 100, 24, k);
		COLDRUN(c, s = IMG_LoadTGA_RW(SDL_RWFromMem(file, size)));
		row(k ? "TGA 24 bits 160x100, compresse" : "TGA 24 bits 160x100", c);
		SDL_FreeSurface(s);
	}

	/* Image de 32 x 32 : couleurs et opacités au hasard */
	for(i = 0; i < (int)sizeof(sprite); i++)
		sprite[i] = rnd() >> 24;
	make_png(32, 32, 8, 6, NULL, 0, NULL, 0, sprite, 128);
	s = load();
	if(s) {
		sprintf(t, "%08x %08x %08x %08x", s->format->Rmask, s->format->Gmask, s->format->Bmask, s->format->Amask);
		check("PNG transparent : masques", t, "00ff0000 0000ff00 000000ff ff000000");
		check_int("  pixels faux, lus avec SDL_GetRGBA()", differences(s, sprite), 0);
		converted = SDL_DisplayFormatAlpha(s);
		check_int("  pixels faux apres SDL_DisplayFormatAlpha()", differences(converted, sprite), 0);
		for(k = 0; k < 2; k++) {
			SDL_Surface* from = k ? converted : s;
			for(i = 0; i < 2; i++) {
				SDL_FillRect(screen, NULL, 0x001f);
				c = CYC();
				SDL_BlitSurface(from, NULL, screen, &r);
				c = CYC() - c;
			}
			sum[k] = crc(screen->pixels, 32 * screen->pitch);
			row(k ? "PNG transparent 32x32 converti puis dessine" : "PNG transparent 32x32 dessine tel quel", c);
		}
		check_int("  meme dessin avec et sans SDL_DisplayFormatAlpha()", sum[0] == sum[1], 1);
		SDL_FreeSurface(converted);
		SDL_FreeSurface(s);
	}
	size /= 2;
	draw("PNG coupe", "refus");
	/* Fichier qui s'arrête au début d'un bloc de 256 Ko, inconnu de libpng */
	size = 33;
	be(0x40000, 4);
	bytes("teSt", 4);
	rw = SDL_RWFromMem(file, size);
	rw->read = counted_read;
	check_int("PNG coupe avant un grand bloc : image", IMG_LoadPNG_RW(rw) != NULL, 0);
	check_int("  lectures apres la fin du fichier", late_reads, 1);
	SDL_FreeRW(rw);

	icons();
	for(i = k = 0; i < 9; i++) {
		SDL_RWops* rw = SDL_RWFromMem(file, size);
		SDL_ClearError();
		if(!absent[i](rw) && SDL_GetError()[0])
			k++;
		SDL_FreeRW(rw);
	}
	check_int("IMG_LoadGIF_RW() et 8 autres formats absents : messages d'erreur", k, 9);
	SDL_Flip(screen);
	SDL_Quit();
	return 0;
}
