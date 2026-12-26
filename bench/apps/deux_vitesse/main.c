/* Vitesse du dessin en deux dimensions sur des images de jeu : décor en tuiles, petites images de 8x8 à 32x32, texte, barres, images
 * translucides, avec SDL puis avec la SML. Chaque image est comparée à un modèle, dessiné point par point. */
#include "bench.h"
#include <SDL.h>
#include <string.h>
#include <sml/display.h>
#include <sml/graphics.h>
#include <sml/sprite.h>
#define KEY 0xF81F
#define FRAMES 4

/* Mêmes images dans tous les formats : une planche de 256x256 points, avec des tuiles de 16x16 sans trou, puis des silhouettes de
 * 32x32, 16x16 et 8x8 points, et des lettres. Le dernier octet de chaque couleur est l'opacité. */
enum { TILES = 0, BIG = 64, MIDDLE = 128, SMALL = 160, LETTERS = 176, GHOSTS = 224 };
#define LINE __attribute__((aligned(32))) /* comme les blocs que donne malloc() dans le mini-firmware */
static u8 index8[256 * 256] LINE;
static u16 color16[256 * 256] LINE;
static u32 argb[256 * 256] LINE, abgr[256 * 256] LINE;
static u8 rgb24[320 * 240 * 3];
static SDL_Color palette[256];
static SDL_Surface* screen;
static u16 model[320 * 240];
static u16* shown; /* image à comparer au modèle */

static struct {
	const char* name;
	u32 cycles;
} rows[40];
static int nrows;
static void spend(const char* name, u32 cycles) {
	int i;
	for(i = 0; i < nrows && strcmp(rows[i].name, name); i++)
		;
	if(i == nrows) {
		rows[nrows++].name = name;
		rows[i].cycles = 0;
	}
	rows[i].cycles += cycles;
}

static struct {
	int x, y, from_x, from_y;
} item[400];
static int items;
/* Des images de cette taille, au hasard sur l'écran, et parfois en partie dehors */
static void scatter(int n, int size, int top, int lines) {
	for(items = 0; items < n; items++) {
		item[items].x = (int)(rnd() % (320 + size / 2)) - size / 2;
		item[items].y = (int)(rnd() % (240 + size / 2)) - size / 2;
		item[items].from_x = rnd() % (256 / size) * size;
		item[items].from_y = top + rnd() % (lines / size) * size;
	}
}
/* Le décor : des tuiles de 16x16 qui couvrent l'écran, décalées de quelques points */
static void ground(int dx, int dy) {
	int x, y;
	items = 0;
	for(y = -dy; y < 240; y += 16)
		for(x = -dx; x < 320; x += 16, items++) {
			item[items].x = x;
			item[items].y = y;
			item[items].from_x = rnd() % 16 * 16;
			item[items].from_y = TILES + rnd() % 4 * 16;
		}
}
static void text(int x, int y, int n) {
	for(items = 0; items < n; items++) {
		item[items].x = x + items * 8;
		item[items].y = y;
		item[items].from_x = rnd() % 32 * 8;
		item[items].from_y = LETTERS + rnd() % 6 * 8;
	}
}

/* ---- Modèle */
static u32 to16(u32 r, u32 g, u32 b) { return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3; }
static u32 mix(u32 s, u32 d, int level) { /* niveau de 0 à 32 */
	int r = d >> 11, g = d >> 5 & 63, b = d & 31;
	r += ((int)(s >> 11) - r) * level >> 5;
	g += ((int)(s >> 5 & 63) - g) * level >> 5;
	b += ((int)(s & 31) - b) * level >> 5;
	return r << 11 | g << 5 | b;
}
/* Les autres copies translucides de SDL calculent avec 8 bits par composante, et une opacité de 0 à 255. Un point opaque est copié. */
static u32 mix8(u32 s, u32 d, int alpha) {
	int r = d >> 8 & 0xF8, g = d >> 3 & 0xFC, b = d << 3 & 0xF8;
	if(alpha == 255)
		return to16(s >> 16 & 255, s >> 8 & 255, s & 255);
	r += (((int)(s >> 16 & 255) - r) * alpha + 255) >> 8;
	g += (((int)(s >> 8 & 255) - g) * alpha + 255) >> 8;
	b += (((int)(s & 255) - b) * alpha + 255) >> 8;
	return to16(r, g, b);
}
enum { OPAQUE, KEYED, ALPHA, ALPHA8 };
static void model_items(int w, int h, int how, int level) {
	int i, x, y;
	for(i = 0; i < items; i++)
		for(y = 0; y < h; y++)
			for(x = 0; x < w; x++) {
				int X = item[i].x + x, Y = item[i].y + y, from = (item[i].from_y + y) * 256 + item[i].from_x + x;
				u16* d = &model[Y * 320 + X];
				if(X < 0 || Y < 0 || X >= 320 || Y >= 240)
					continue;
				if((how == KEYED || (how == ALPHA8 && level >= 0)) && color16[from] == KEY)
					continue;
				if(how == ALPHA) {
					level = argb[from] >> 27;
					level += level == 31;
				}
				*d = how == ALPHA8 ? mix8(argb[from], *d, level < 0 ? argb[from] >> 24 : level) : mix(color16[from], *d, level);
			}
}
static void model_rect(int x0, int y0, int w, int h, u32 color, int level) {
	int x, y;
	for(y = y0; y < y0 + h; y++)
		for(x = x0; x < x0 + w; x++)
			if(x >= 0 && y >= 0 && x < 320 && y < 240)
				model[y * 320 + x] = mix(color, model[y * 320 + x], level);
}
static void compare(const char* name) {
	int i, wrong = 0;
	for(i = 0; i < 320 * 240; i++)
		wrong += shown[i] != model[i];
	out(2, name);
	if(!wrong)
		out(2, " : ok\n");
	else {
		out(2, " : FAUX (obtenu ");
		outu(2, wrong, 0);
		out(2, " points differents, attendu 0)\n");
	}
	memcpy(model, shown, sizeof model);
}

/* ---- Images : des taches de couleur, un contour, et des trous */
static void images(void) {
	int x, y, i;
	for(i = 0; i < 256; i++) {
		palette[i].r = i * 73 + 12;
		palette[i].g = i * 151 + 7;
		palette[i].b = i * 37 + 90;
	}
	palette[0].r = palette[0].b = 255;
	palette[0].g = 0;
	for(y = 0; y < 256; y++)
		for(x = 0; x < 256; x++) {
			int size = y < BIG ? 0 : y < MIDDLE || y >= GHOSTS ? 32 : y < SMALL ? 16 : 8, inside = 1, alpha = 255, c;
			if(y >= LETTERS && y < GHOSTS) { /* des barres, comme sur un afficheur */
				int bars = (x / 8 * 37 + y / 8 * 91) % 127 + 1, X = x & 7, Y = y & 7;
				inside = (X > 0 && X < 6 && ((Y == 0 && bars & 1) || (Y == 3 && bars & 2) || (Y == 6 && bars & 4))) ||
				         (Y < 7 && ((X == 0 && bars & (Y < 3 ? 8 : 16)) || (X == 6 && bars & (Y < 3 ? 32 : 64))));
			} else if(size) {
				int a = 2 * (x % size) + 1 - size, b = 2 * (y % size) + 1 - size, r = a * a + b * b;
				inside = r < size * size && (size < 32 || r > 60 || ((x / size + y / size) & 1));
				alpha = !inside ? 0 : r < size * size * 3 / 4 ? 255 : 255 - (r * 1020 / (size * size) - 765) % 256;
			}
			c = inside ? 1 + ((x >> 2) * 7 + (y >> 1) * 29 + (rnd() & 3)) % 255 : 0;
			i = y * 256 + x;
			index8[i] = c;
			color16[i] = to16(palette[c].r, palette[c].g, palette[c].b);
			argb[i] = alpha << 24 | palette[c].r << 16 | palette[c].g << 8 | palette[c].b;
			abgr[i] = alpha << 24 | palette[c].b << 16 | palette[c].g << 8 | palette[c].r;
		}
	for(i = 0; i < (int)sizeof rgb24; i++)
		rgb24[i] = rnd();
}

/* ---- SDL */
static void sdl_items(const char* name, SDL_Surface* s, int w, int h) {
	int i;
	u32 c = CYC();
	for(i = 0; i < items; i++) {
		SDL_Rect from = {item[i].from_x, item[i].from_y, w, h}, to = {item[i].x, item[i].y, 0, 0};
		SDL_BlitSurface(s, &from, screen, &to);
	}
	spend(name, CYC() - c);
}
static void sdl_rect(const char* name, int x, int y, int w, int h, u32 color) {
	SDL_Rect r = {x, y, w, h};
	u32 c = CYC();
	SDL_FillRect(screen, &r, color);
	spend(name, CYC() - c);
	model_rect(x, y, w, h, color, 32);
}
static SDL_Surface* sheet(void* p, int bits, u32 r, u32 g, u32 b, u32 a, int key) {
	SDL_Surface* s = SDL_CreateRGBSurfaceFrom(p, 256, 256, bits, 256 * bits / 8, r, g, b, a);
	if(bits == 8)
		SDL_SetColors(s, palette, 0, 256);
	if(key)
		SDL_SetColorKey(s, SDL_SRCCOLORKEY, bits == 8 ? 0 : bits == 16 ? KEY : 0xFF00FF);
	return s;
}
static void sdl_images(void) {
	SDL_Surface* s16 = sheet(color16, 16, 0xF800, 0x07E0, 0x1F, 0, 0);
	SDL_Surface* k16 = sheet(color16, 16, 0xF800, 0x07E0, 0x1F, 0, 1);
	SDL_Surface* half = sheet(color16, 16, 0xF800, 0x07E0, 0x1F, 0, 1);
	SDL_Surface* third = sheet(color16, 16, 0xF800, 0x07E0, 0x1F, 0, 1);
	SDL_Surface* s8 = sheet(index8, 8, 0, 0, 0, 0, 0);
	SDL_Surface* k8 = sheet(index8, 8, 0, 0, 0, 0, 1);
	SDL_Surface* veil = sheet(color16, 16, 0xF800, 0x07E0, 0x1F, 0, 0);
	SDL_Surface* third8 = sheet(index8, 8, 0, 0, 0, 0, 1);
	SDL_Surface* s32 = sheet(argb, 32, 0xFF0000, 0xFF00, 0xFF, 0, 0);
	SDL_Surface* k32 = sheet(argb, 32, 0xFF0000, 0xFF00, 0xFF, 0, 1);
	SDL_Surface* a32 = sheet(argb, 32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000, 0);
	SDL_Surface* b32 = sheet(abgr, 32, 0xFF, 0xFF00, 0xFF0000, 0xFF000000, 0);
	int f, i;
	SDL_SetAlpha(half, SDL_SRCALPHA, 128);
	SDL_SetAlpha(third, SDL_SRCALPHA, 100);
	SDL_SetAlpha(third8, SDL_SRCALPHA, 100);
	SDL_SetAlpha(veil, SDL_SRCALPHA, 160);
	shown = screen->pixels;
	for(f = 0; f <= FRAMES; f++) {
		if(f == 1) /* la première image prépare les surfaces */
			nrows = 0;
		ground(0, 0);
		sdl_items("SDL, decor fixe en tuiles 16x16, 16 bits", s16, 16, 16);
		model_items(16, 16, OPAQUE, 32);
		compare("SDL, decor fixe");
		ground(f * 5 & 15, f * 3 & 15);
		sdl_items("SDL, decor en tuiles 16x16, 16 bits", s16, 16, 16);
		model_items(16, 16, OPAQUE, 32);
		scatter(60, 8, SMALL, 16);
		sdl_items("SDL, 60 images 8x8, 16 bits transparent", k16, 8, 8);
		model_items(8, 8, KEYED, 32);
		scatter(30, 16, MIDDLE, 32);
		sdl_items("SDL, 30 images 16x16, 16 bits transparent", k16, 16, 16);
		model_items(16, 16, KEYED, 32);
		scatter(12, 32, BIG, 64);
		sdl_items("SDL, 12 images 32x32, 16 bits transparent", k16, 32, 32);
		model_items(32, 32, KEYED, 32);
		scatter(8, 32, GHOSTS, 32);
		sdl_items("SDL, 8 ombres 32x32, moitie", half, 32, 32);
		model_items(32, 32, KEYED, 16);
		scatter(4, 32, GHOSTS, 32);
		sdl_items("SDL, 4 images 32x32, alpha 100", third, 32, 32);
		model_items(32, 32, KEYED, 12);
		scatter(4, 32, GHOSTS, 32);
		sdl_items("SDL, 4 images 32x32, alpha par point", a32, 32, 32);
		model_items(32, 32, ALPHA, 0);
		scatter(4, 32, GHOSTS, 32);
		sdl_items("SDL, 4 images 32x32, alpha par point, rouge et bleu echanges", b32, 32, 32);
		model_items(32, 32, ALPHA8, -1);
		items = 1;
		item[0].x = 61;
		item[0].y = 160;
		item[0].from_x = item[0].from_y = 0;
		sdl_items("SDL, panneau translucide 200x60", veil, 200, 60);
		model_items(200, 60, OPAQUE, 20);
		for(i = 0; i < 4; i++) { /* barres de vie : contour, fond, niveau */
			sdl_rect("SDL, 24 barres et lignes", 10 + i * 76, 8, 62, 8, 0xFFFF);
			sdl_rect("SDL, 24 barres et lignes", 11 + i * 76, 9, 60, 6, 0);
			sdl_rect("SDL, 24 barres et lignes", 11 + i * 76, 9, 17 + i * 9, 6, 0xF800);
			sdl_rect("SDL, 24 barres et lignes", 5, 200 + i * 9, 310, 1, 0x07FF);
			sdl_rect("SDL, 24 barres et lignes", 60 + i * 9, 30, 1, 150, 0xFFE0);
			sdl_rect("SDL, 24 barres et lignes", 200 + i * 7, 100, 4, 4, 0x1234);
		}
		text(20, 20, 32);
		sdl_items("SDL, 32 lettres 8x8, 8 bits transparent", k8, 8, 8);
		model_items(8, 8, KEYED, 32);
		compare("SDL, image avec des surfaces de 16 bits");

		ground(f * 5 & 15, f * 3 & 15);
		sdl_items("SDL, decor en tuiles 16x16, 8 bits", s8, 16, 16);
		model_items(16, 16, OPAQUE, 32);
		scatter(60, 8, SMALL, 16);
		sdl_items("SDL, 60 images 8x8, 8 bits transparent", k8, 8, 8);
		model_items(8, 8, KEYED, 32);
		scatter(30, 16, MIDDLE, 32);
		sdl_items("SDL, 30 images 16x16, 8 bits transparent", k8, 16, 16);
		model_items(16, 16, KEYED, 32);
		scatter(12, 32, BIG, 64);
		sdl_items("SDL, 12 images 32x32, 8 bits transparent", k8, 32, 32);
		model_items(32, 32, KEYED, 32);
		scatter(4, 32, GHOSTS, 32);
		sdl_items("SDL, 4 images 32x32, 8 bits, alpha 100", third8, 32, 32);
		model_items(32, 32, ALPHA8, 100);
		compare("SDL, image avec des surfaces de 8 bits");

		ground(f * 5 & 15, f * 3 & 15);
		sdl_items("SDL, decor en tuiles 16x16, 32 bits", s32, 16, 16);
		model_items(16, 16, OPAQUE, 32);
		scatter(30, 16, MIDDLE, 32);
		sdl_items("SDL, 30 images 16x16, 32 bits transparent", k32, 16, 16);
		model_items(16, 16, KEYED, 32);
		compare("SDL, image avec des surfaces de 32 bits");
		SDL_Delay(10); /* le mini-firmware arrête une application qui calcule trop longtemps sans attendre */
	}
}
static void sdl_convert(const char* name, void* pixels, int w, int h, int bits, u32 r, u32 g, u32 b) {
	SDL_Surface *s = SDL_CreateRGBSurfaceFrom(pixels, w, h, bits, w * bits / 8, r, g, b, 0), *d;
	u32 c, wrong = 0;
	int x, y;
	if(bits == 8)
		SDL_SetColors(s, palette, 0, 256);
	SDL_Delay(10);
	SDL_DisplayFormat(s); /* pour que les fonctions soient en cache */
	c = CYC();
	d = SDL_DisplayFormat(s);
	spend(name, (CYC() - c) * FRAMES);
	for(y = 0; y < h; y++)
		for(x = 0; x < w; x++) {
			u8* p = (u8*)pixels + (y * w + x) * bits / 8;
			u32 v = bits == 8 ? to16(palette[*p].r, palette[*p].g, palette[*p].b) : r == 0xFF ? to16(p[0], p[1], p[2]) : to16(p[2], p[1], p[0]);
			wrong += ((u16*)d->pixels)[y * d->pitch / 2 + x] != v;
		}
	out(2, name);
	out(2, wrong ? " : FAUX (obtenu des points differents, attendu 0)\n" : " : ok\n");
}

/* ---- SML */
static gfx_color cell[64][16 * 16] LINE;
static gfx_texture texture[64];
static void cut(gfx_color* to, int x, int y, int size) {
	int i, j;
	for(j = 0; j < size; j++)
		for(i = 0; i < size; i++)
			to[j * size + i] = color16[(y + j) * 256 + x + i];
}
static sprite* sprites(int size, int top, int lines) {
	static gfx_color one[32 * 32];
	sprite* s = sprite_create(size, size);
	int x, y, i;
	for(y = top; y < top + lines; y += size)
		for(x = 0; x < 256; x += size) {
			for(i = 0; i < size * size; i++)
				one[i] = color16[(y + i / size) * 256 + x + i % size];
			s = sprite_frame_add_bitmap(s, one, KEY);
		}
	return s;
}
static void sml_sprites(const char* name, sprite* s, int size, int top, int alpha) {
	int i;
	u32 c = CYC();
	for(i = 0; i < items; i++) {
		int frame = (item[i].from_y - top) / size * (256 / size) + item[i].from_x / size;
		if(alpha == 255)
			sprite_draw(s, item[i].x, item[i].y, frame);
		else
			sprite_draw_alpha(s, item[i].x, item[i].y, frame, alpha);
	}
	spend(name, CYC() - c);
}
static void sml_images(void) {
	static gfx_color letters[128 * 128];
	static gfx_texture letter = {letters, 128, 128};
	static gfx_font font = {&letter, KEY, false, 0};
	sprite *big = sprites(32, BIG, 64), *middle = sprites(16, MIDDLE, 32), *small = sprites(8, SMALL, 16), *ghosts = sprites(32, GHOSTS, 32);
	int f, i, j;
	u32 c;
	for(i = 0; i < 64; i++) {
		texture[i].address = cell[i];
		texture[i].width = texture[i].height = 16;
		cut(texture[i].address, i % 16 * 16, TILES + i / 16 * 16, 16);
	}
	for(i = 0; i < 192; i++) /* codes 64 à 255 */
		for(j = 0; j < 64; j++)
			letters[(4 + i / 16) * 8 * 128 + i % 16 * 8 + j / 8 * 128 + j % 8] = color16[(LETTERS + i / 32 * 8 + j / 8) * 256 + i % 32 * 8 + j % 8];
	gfx_init(display_create(320, 240, 320, DISPLAY_FORMAT_RGB565, NULL, NULL));
	shown = gfx_render_target->address;
	for(f = 1; f <= FRAMES; f++) {
		char line[33];
		for(j = 0; j < 2; j++) {
			ground(j * f * 5 & 15, j * f * 3 & 15);
			c = CYC();
			for(i = 0; i < items; i++)
				gfx_tex_draw(item[i].x, item[i].y, &texture[item[i].from_y + item[i].from_x / 16]);
			spend(j ? "SML, decor en tuiles 16x16" : "SML, decor fixe en tuiles 16x16", CYC() - c);
			model_items(16, 16, OPAQUE, 32);
			compare("SML, decor");
		}
		scatter(60, 8, SMALL, 16);
		sml_sprites("SML, 60 sprites 8x8", small, 8, SMALL, 255);
		model_items(8, 8, KEYED, 32);
		scatter(30, 16, MIDDLE, 32);
		sml_sprites("SML, 30 sprites 16x16", middle, 16, MIDDLE, 255);
		model_items(16, 16, KEYED, 32);
		scatter(12, 32, BIG, 64);
		sml_sprites("SML, 12 sprites 32x32", big, 32, BIG, 255);
		model_items(32, 32, KEYED, 32);
		scatter(8, 32, GHOSTS, 32);
		sml_sprites("SML, 8 ombres 32x32, moitie", ghosts, 32, GHOSTS, 128);
		model_items(32, 32, KEYED, 16);
		scatter(4, 32, GHOSTS, 32);
		sml_sprites("SML, 4 sprites 32x32, alpha 100", ghosts, 32, GHOSTS, 100);
		model_items(32, 32, KEYED, 13);
		c = CYC();
		gfx_rect_fill_draw_alpha(60, 160, 200, 60, 0x0010, 160);
		spend("SML, panneau translucide 200x60", CYC() - c);
		model_rect(60, 160, 200, 60, 0x0010, 20);
		c = CYC();
		for(i = 0; i < 4; i++) {
			gfx_rect_draw(10 + i * 76, 8, 62, 8, 0xFFFF);
			gfx_rect_fill_draw(11 + i * 76, 9, 60, 6, 0);
			gfx_rect_fill_draw(11 + i * 76, 9, 17 + i * 9, 6, 0xF800);
			gfx_line_draw(5, 200 + i * 9, 315, 200 + i * 9, 0x07FF);
			gfx_line_draw(60 + i * 9, 30, 60 + i * 9, 180, 0xFFE0);
			gfx_rect_fill_draw(200 + i * 7, 100, 4, 4, 0x1234);
		}
		spend("SML, 24 barres et lignes", CYC() - c);
		for(i = 0; i < 4; i++) {
			model_rect(10 + i * 76, 8, 62, 1, 0xFFFF, 32);
			model_rect(10 + i * 76, 15, 62, 1, 0xFFFF, 32);
			model_rect(10 + i * 76, 8, 1, 8, 0xFFFF, 32);
			model_rect(71 + i * 76, 8, 1, 8, 0xFFFF, 32);
			model_rect(11 + i * 76, 9, 60, 6, 0, 32);
			model_rect(11 + i * 76, 9, 17 + i * 9, 6, 0xF800, 32);
			model_rect(5, 200 + i * 9, 310, 1, 0x07FF, 32);
			model_rect(60 + i * 9, 30, 1, 150, 0xFFE0, 32);
			model_rect(200 + i * 7, 100, 4, 4, 0x1234, 32);
		}
		for(j = 0; j < 3; j++) {
			text(20, 20 + j * 10, 32);
			for(i = 0; i < 32; i++)
				line[i] = 64 + (item[i].from_y - LETTERS) / 8 * 32 + item[i].from_x / 8;
			line[32] = 0;
			c = CYC();
			gfx_font_print(20, 20 + j * 10, &font, line);
			spend("SML, texte, 3 lignes de 32 lettres 8x8", CYC() - c);
			model_items(8, 8, KEYED, 32);
		}
		compare("SML, image");
		SDL_Delay(10);
	}
}

int main(void) {
	int i;
	images();
	SDL_Init(SDL_INIT_VIDEO);
	screen = SDL_SetVideoMode(320, 240, 16, SDL_SWSURFACE);
	SDL_ShowCursor(SDL_DISABLE);
	sdl_images();
	sdl_convert("SDL_DisplayFormat(), 320x240, 24 bits", rgb24, 320, 240, 24, 0xFF0000, 0xFF00, 0xFF);
	sdl_convert("SDL_DisplayFormat(), 256x256, 32 bits", argb, 256, 256, 32, 0xFF0000, 0xFF00, 0xFF);
	sdl_convert("SDL_DisplayFormat(), 256x256, 32 bits, rouge et bleu echanges", abgr, 256, 256, 32, 0xFF, 0xFF00, 0xFF0000);
	sdl_convert("SDL_DisplayFormat(), 256x256, 8 bits", index8, 256, 256, 8, 0, 0, 0);
	sml_images();
	SDL_Quit();
	for(i = 0; i < nrows; i++)
		row(rows[i].name, rows[i].cycles / FRAMES);
	return 0;
}
