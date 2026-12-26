/* Conversions de SDL entre deux formats de points : tous les formats de 15 à 32 bits et 8 bits avec une palette, avec ou sans
 * couleur transparente. Chaque point est comparé à un modèle, puis les conversions courantes sont chronométrées sur une image de
 * la taille de l'écran, et sur une petite image. */
#include "bench.h"
#include <SDL.h>
#include <string.h>

typedef struct {
	const char* name;
	int bits;
	u32 mask[4]; /* rouge, vert, bleu, alpha */
} Format;
enum { RGB565 = 1, RGB555 = 0, RGB24 = 6, BGR24, XRGB, XBGR, ARGB, ABGR, INDEX = 14, FORMATS };
static const Format formats[FORMATS] = {
	{"RGB 555", 15, {0x7c00, 0x3e0, 0x1f, 0}}, {"RGB 565", 16, {0xf800, 0x7e0, 0x1f, 0}},
	{"BGR 565", 16, {0x1f, 0x7e0, 0xf800, 0}}, {"BGR 555", 15, {0x1f, 0x3e0, 0x7c00, 0}},
	{"ARGB 1555", 16, {0x7c00, 0x3e0, 0x1f, 0x8000}}, {"ARGB 4444", 16, {0xf00, 0xf0, 0xf, 0xf000}},
	{"RGB 24 bits", 24, {0xff, 0xff00, 0xff0000, 0}}, {"BGR 24 bits", 24, {0xff0000, 0xff00, 0xff, 0}},
	{"XRGB 32 bits", 32, {0xff0000, 0xff00, 0xff, 0}}, {"XBGR 32 bits", 32, {0xff, 0xff00, 0xff0000, 0}},
	{"ARGB 32 bits", 32, {0xff0000, 0xff00, 0xff, 0xff000000}}, {"ABGR 32 bits", 32, {0xff, 0xff00, 0xff0000, 0xff000000}},
	{"RGBA 32 bits", 32, {0xff000000, 0xff0000, 0xff00, 0xff}}, {"BGRA 32 bits", 32, {0xff00, 0xff0000, 0xff000000, 0xff}},
	{"8 bits", 8, {0, 0, 0, 0}}};

static int first_bit(u32 mask) { int n = 0; while(!(mask & 1)) mask >>= 1, n++; return n; }
static int bit_count(u32 mask) { int n = 0; for(; mask; mask >>= 1) n += mask & 1; return n; }
static u32 get(const u8* p, int bytes) {
	return bytes == 1 ? *p : bytes == 2 ? *(const u16*)p : bytes == 3 ? p[0] | p[1] << 8 | p[2] << 16 : *(const u32*)p;
}
/* Ce que devient un point. Les bits de poids fort d'une composante sont gardés ; de 565 vers 32 bits avec alpha, sans couleur
 * transparente, SDL répartit les valeurs jusqu'à 255 (254 pour le vert, calculé en deux morceaux). */
static u32 model(u32 pixel, const Format* from, const Format* to, int key, int swap) {
	int i, spread = from == &formats[RGB565] && to->bits == 32 && to->mask[3] && !key;
	u32 r = 0, c[4];
	for(i = 0; i < 4; i++) {
		int n = bit_count(from->mask[i]);
		if(!n) c[i] = 255; /* pas d'alpha : opaque */
		else {
			c[i] = (pixel & from->mask[i]) >> first_bit(from->mask[i]);
			if(!spread) c[i] <<= 8 - n;
			else if(i == 1) c[i] = (c[i] & 56) * 255 / 63 + (c[i] & 7) * 255 / 63;
			else c[i] = c[i] * 255 / 31;
		}
	}
	if(to->bits == 8) return ((c[0] >> 5 << 5) | (c[1] >> 5 << 2) | c[2] >> 6) ^ swap;
	for(i = 0; i < 4; i++) {
		int n = bit_count(to->mask[i]);
		if(n) r |= c[i] >> (8 - n) << first_bit(to->mask[i]);
	}
	return r;
}
static SDL_Surface* create(int f, int w, int h) {
	const Format* a = &formats[f];
	return SDL_CreateRGBSurface(SDL_SWSURFACE, w, h, a->bits, a->mask[0], a->mask[1], a->mask[2], a->mask[3]);
}
/* La palette 3-3-2 de SDL, dans son ordre ou non : dans le second cas, une table donne les numéros des couleurs */
static void palette(SDL_Surface* s, int swap) {
	SDL_Color c[256];
	int i;
	for(i = 0; i < 256; i++) {
		int r = i & 0xe0, g = i << 3 & 0xe0, b = i & 3;
		SDL_Color* p = &c[i ^ swap];
		p->r = r | r >> 3 | r >> 6;
		p->g = g | g >> 3 | g >> 6;
		p->b = b * 0x55;
	}
	SDL_SetColors(s, c, 0, 256);
}
#define W 90
#define H 4
static void test(void) {
	int f, t, key, x, y, total = 0;
	u32 bad = 0, around = 0;
	for(f = 0; f < INDEX; f++)
		for(t = 0; t < FORMATS; t++)
			for(key = 0; key < 2; key++) {
				int sx = rnd() % 5, dx = rnd() % 19, w = 1 + rnd() % (W - 20), swap = key ? 0x5a : 0;
				SDL_Surface *s = create(f, W, H), *d = create(t, W, H);
				int from = s->format->BytesPerPixel, to = d->format->BytesPerPixel;
				SDL_Rect r = {sx, 0, w, H}, r2 = {dx, 0, 0, 0};
				u32 color = 0, rgb = formats[f].mask[0] | formats[f].mask[1] | formats[f].mask[2];
				for(y = 0; y < s->pitch * H; y++) ((u8*)s->pixels)[y] = rnd() >> 8;
				SDL_SetAlpha(s, 0, SDL_ALPHA_OPAQUE);
				if(t == INDEX) palette(d, swap);
				if(key) { /* une couleur présente, et répétée. Les bits inutilisés d'un point comptent, l'alpha non. */
					color = get((u8*)s->pixels + s->pitch + sx * from, from);
					for(x = 0; x < W; x += 3) memcpy((u8*)s->pixels + 2 * s->pitch + x * from, (u8*)s->pixels + s->pitch + sx * from, from);
					SDL_SetColorKey(s, SDL_SRCCOLORKEY, color);
				}
				memset(d->pixels, 0xa5, d->pitch * H);
				SDL_BlitSurface(s, &r, d, &r2);
				for(y = 0; y < H; y++)
					for(x = 0; x < W; x++) {
						u32 got = get((u8*)d->pixels + y * d->pitch + x * to, to), old = to == 4 ? 0xa5a5a5a5 : 0xa5a5a5 >> (24 - 8 * to), p;
						if(x < dx || x >= dx + w) {
							around += got != old;
							continue;
						}
						p = get((u8*)s->pixels + y * s->pitch + (x - dx + sx) * from, from);
						total++;
						if(key && !((p ^ color) & ~formats[f].mask[3])) bad += got != old;
						else if(f == t) bad += (got ^ p) & (rgb | formats[f].mask[3]) ? 1 : 0;
						else bad += ((got ^ model(p, &formats[f], &formats[t], key, swap)) & (t == INDEX ? 0xff : formats[t].mask[0] | formats[t].mask[1] | formats[t].mask[2] | formats[t].mask[3])) != 0;
					}
				SDL_FreeSurface(s);
				SDL_FreeSurface(d);
			}
	outu(2, total, 0);
	out(2, " points convertis entre 14 formats, et vers 8 bits : ");
	if(bad) {
		out(2, "FAUX, ");
		outu(2, bad, 0);
		out(2, " points\n");
	} else out(2, "ok\n");
	out(2, around ? "points autour des images : FAUX\n" : "points autour des images : ok\n");
}
/* Durée d'une copie d'une image de w x h points */
static void measure(int from, int to, int w, int h, int key) {
	SDL_Surface *s = create(from, w, h), *d = create(to, w, h);
	SDL_Rect r = {0, 0, 1, 1}, r2 = {0, 0, 0, 0};
	char name[100];
	u32 c;
	int i;
	for(i = 0; i < s->pitch * h; i++) ((u8*)s->pixels)[i] = rnd() >> 8;
	SDL_SetAlpha(s, 0, SDL_ALPHA_OPAQUE);
	if(key) SDL_SetColorKey(s, SDL_SRCCOLORKEY, 0);
	SDL_BlitSurface(s, &r, d, &r2); /* choix de la fonction */
	c = CYC();
	SDL_BlitSurface(s, NULL, d, NULL);
	c = CYC() - c;
	sprintf(name, "%d x %d, %s -> %s%s", w, h, formats[from].name, formats[to].name, key ? ", avec une couleur transparente" : "");
	row(name, c);
	SDL_Delay(1);
	SDL_FreeSurface(s);
	SDL_FreeSurface(d);
}
int main(int argc, char** argv) {
	SDL_Init(SDL_INIT_VIDEO);
	SDL_SetVideoMode(320, 240, 16, SDL_SWSURFACE);
	test();
	measure(BGR24, RGB565, 320, 240, 0);
	measure(RGB24, RGB565, 320, 240, 0);
	measure(XRGB, RGB565, 320, 240, 0);
	measure(ABGR, RGB565, 320, 240, 0);
	measure(RGB555, RGB565, 320, 240, 0);
	measure(RGB565, RGB555, 320, 240, 0);
	measure(RGB24, ARGB, 320, 240, 0);
	measure(ABGR, ARGB, 320, 240, 0);
	measure(XRGB, ARGB, 320, 240, 0);
	measure(RGB565, ARGB, 320, 240, 0);
	measure(RGB565, XRGB, 320, 240, 0);
	measure(BGR24, INDEX, 320, 240, 0);
	measure(BGR24, RGB565, 320, 240, 1);
	measure(XRGB, RGB565, 320, 240, 1);
	measure(BGR24, RGB565, 32, 32, 0);
	measure(BGR24, RGB565, 32, 32, 1);
	SDL_Quit();
	return 0;
}
