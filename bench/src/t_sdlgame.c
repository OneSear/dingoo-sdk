/* Image de jeu dessinée avec SDL : fond, 40 tuiles, 30 sprites transparents, 10 sprites translucides, 8 images de 32 bits
 * et 24 lettres. Les sprites viennent de planches.
 * RLE : avec l'option SDL_RLEACCEL.   SHIFT : fond décalé d'un pixel en mémoire. */
#include "bench.h"
#include "SDL.h"
#ifdef RLE
#define FLAG SDL_RLEACCEL
#else
#define FLAG 0
#endif
#ifndef SHIFT
#define SHIFT 0
#endif
#define FRAMES 8
static u16 screen[2][320 * 240] __attribute__((aligned(32))), ground[320 * 240 + 16] __attribute__((aligned(32)));
static u16 tiles[256 * 128], sprites[320 * 96], ghosts[320 * 32];
static u32 smoke[256 * 32];
static u8 font[128 * 128];
static const char* name[] = {"fond 320x240",          "40 tuiles 16x16",      "30 sprites 32x32 transparents",
                             "10 sprites 32x32 translucides", "8 images 32x32, 32 bits", "24 lettres 8x8, 8 bits",
                             "image complete"};
enum { GROUND, TILES, SPRITES, GHOSTS, SMOKE, TEXT, TOTAL };
static u32 spent[TOTAL + 1];

/* Disque inscrit dans chaque case de 32x32 */
static bool disc(int x, int y, int limit) {
	int a = 2 * (x & 31) - 31, b = 2 * (y & 31) - 31;
	return a * a + b * b < limit;
}
static SDL_Surface* sheet(void* p, int w, int h) {
	return SDL_CreateRGBSurfaceFrom(p, w, h, 16, w * 2, 0xF800, 0x07E0, 0x1F, 0);
}
/* Dessine une case d'une planche, et compte le temps passé */
static void draw(int what, SDL_Surface* s, int column, int line, int size, SDL_Surface* d, int x, int y) {
	SDL_Rect from = {column * size, line * size, size, size}, to = {x, y, 0, 0};
	u32 c = CYC();
	SDL_BlitSurface(s, &from, d, &to);
	c = CYC() - c;
	spent[what] += c;
	spent[TOTAL] += c;
}

int main(void) {
	static const SDL_Color ink[2] = {{0, 0, 0, 0}, {255, 255, 255, 0}};
	SDL_Surface *d, *bg, *tl, *sp, *gh, *sm, *fo;
	u32 i, n, sum = 0;
	int x, y;
	for(i = 0; i < 320 * 240 + 16; i++)
		ground[i] = rnd();
	for(i = 0; i < 256 * 128; i++)
		tiles[i] = rnd();
	for(y = 0; y < 96; y++)
		for(x = 0; x < 320; x++)
			sprites[y * 320 + x] = disc(x, y, 1024) ? rnd() & 0xFFDF : 0xF81F;
	for(y = 0; y < 32; y++)
		for(x = 0; x < 320; x++)
			ghosts[y * 320 + x] = disc(x, y, 1024) ? rnd() & 0xFFDF : 0xF81F;
	for(y = 0; y < 32; y++) /* bord en dégradé */
		for(x = 0; x < 256; x++) {
			u32 alpha = disc(x, y, 800) ? 0xFF000000 : disc(x, y, 1024) ? rnd() & 0xFF000000 : 0;
			smoke[y * 256 + x] = (rnd() & 0xFFFFFF) | alpha;
		}
	for(i = 0; i < 128 * 128; i++)
		font[i] = (rnd() & 3) == 0;
	bg = sheet(ground + SHIFT, 320, 240);
	tl = sheet(tiles, 256, 128);
	sp = sheet(sprites, 320, 96);
	gh = sheet(ghosts, 320, 32);
	sm = SDL_CreateRGBSurfaceFrom(smoke, 256, 32, 32, 1024, 0xFF0000, 0xFF00, 0xFF, 0xFF000000);
	fo = SDL_CreateRGBSurfaceFrom(font, 128, 128, 8, 128, 0, 0, 0, 0);
	SDL_SetColors(fo, (SDL_Color*)ink, 0, 2);
	SDL_SetColorKey(sp, SDL_SRCCOLORKEY | FLAG, 0xF81F);
	SDL_SetColorKey(gh, SDL_SRCCOLORKEY | FLAG, 0xF81F);
	SDL_SetAlpha(gh, SDL_SRCALPHA | FLAG, 100);
	SDL_SetAlpha(sm, SDL_SRCALPHA | FLAG, 255);
	SDL_SetColorKey(fo, SDL_SRCCOLORKEY | FLAG, 0);
	for(n = 0; n <= FRAMES; n++) {
		u32 c;
		if(n == 1) /* la première image prépare les surfaces */
			for(i = 0; i <= TOTAL; i++)
				spent[i] = 0;
		d = sheet(screen[n & 1], 320, 240);
		c = CYC();
		SDL_BlitSurface(bg, 0, d, 0);
		c = CYC() - c;
		spent[GROUND] += c;
		spent[TOTAL] += c;
		for(i = 0; i < 40; i++)
			draw(TILES, tl, rnd() & 15, rnd() & 7, 16, d, i % 20 * 16, 80 + i / 20 * 16);
		for(i = 0; i < 30; i++)
			draw(SPRITES, sp, i % 10, i / 10, 32, d, rnd() % 288, rnd() % 208);
		for(i = 0; i < 10; i++)
			draw(GHOSTS, gh, i, 0, 32, d, rnd() % 288, rnd() % 208);
		for(i = 0; i < 8; i++)
			draw(SMOKE, sm, i, 0, 32, d, rnd() % 288, rnd() % 208);
		for(i = 0; i < 24; i++)
			draw(TEXT, fo, rnd() & 15, rnd() & 15, 8, d, 11 + i * 8, 10);
		sum = sum * 31 + crc(screen, sizeof screen);
	}
	out(1, "crc=");
	outx(1, sum);
	out(1, "\n");
	for(i = 0; i <= TOTAL; i++)
		row(name[i], spent[i] / FRAMES);
	return 0;
}
