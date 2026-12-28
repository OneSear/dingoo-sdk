/* Conversions de SDL entre deux formats de points : tous les formats de 15 à 32 bits et 8 bits avec une palette, avec ou sans
 * couleur transparente, puis les mêmes copies avec de la transparence (celle de l'image entière ou celle de chaque point), puis les
 * images dont les points sont des numéros de couleurs (8 bits et 1 bit) vers tous les formats et vers d'autres palettes, et de
 * grandes images vers le format de l'écran. Chaque point est comparé à un modèle, puis les copies courantes sont chronométrées sur
 * une image de la taille de l'écran, et sur une petite image. */
#include "bench.h"
#include <SDL.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	const char* name;
	int bits;
	u32 mask[4]; /* rouge, vert, bleu, alpha */
} Format;
enum { RGB565 = 1, RGB555 = 0, BGR555 = 3, RGB24 = 6, BGR24, XRGB, XBGR, ARGB, ABGR, INDEX = 16, FORMATS, ARGB1555 = 4, ARGB4444 = 5 };
static const Format formats[FORMATS] = {
	{"RGB 555", 15, {0x7c00, 0x3e0, 0x1f, 0}}, {"RGB 565", 16, {0xf800, 0x7e0, 0x1f, 0}},
	{"BGR 565", 16, {0x1f, 0x7e0, 0xf800, 0}}, {"BGR 555", 15, {0x1f, 0x3e0, 0x7c00, 0}},
	{"ARGB 1555", 16, {0x7c00, 0x3e0, 0x1f, 0x8000}}, {"ARGB 4444", 16, {0xf00, 0xf0, 0xf, 0xf000}},
	{"RGB 24 bits", 24, {0xff, 0xff00, 0xff0000, 0}}, {"BGR 24 bits", 24, {0xff0000, 0xff00, 0xff, 0}},
	{"XRGB 32 bits", 32, {0xff0000, 0xff00, 0xff, 0}}, {"XBGR 32 bits", 32, {0xff, 0xff00, 0xff0000, 0}},
	{"ARGB 32 bits", 32, {0xff0000, 0xff00, 0xff, 0xff000000}}, {"ABGR 32 bits", 32, {0xff, 0xff00, 0xff0000, 0xff000000}},
	{"RGBA 32 bits", 32, {0xff000000, 0xff0000, 0xff00, 0xff}}, {"BGRA 32 bits", 32, {0xff00, 0xff0000, 0xff000000, 0xff}},
	{"RGBA 4444", 16, {0xf000, 0xf00, 0xf0, 0xf}}, {"RGBA 5551", 16, {0xf800, 0x7c0, 0x3e, 1}},
	{"8 bits", 8, {0, 0, 0, 0}}};

static int first_bit(u32 mask) { int n = 0; while(!(mask & 1)) mask >>= 1, n++; return n; }
static int bit_count(u32 mask) { int n = 0; for(; mask; mask >>= 1) n += mask & 1; return n; }
static u32 get(const u8* p, int bytes) {
	return bytes == 1 ? *p : bytes == 2 ? *(const u16*)p : bytes == 3 ? p[0] | p[1] << 8 | p[2] << 16 : *(const u32*)p;
}
/* Une valeur de n bits répartie de 0 à 255 : ce qui est opaque doit le rester */
static int spread_out(int v, int n) { return v * 255 / ((1 << n) - 1); }
/* Ce que devient un point. Les bits de poids fort d'une couleur sont gardés, l'alpha est réparti de 0 à 255 ; de 565 vers 32 bits
 * avec alpha, sans couleur transparente, SDL répartit aussi les couleurs (jusqu'à 254 pour le vert, calculé en deux morceaux). */
static u32 model(u32 pixel, const Format* from, const Format* to, int key, int swap) {
	int i, spread = from == &formats[RGB565] && to->bits == 32 && to->mask[3] && !key;
	u32 r = 0, c[4];
	for(i = 0; i < 4; i++) {
		int n = bit_count(from->mask[i]);
		if(!n) c[i] = 255; /* pas d'alpha : opaque */
		else {
			c[i] = (pixel & from->mask[i]) >> first_bit(from->mask[i]);
			if(i == 3) c[i] = spread_out(c[i], n);
			else if(!spread) c[i] <<= 8 - n;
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
/* Une composante d'un point, sur 8 bits */
static int part(u32 pixel, u32 mask) { return mask ? (pixel & mask) >> first_bit(mask) << (8 - bit_count(mask)) : 0; }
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
	out(2, " points convertis entre 16 formats, et vers 8 bits : ");
	if(bad) {
		out(2, "FAUX, ");
		outu(2, bad, 0);
		out(2, " points\n");
	} else out(2, "ok\n");
	out(2, around ? "points autour des images : FAUX\n" : "points autour des images : ok\n");
}
/* Images de 8 bits et de 1 bit, dont les points sont des numéros dans une palette. Vers 8 bits, la palette d'arrivée est la même, ou
 * les mêmes couleurs dans un autre ordre. */
static void indexed(void) {
	int bits, t, same, key, alpha, x, y, i, total = 0;
	u32 bad = 0, around = 0;
	SDL_Color colors[256], others[256];
	for(i = 0; i < 256; i++) {
		colors[i].r = i;
		colors[i].g = i * 7;
		colors[i].b = 255 - i;
		others[i ^ 0x5a] = colors[i];
	}
	for(bits = 8; bits > 0; bits -= 7)
		for(t = 0; t < FORMATS; t++)
			for(same = 0; same < (t == INDEX ? 2 : 1); same++)
				for(key = 0; key < 2; key++)
					for(alpha = 0; alpha < (t == INDEX ? 1 : 2); alpha++) {
						int sx = bits == 8 ? rnd() % 5 : 0, dx = rnd() % 19, w = 1 + rnd() % (W - 20);
						SDL_Surface *s = SDL_CreateRGBSurface(SDL_SWSURFACE, W, H, bits, 0, 0, 0, 0), *d = create(t, W, H), *before = create(t, W, H);
						int to = d->format->BytesPerPixel;
						SDL_Rect r = {sx, 0, w, H}, r2 = {dx, 0, 0, 0};
						for(y = 0; y < s->pitch * H; y++) ((u8*)s->pixels)[y] = rnd() >> 8;
						for(y = 0; y < d->pitch * H; y++) ((u8*)before->pixels)[y] = ((u8*)d->pixels)[y] = rnd() >> 8;
						SDL_SetColors(s, colors, 0, bits == 8 ? 256 : 2);
						if(t == INDEX) SDL_SetColors(d, same ? colors : others, 0, 256);
						SDL_SetAlpha(s, alpha ? SDL_SRCALPHA : 0, alpha ? 100 : SDL_ALPHA_OPAQUE);
						if(key) SDL_SetColorKey(s, SDL_SRCCOLORKEY, 1);
						if(key && bits == 8)
							for(x = 0; x < W; x += 3) ((u8*)s->pixels)[s->pitch + x] = 1;
						SDL_BlitSurface(s, &r, d, &r2);
						for(y = 0; y < H; y++)
							for(x = 0; x < W; x++) {
								const u8* line = (u8*)s->pixels + y * s->pitch;
								u32 got = get((u8*)d->pixels + y * d->pitch + x * to, to), old = get((u8*)before->pixels + y * d->pitch + x * to, to);
								int p = x - dx + sx;
								SDL_Color c;
								if(x < dx || x >= dx + w) {
									around += got != old;
									continue;
								}
								p = bits == 8 ? line[p] : line[p >> 3] >> (7 - (p & 7)) & 1;
								total++;
								c = colors[p];
								if(key && p == 1) bad += got != old;
								else if(t == INDEX) bad += got != (same ? p : p ^ 0x5a);
								else if(!alpha) bad += got != SDL_MapRGB(d->format, c.r, c.g, c.b);
								else for(i = 0; i < 3; i++) {
									int mask = formats[t].mask[i], from = part(old, mask), v = i == 0 ? c.r : i == 1 ? c.g : c.b;
									bad += abs(from + (v - from) * 100 / 255 - part(got, mask)) > (512 >> bit_count(mask)) + 9;
								}
							}
						SDL_FreeSurface(s);
						SDL_FreeSurface(d);
						SDL_FreeSurface(before);
						SDL_Delay(1);
					}
	outu(2, total, 0);
	out(2, " points de 8 bits et de 1 bit, vers 16 formats et deux palettes : ");
	if(bad) {
		out(2, "FAUX, ");
		outu(2, bad, 0);
		out(2, " points\n");
	} else out(2, "ok\n");
	out(2, around ? "points autour des images : FAUX\n" : "points autour des images : ok\n");
}
/* De grandes images vers une surface de la largeur de l'écran, à une place au hasard : leurs rangées contiennent des lignes de cache
 * entières, que le MXU convertit. Les points qui les entourent ne doivent pas changer. */
static void wide(void) {
	static const u8 from[] = {RGB555, BGR555, RGB24, BGR24, XRGB, XBGR, ARGB, ABGR, INDEX, INDEX};
	SDL_Color colors[256];
	int n, x, y, i, total = 0;
	u32 bad = 0, around = 0;
	for(n = 0; n < 60; n++) {
		int f = from[n % 10], w = 1 + rnd() % 320, h = 1 + rnd() % 50, dx = rnd() % (321 - w), dy = rnd() % 4, sx = rnd() % 5;
		SDL_Surface *s = create(f, w + sx + rnd() % 9, h), *d = create(RGB565, 320, 54);
		SDL_Rect r = {sx, 0, w, h}, r2 = {dx, dy, 0, 0};
		int bytes = s->format->BytesPerPixel;
		if(n % 3) r2.x = dx &= n & 1 ? ~1 : ~15;
		for(i = 0; i < 256; i++) colors[i].r = rnd() >> 8, colors[i].g = rnd() >> 8, colors[i].b = rnd() >> 8;
		if(f == INDEX) SDL_SetColors(s, colors, 0, 256);
		for(i = 0; i < s->pitch * h; i++) ((u8*)s->pixels)[i] = rnd() >> 8;
		for(i = 0; i < 320 * 54; i++) ((u16*)d->pixels)[i] = i * 77;
		SDL_SetAlpha(s, 0, SDL_ALPHA_OPAQUE);
		SDL_BlitSurface(s, &r, d, &r2);
		for(y = i = 0; y < 54; y++)
			for(x = 0; x < 320; x++, i++) {
				u32 got = ((u16*)d->pixels)[i], p;
				if(x < dx || x >= dx + w || y < dy || y >= dy + h) {
					around += got != (u16)(i * 77);
					continue;
				}
				p = get((u8*)s->pixels + (y - dy) * s->pitch + (x - dx + sx) * bytes, bytes);
				total++;
				bad += got != (f == INDEX ? SDL_MapRGB(d->format, colors[p].r, colors[p].g, colors[p].b) : model(p, &formats[f], &formats[RGB565], 0, 0));
			}
		SDL_FreeSurface(s);
		SDL_FreeSurface(d);
		SDL_Delay(1);
	}
	outu(2, total, 0);
	out(2, " points de grandes images vers le format de l'ecran : ");
	if(bad) {
		out(2, "FAUX, ");
		outu(2, bad, 0);
		out(2, " points\n");
	} else out(2, "ok\n");
	out(2, around ? "points autour des images : FAUX\n" : "points autour des images : ok\n");
}
/* Copies avec transparence. SDL a plusieurs façons d'arrondir, et réduit parfois l'alpha à 5 bits : un point est juste s'il est à
 * moins de deux niveaux de couleur, plus 9 niveaux sur 255. */
static void blend(void) {
	int f, t, key, x, y, i, total = 0;
	u32 bad = 0, alphas = 0, opaque = 0, around = 0;
	SDL_Color colors[256];
	for(i = 0; i < 256; i++) colors[i].r = i, colors[i].g = i * 7, colors[i].b = 255 - i;
	for(f = 0; f < FORMATS; f++)
		for(t = 0; t < INDEX; t++)
			for(key = 0; key < 2; key++) {
				const Format *a = &formats[f], *b = &formats[t];
				int sx = rnd() % 5, dx = rnd() % 19, w = 1 + rnd() % (W - 20), alpha = rnd() % 4 ? rnd() & 255 : 128;
				SDL_Surface *s = create(f, W, H), *d = create(t, W, H), *before = create(t, W, H);
				int from = s->format->BytesPerPixel, to = d->format->BytesPerPixel;
				SDL_Rect r = {sx, 0, w, H}, r2 = {dx, 0, 0, 0};
				u32 color = 0;
				if(key && a->mask[3]) key = 2; /* avec un alpha par point, la couleur transparente ne sert pas */
				for(y = 0; y < s->pitch * H; y++) ((u8*)s->pixels)[y] = rnd() >> 8;
				for(y = 0; y < d->pitch * H; y++) ((u8*)before->pixels)[y] = ((u8*)d->pixels)[y] = rnd() >> 8;
				if(a->mask[3]) /* un point transparent sur quatre, un point opaque sur quatre */
					for(x = 0; x < W * H; x++) {
						int what = rnd() & 3;
						u8* p = (u8*)s->pixels + x / W * s->pitch + x % W * from;
						u32 v = get(p, from);
						if(what == 0) v &= ~a->mask[3];
						if(what == 1) v |= a->mask[3];
						memcpy(p, &v, from);
					}
				if(f == INDEX) SDL_SetColors(s, colors, 0, 256);
				SDL_SetAlpha(s, SDL_SRCALPHA, alpha);
				if(key == 1) {
					color = get((u8*)s->pixels + s->pitch + sx * from, from);
					for(x = 0; x < W; x += 3) memcpy((u8*)s->pixels + 2 * s->pitch + x * from, (u8*)s->pixels + s->pitch + sx * from, from);
					SDL_SetColorKey(s, SDL_SRCCOLORKEY, color);
				}
				SDL_BlitSurface(s, &r, d, &r2);
				for(y = 0; y < H; y++)
					for(x = 0; x < W; x++) {
						u32 got = get((u8*)d->pixels + y * d->pitch + x * to, to), old = get((u8*)before->pixels + y * d->pitch + x * to, to), p;
						if(x < dx || x >= dx + w) {
							around += got != old;
							continue;
						}
						p = get((u8*)s->pixels + y * s->pitch + (x - dx + sx) * from, from);
						total++;
						if(a->mask[3]) alpha = spread_out((p & a->mask[3]) >> first_bit(a->mask[3]), bit_count(a->mask[3]));
						if(!alpha || (key == 1 && p == color)) {
							bad += got != old;
							continue;
						}
						for(i = 0; i < 3; i++) {
							int v = f == INDEX ? (i == 0 ? colors[p].r : i == 1 ? colors[p].g : colors[p].b) : part(p, a->mask[i]);
							int error = part(old, b->mask[i]) + (v - part(old, b->mask[i])) * alpha / 255 - part(got, b->mask[i]);
							if(error < 0) error = -error;
							if(error > (512 >> bit_count(b->mask[i])) + 9) break;
						}
						bad += i < 3;
						/* L'alpha de la destination : opaque si l'image a le même partout, sinon gardé */
						if(b->mask[3]) alphas += (got & b->mask[3]) != (a->mask[3] ? old & b->mask[3] : b->mask[3]);
						/* Un point opaque de 16 bits ou de 32 bits (ARGB, ABGR) remplace celui de l'écran */
						if((f == ARGB || f == ABGR || (a->bits == 16 && a->mask[3])) && t == RGB565 && alpha == 255) opaque += got != model(p, a, b, 0, 0);
					}
				SDL_FreeSurface(s);
				SDL_FreeSurface(d);
				SDL_FreeSurface(before);
				SDL_Delay(1);
			}
	outu(2, total, 0);
	out(2, " points avec transparence, de 17 formats vers 16 : ");
	if(bad) {
		out(2, "FAUX, ");
		outu(2, bad, 0);
		out(2, " points\n");
	} else out(2, "ok\n");
	out(2, around ? "points autour des images : FAUX\n" : "points autour des images : ok\n");
	out(2, alphas ? "alpha de l'image d'arrivee : FAUX\n" : "alpha de l'image d'arrivee : ok\n");
	out(2, opaque ? "points opaques recopies tels quels : FAUX\n" : "points opaques recopies tels quels : ok\n");
}
/* Images à alpha par point vers un écran de 8 bits, dont la palette n'a rien de régulier : un point transparent ne change pas l'écran, un
 * point opaque donne la même couleur que la copie sans transparence. */
static void on_palette(void) {
	int f, x, y, i;
	u32 clear = 0, solid = 0;
	SDL_Color colors[256];
	for(i = 0; i < 256; i++) colors[i].r = i, colors[i].g = i * 7, colors[i].b = 255 - i;
	for(f = 0; f < INDEX; f++) if(formats[f].mask[3]) {
		u32 mask = formats[f].mask[3];
		SDL_Surface *s = create(f, W, H), *d = create(INDEX, W, H), *plain = create(INDEX, W, H), *before = create(INDEX, W, H);
		int from = s->format->BytesPerPixel;
		for(y = 0; y < s->pitch * H; y++) ((u8*)s->pixels)[y] = rnd() >> 8;
		for(x = 0; x < W * H; x++) {
			u8* p = (u8*)s->pixels + x / W * s->pitch + x % W * from;
			u32 v = get(p, from);
			v = x % 3 == 0 ? v & ~mask : x % 3 == 1 ? v | mask : v;
			memcpy(p, &v, from);
		}
		for(y = 0; y < d->pitch * H; y++) ((u8*)before->pixels)[y] = ((u8*)d->pixels)[y] = rnd() >> 8;
		SDL_SetColors(d, colors, 0, 256);
		SDL_SetColors(plain, colors, 0, 256);
		SDL_SetAlpha(s, SDL_SRCALPHA, 255);
		SDL_BlitSurface(s, NULL, d, NULL);
		SDL_SetAlpha(s, 0, 255);
		SDL_BlitSurface(s, NULL, plain, NULL);
		for(x = 0; x < W * H; x++) {
			int at = x / W * d->pitch + x % W;
			if(x % 3 == 0) clear += ((u8*)d->pixels)[at] != ((u8*)before->pixels)[at];
			if(x % 3 == 1) solid += ((u8*)d->pixels)[at] != ((u8*)plain->pixels)[at];
		}
		SDL_FreeSurface(s);
		SDL_FreeSurface(d);
		SDL_FreeSurface(plain);
		SDL_FreeSurface(before);
		SDL_Delay(1);
	}
	out(2, clear ? "vers 8 bits, points transparents : FAUX\n" : "vers 8 bits, points transparents : ok\n");
	out(2, solid ? "vers 8 bits, points opaques : FAUX\n" : "vers 8 bits, points opaques : ok\n");
}
/* Transparence de l'image entière, avec ou sans couleur transparente, vers un écran de 8 bits et sa palette 3-3-2 */
static void to_palette(void) {
	int f, key, x, i, alpha, total = 0;
	u32 bad = 0;
	for(f = 0; f < INDEX; f++) if(!formats[f].mask[3])
		for(key = 0; key < 2; key++)
			for(alpha = 1; alpha < 255; alpha += 23) {
				SDL_Surface *s = create(f, W, H), *d = create(INDEX, W, H), *before = create(INDEX, W, H);
				int from = s->format->BytesPerPixel;
				u32 color;
				for(x = 0; x < s->pitch * H; x++) ((u8*)s->pixels)[x] = rnd() >> 8;
				for(x = 0; x < d->pitch * H; x++) ((u8*)before->pixels)[x] = ((u8*)d->pixels)[x] = rnd() >> 8;
				color = get(s->pixels, from);
				for(x = 0; x < W; x += 3) memcpy((u8*)s->pixels + s->pitch + x * from, s->pixels, from);
				palette(d, 0);
				SDL_SetAlpha(s, SDL_SRCALPHA, alpha);
				if(key) SDL_SetColorKey(s, SDL_SRCCOLORKEY, color);
				SDL_BlitSurface(s, NULL, d, NULL);
				for(x = 0; x < W * H; x++) {
					int at = x / W * d->pitch + x % W, got = ((u8*)d->pixels)[at], old = ((u8*)before->pixels)[at];
					u32 p = get((u8*)s->pixels + x / W * s->pitch + x % W * from, from);
					const SDL_Color *c = d->format->palette->colors, *o = &c[old], *g = &c[got];
					total++;
					if(key && p == color) {
						bad += got != old;
						continue;
					}
					for(i = 0; i < 3; i++) {
						int before = i == 0 ? o->r : i == 1 ? o->g : o->b, after = i == 0 ? g->r : i == 1 ? g->g : g->b;
						int error = before + (part(p, formats[f].mask[i]) - before) * alpha / 255 - after;
						if(abs(error) > (i == 2 ? 64 : 32) + 9) break;
					}
					bad += i < 3;
				}
				SDL_FreeSurface(s);
				SDL_FreeSurface(d);
				SDL_FreeSurface(before);
				SDL_Delay(1);
			}
	outu(2, total, 0);
	out(2, " points avec transparence vers une palette : ");
	if(bad) {
		out(2, "FAUX, ");
		outu(2, bad, 0);
		out(2, " points\n");
	} else out(2, "ok\n");
}
/* Une image copiée sur elle-même, comme un décor qui défile : les deux morceaux se recouvrent. */
static void overlap(void) {
	static const int by[][2] = {{0, 8}, {0, -8}, {8, 0}, {-8, 0}, {-1, 0}, {1, 1}};
	int n, x, y;
	u32 bad = 0;
	char name[100];
	SDL_Surface* s;
	for(n = 0; n < 1200; n++) {
		static const int kinds[4] = {INDEX, RGB565, BGR24, XRGB};
		int bytes = 1 + (n & 3), w = 1 + rnd() % (n % 5 ? 90 : 400), h = 1 + rnd() % 12, dx = (int)(rnd() % 25) - 12, dy = n % 3 ? 0 : (int)(rnd() % 7) - 3;
		SDL_Rect r = {13, 3, w, h}, r2 = {13 + dx, 3 + dy, 0, 0};
		u8 *old, *p;
		s = create(kinds[n & 3], w + 26, h + 6);
		for(x = 0; x < s->pitch * s->h; x++) ((u8*)s->pixels)[x] = rnd() >> 8;
		old = malloc(s->pitch * s->h);
		memcpy(old, s->pixels, s->pitch * s->h);
		SDL_BlitSurface(s, &r, s, &r2);
		for(y = 0, p = s->pixels; y < s->h; y++)
			for(x = 0; x < s->pitch; x++, p++) {
				int in = y >= 3 + dy && y < 3 + dy + h && x >= (13 + dx) * bytes && x < (13 + dx + w) * bytes;
				bad += *p != old[(y - (in ? dy : 0)) * s->pitch + x - (in ? dx * bytes : 0)];
			}
		free(old);
		SDL_FreeSurface(s);
		if(n % 100 == 0) SDL_Delay(1);
	}
	out(2, bad ? "1200 images copiees sur elles-memes : FAUX\n" : "1200 images copiees sur elles-memes : ok\n");
	s = create(RGB565, 320, 240);
	for(n = 0; n < 6; n++) {
		SDL_Rect r = {0, 0, 1, 1}, r1 = {by[n][0] < 0 ? -by[n][0] : 0, by[n][1] < 0 ? -by[n][1] : 0, 0, 0}, r2 = {by[n][0] > 0 ? by[n][0] : 0, by[n][1] > 0 ? by[n][1] : 0, 0, 0};
		u32 c;
		r1.w = 320 - abs(by[n][0]);
		r1.h = 240 - abs(by[n][1]);
		SDL_BlitSurface(s, &r, s, &r);
		c = CYC();
		SDL_BlitSurface(s, &r1, s, &r2);
		c = CYC() - c;
		sprintf(name, "image de 320x240 decalee de %d, %d", by[n][0], by[n][1]);
		row(name, c);
		SDL_Delay(1);
	}
	SDL_FreeSurface(s);
}
/* Durée d'une copie d'une image de w x h points. alpha : 0 (sans transparence), sinon celui de l'image entière ; une image qui a un
 * alpha par point a un tiers de points transparents et un tiers de points opaques. */
static void measure(int from, int to, int w, int h, int key, int alpha) {
	SDL_Surface *s = create(from, w, h), *d = create(to, w, h);
	SDL_Rect r = {0, 0, 1, 1}, r2 = {0, 0, 0, 0};
	char name[100];
	u32 c;
	int i;
	for(i = 0; i < s->pitch * h; i++) ((u8*)s->pixels)[i] = rnd() >> 8;
	if(alpha && formats[from].mask[3])
		for(i = 0; i < w * h; i++) {
			int what = rnd() % 3, size = s->format->BytesPerPixel;
			u8* p = (u8*)s->pixels + i * size;
			u32 v = get(p, size);
			if(what == 0) v &= ~formats[from].mask[3];
			if(what == 1) v |= formats[from].mask[3];
			memcpy(p, &v, size);
		}
	SDL_SetAlpha(s, alpha ? SDL_SRCALPHA : 0, alpha ? alpha : SDL_ALPHA_OPAQUE);
	if(key) SDL_SetColorKey(s, SDL_SRCCOLORKEY, 0);
	SDL_BlitSurface(s, &r, d, &r2); /* choix de la fonction */
	c = CYC();
	SDL_BlitSurface(s, NULL, d, NULL);
	c = CYC() - c;
	sprintf(name, "%d x %d, %s -> %s%s%s", w, h, formats[from].name, formats[to].name, !alpha ? "" : formats[from].mask[3] ? ", alpha par point" : ", alpha",
		key ? ", avec une couleur transparente" : "");
	row(name, c);
	SDL_Delay(1);
	SDL_FreeSurface(s);
	SDL_FreeSurface(d);
}
/* Un dessin avec transparence comme ceux des jeux : un disque opaque au bord lissé, dans un carré transparent */
static void disc(int from, int size) {
	SDL_Surface *s = create(from, size, size), *d = create(RGB565, 320, 240);
	SDL_Rect r = {0, 0, 1, 1}, r2 = {33, 20, 0, 0};
	int x, y, bytes = s->format->BytesPerPixel, middle = size * 8 - 8, radius = size * 8;
	char name[100];
	u32 c;
	for(y = 0; y < size; y++)
		for(x = 0; x < size; x++) { /* distances en seizièmes de point */
			int dx = x * 16 - middle, dy = y * 16 - middle, inside = (radius * radius - dx * dx - dy * dy) / (2 * radius) * 16;
			u32 v = SDL_MapRGBA(s->format, x * 4, y * 4, 200, inside < 0 ? 0 : inside > 255 ? 255 : inside);
			memcpy((u8*)s->pixels + y * s->pitch + x * bytes, &v, bytes);
		}
	SDL_BlitSurface(s, &r, d, &r2);
	c = CYC();
	SDL_BlitSurface(s, NULL, d, &r2);
	c = CYC() - c;
	sprintf(name, "disque de %d x %d, %s -> RGB 565", size, size, formats[from].name);
	row(name, c);
	SDL_Delay(1);
	SDL_FreeSurface(s);
	SDL_FreeSurface(d);
}
int main(int argc, char** argv) {
	SDL_Init(SDL_INIT_VIDEO);
	SDL_SetVideoMode(320, 240, 16, SDL_SWSURFACE);
	test();
	blend();
	on_palette();
	to_palette();
	overlap();
	indexed();
	wide();
	measure(BGR24, RGB565, 320, 240, 0, 0);
	measure(RGB24, RGB565, 320, 240, 0, 0);
	measure(XRGB, RGB565, 320, 240, 0, 0);
	measure(ABGR, RGB565, 320, 240, 0, 0);
	measure(RGB555, RGB565, 320, 240, 0, 0);
	measure(RGB565, RGB555, 320, 240, 0, 0);
	measure(RGB24, ARGB, 320, 240, 0, 0);
	measure(ABGR, ARGB, 320, 240, 0, 0);
	measure(XRGB, ARGB, 320, 240, 0, 0);
	measure(RGB565, ARGB, 320, 240, 0, 0);
	measure(RGB565, XRGB, 320, 240, 0, 0);
	measure(BGR24, INDEX, 320, 240, 0, 0);
	measure(BGR24, RGB565, 320, 240, 1, 0);
	measure(XRGB, RGB565, 320, 240, 1, 0);
	measure(BGR24, RGB565, 32, 32, 0, 0);
	measure(BGR24, RGB565, 32, 32, 1, 0);
	measure(BGR24, RGB565, 320, 240, 0, 128);
	measure(BGR24, RGB565, 320, 240, 1, 100);
	measure(XRGB, RGB565, 320, 240, 0, 128);
	measure(ABGR, RGB565, 320, 240, 0, 255);
	measure(ARGB4444, RGB565, 320, 240, 0, 255);
	measure(ARGB1555, RGB565, 320, 240, 0, 255);
	measure(ARGB4444, RGB565, 32, 32, 0, 255);
	measure(ARGB1555, RGB565, 32, 32, 0, 255);
	measure(ARGB, RGB565, 320, 240, 0, 255);
	measure(ARGB, RGB565, 32, 32, 0, 255);
	disc(ARGB, 64);
	disc(ARGB4444, 64);
	disc(ARGB1555, 64);
	disc(ARGB, 16);
	disc(ARGB4444, 16);
	disc(ARGB1555, 16);
	measure(ARGB4444, ARGB, 320, 240, 0, 0);
	measure(ARGB1555, ARGB, 320, 240, 0, 0);
	measure(INDEX, RGB565, 320, 240, 0, 128);
	measure(BGR24, XRGB, 320, 240, 0, 128);
	measure(BGR24, RGB565, 32, 32, 0, 128);
	measure(INDEX, RGB565, 320, 240, 0, 0);
	measure(INDEX, RGB565, 320, 240, 1, 0);
	measure(INDEX, BGR24, 320, 240, 0, 0);
	measure(INDEX, XRGB, 320, 240, 0, 0);
	measure(INDEX, XRGB, 320, 240, 1, 0);
	measure(BGR555, RGB565, 320, 240, 0, 0);
	measure(BGR555, RGB565, 256, 224, 0, 0);
	measure(INDEX, RGB565, 256, 224, 0, 0);
	SDL_Quit();
	return 0;
}
