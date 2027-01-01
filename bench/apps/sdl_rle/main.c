/* Images que SDL garde par suites de points (SDL_RLEACCEL) : des copies au hasard, comparées aux mêmes copies sans ce réglage. Tous les
 * formats de 8 à 32 bits, avec une couleur transparente, l'alpha de l'image ou celui de chaque point, et une partie de l'image ou de
 * la destination seulement. Puis le mélange à moitié de points de 15 bits dont le bit inutilisé est mis, et la durée des copies de
 * dessins comme ceux des jeux, avec et sans ce réglage. */
#include "bench.h"
#include "memoire.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	const char* name;
	int bits;
	u32 mask[4]; /* rouge, vert, bleu, alpha */
} Format;
enum { INDEX, RGB565, RGB555, BGR565, RGB24, XRGB, XBGR, ARGB, ABGR, ARGB4444, ARGB1555, FORMATS };
static const Format formats[FORMATS] = {
	{"8 bits", 8, {0, 0, 0, 0}},
	{"RGB 565", 16, {0xf800, 0x7e0, 0x1f, 0}}, {"RGB 555", 15, {0x7c00, 0x3e0, 0x1f, 0}}, {"BGR 565", 16, {0x1f, 0x7e0, 0xf800, 0}},
	{"RGB 24 bits", 24, {0xff0000, 0xff00, 0xff, 0}},
	{"XRGB 32 bits", 32, {0xff0000, 0xff00, 0xff, 0}}, {"XBGR 32 bits", 32, {0xff, 0xff00, 0xff0000, 0}},
	{"ARGB 32 bits", 32, {0xff0000, 0xff00, 0xff, 0xff000000}}, {"ABGR 32 bits", 32, {0xff, 0xff00, 0xff0000, 0xff000000}},
	{"ARGB 4444", 16, {0xf00, 0xf0, 0xf, 0xf000}}, {"ARGB 1555", 16, {0x7c00, 0x3e0, 0x1f, 0x8000}}};
enum { KEY = 1, ALPHA = 2 };

static u32 below(u32 n) { return rnd() % n; }
static void check(const char* what, int ok) {
	out(2, what);
	out(2, ok ? " : ok\n" : " : FAUX\n");
}
static SDL_Surface* create(int f, int w, int h) {
	const Format* a = &formats[f];
	SDL_Surface* s = SDL_CreateRGBSurface(SDL_SWSURFACE, w, h, a->bits, a->mask[0], a->mask[1], a->mask[2], a->mask[3]);
	if(f == INDEX) {
		SDL_Color c[256];
		int i;
		for(i = 0; i < 256; i++) c[i].r = i * 7, c[i].g = (i * 29) ^ 64, c[i].b = i * 61 + 3, c[i].unused = 0;
		SDL_SetColors(s, c, 0, 256);
	}
	return s;
}
static u32 get(const u8* p, int bytes) {
	return bytes == 1 ? *p : bytes == 2 ? *(const u16*)p : bytes == 3 ? p[0] | p[1] << 8 | p[2] << 16 : *(const u32*)p;
}
/* Des suites de points transparents, opaques, ou au hasard */
static void fill(SDL_Surface* s, int f, u32 key) {
	int bytes = s->format->BytesPerPixel, y, n = 0, kind = 0;
	for(y = 0; y < s->h; y++) {
		u8 *p = (u8*)s->pixels + y * s->pitch, *end = p + s->w * bytes;
		for(; p < end; p += bytes) {
			u32 v = rnd();
			if(--n < 0) n = below(4) ? below(8) : below(400), kind = below(3);
			if(!formats[f].mask[3]) v = kind == 0 ? key : v;
			else if(kind == 0) v &= ~formats[f].mask[3];
			else if(kind == 1) v |= formats[f].mask[3];
			memcpy(p, &v, bytes);
		}
	}
}
/* La plus grande différence entre les couleurs de deux images, de 0 à 255 */
static int difference(const SDL_Surface* a, const SDL_Surface* b) {
	int bytes = a->format->BytesPerPixel, x, y, i, worst = 0;
	for(y = 0; y < a->h; y++) {
		const u8 *p = (const u8*)a->pixels + y * a->pitch, *q = (const u8*)b->pixels + y * b->pitch;
		if(!memcmp(p, q, a->w * bytes)) continue;
		for(x = 0; x < a->w; x++, p += bytes, q += bytes) {
			u8 c[4], d[4];
			if(get(p, bytes) == get(q, bytes)) continue;
			SDL_GetRGBA(get(p, bytes), a->format, c, c + 1, c + 2, c + 3);
			SDL_GetRGBA(get(q, bytes), b->format, d, d + 1, d + 2, d + 3);
			for(i = 0; i < 4; i++)
				if(abs(c[i] - d[i]) > worst) worst = abs(c[i] - d[i]);
		}
	}
	return worst;
}
/* Ce que SDL perd avec ce réglage : le mélange des points de 16 bits se fait alors avec 32 niveaux au lieu de 256, ce qui change une
 * couleur de deux niveaux au plus, et celui des points de 24 et 32 bits est arrondi autrement. */
static int allowed(int to, int how) {
	return !(how & ALPHA) ? 0 : formats[to].bits >= 24 ? 3 : 17;
}
static void compare(void) {
	static const char* const names[4] = {"sans transparence", "avec une couleur transparente", "avec de l'alpha", "avec les deux"};
	int n, k, how, wrong = 0, places = 0, kept = 0, worst[4] = {0, 0, 0, 0};
	char text[120];
	for(n = 0; n < 2400; n++) {
		int from = below(FORMATS), to = below(FORMATS), wide = below(12) == 0;
		int w = 1 + below(wide ? 600 : 60), h = 1 + below(12), d;
		SDL_Surface *s = create(from, w, h), *r, *a = create(to, 1 + below(wide ? 600 : 80), 1 + below(20)), *b;
		u32 key = rnd() & ~formats[from].mask[3], alpha = below(3) ? below(256) : 128;
		how = below(4);
		if(formats[from].bits < 32) key &= (1 << formats[from].bits) - 1;
		fill(s, from, key);
		fill(a, to, 5);
		r = SDL_ConvertSurface(s, s->format, SDL_SWSURFACE);
		b = SDL_ConvertSurface(a, a->format, SDL_SWSURFACE);
		memcpy(r->pixels, s->pixels, h * s->pitch);
		memcpy(b->pixels, a->pixels, a->h * a->pitch);
		SDL_SetAlpha(s, how & ALPHA ? SDL_SRCALPHA : 0, how & ALPHA ? alpha : 255);
		SDL_SetAlpha(r, (how & ALPHA ? SDL_SRCALPHA : 0) | SDL_RLEACCEL, how & ALPHA ? alpha : 255);
		if(how & KEY) {
			SDL_SetColorKey(s, SDL_SRCCOLORKEY, key);
			SDL_SetColorKey(r, SDL_SRCCOLORKEY | SDL_RLEACCEL, key);
		}
		for(k = 0; k < 3; k++) {
			SDL_Rect part, at, at2, clip;
			if(below(2)) {
				clip.x = below(a->w), clip.y = below(a->h), clip.w = 1 + below(a->w), clip.h = 1 + below(a->h);
				SDL_SetClipRect(a, &clip), SDL_SetClipRect(b, &clip);
			} else SDL_SetClipRect(a, NULL), SDL_SetClipRect(b, NULL);
			part.x = below(4) ? 0 : below(w), part.y = below(4) ? 0 : below(h);
			part.w = below(4) ? w : 1 + below(w), part.h = below(4) ? h : 1 + below(h);
			at.x = (int)below(a->w + w) - w, at.y = (int)below(a->h + h) - h;
			at2 = at;
			SDL_BlitSurface(s, &part, a, &at);
			SDL_BlitSurface(r, &part, b, &at2);
			places += at.x != at2.x || at.y != at2.y || at.w != at2.w || at.h != at2.h;
		}
		d = difference(a, b);
		if(d > worst[how]) worst[how] = d;
		if(d > allowed(to, how)) {
			if(wrong++ < 5) {
				sprintf(text, "  %s -> %s, %s : ecart de %d\n", formats[from].name, formats[to].name, names[how], d);
				out(2, text);
			}
		}
		/* L'image redevient ordinaire : rien ne doit y manquer si chaque point n'a pas son alpha */
		SDL_LockSurface(r);
		if(!(how & ALPHA && formats[from].mask[3]) && !(how & KEY && formats[from].mask[3])) kept += difference(s, r) != 0;
		SDL_UnlockSurface(r);
		SDL_FreeSurface(s), SDL_FreeSurface(r), SDL_FreeSurface(a), SDL_FreeSurface(b);
		if(n % 100 == 0) SDL_Delay(1);
	}
	check("2400 images copiees trois fois, comme sans SDL_RLEACCEL", !wrong);
	check("partie copiee", !places);
	check("images retrouvees", !kept);
	for(how = 0; how < 4; how++) {
		sprintf(text, "%s : ecart de %d sur 255 au plus\n", names[how], worst[how]);
		out(2, text);
	}
}
/* Mélange à moitié en 15 bits : le bit inutilisé ne doit pas passer dans le rouge */
static void half(int rle) {
	SDL_Surface *s = create(RGB555, 96, 64), *d = create(RGB555, 96, 64);
	u16 *p = s->pixels, *q = d->pixels, old[96 * 64];
	int i, n = s->pitch / 2 * 64, wrong = 0;
	for(i = 0; i < n; i++) p[i] = rnd() >> 8, old[i] = q[i] = rnd() >> 8;
	SDL_SetAlpha(s, SDL_SRCALPHA | (rle ? SDL_RLEACCEL : 0), 128);
	if(rle) SDL_SetColorKey(s, SDL_SRCCOLORKEY | SDL_RLEACCEL, p[0] = 0x1234);
	SDL_BlitSurface(s, NULL, d, NULL);
	SDL_LockSurface(s);
	for(p = s->pixels, i = 0; i < n; i++) {
		u32 a = p[i], b = old[i], c = 0, k;
		for(k = 0; k < 15; k += 5) c |= ((a >> k & 31) + (b >> k & 31)) >> 1 << k;
		if(rle && a == 0x1234) c = b & 0x7fff;
		wrong += (q[i] & 0x7fff) != c;
	}
	SDL_UnlockSurface(s);
	check(rle ? "melange a moitie en 15 bits, SDL_RLEACCEL" : "melange a moitie en 15 bits", !wrong);
	SDL_FreeSurface(s), SDL_FreeSurface(d);
}
/* Un disque au bord lissé dans un carré transparent, copié deux fois sur une image au format de l'écran : la première copie met l'image
 * par suites. Chaque copie est entière : SDL renonce aux suites dès qu'on lui demande moins de la moitié d'une image. */
static void disc(int from, int size, int alpha, int rle) {
	SDL_Surface *s = create(from, size, size), *d = create(RGB565, 320, 240);
	SDL_Rect r2 = {33, 20, 0, 0};
	int x, y, bytes = s->format->BytesPerPixel, middle = size * 8 - 8, radius = size * 8;
	char name[120];
	u32 c, c2;
	for(y = 0; y < size; y++)
		for(x = 0; x < size; x++) { /* distances en seizièmes de point */
			int dx = x * 16 - middle, dy = y * 16 - middle, inside = (radius * radius - dx * dx - dy * dy) / (2 * radius) * 16;
			u32 v = SDL_MapRGBA(s->format, x * 4, y * 4, 200, inside < 0 ? 0 : inside > 255 ? 255 : inside);
			if(!formats[from].mask[3] && inside < 0) v = 0;
			memcpy((u8*)s->pixels + y * s->pitch + x * bytes, &v, bytes);
		}
	if(alpha < 255 || formats[from].mask[3]) SDL_SetAlpha(s, SDL_SRCALPHA | (rle ? SDL_RLEACCEL : 0), alpha);
	if(!formats[from].mask[3]) SDL_SetColorKey(s, SDL_SRCCOLORKEY | (rle ? SDL_RLEACCEL : 0), 0);
	c = CYC();
	SDL_BlitSurface(s, NULL, d, &r2);
	c = CYC() - c;
	c2 = CYC();
	SDL_BlitSurface(s, NULL, d, &r2);
	c2 = CYC() - c2;
	sprintf(name, "disque de %d x %d, %s%s%s", size, size, formats[from].name, formats[from].mask[3] ? ", alpha par point" : alpha == 128 ? ", a moitie" : alpha < 255 ? ", alpha" : "", rle ? ", SDL_RLEACCEL" : "");
	row(name, c2);
	if(rle) {
		strcat(name, " (premiere copie)");
		row(name, c);
	}
	SDL_Delay(1);
	SDL_FreeSurface(s), SDL_FreeSurface(d);
}
int main(int argc, char** argv) {
	static const struct { int from, size, alpha; } draws[] = {
		{INDEX, 32, 255}, {RGB565, 32, 255}, {RGB565, 32, 100}, {RGB565, 32, 128}, {ARGB, 32, 255},
		{RGB565, 128, 255}, {RGB565, 128, 100}, {ARGB, 128, 255}};
	u32 before;
	int i;
	SDL_Init(SDL_INIT_VIDEO);
	SDL_SetVideoMode(320, 240, 16, SDL_SWSURFACE);
	before = memory();
	compare();
	half(0);
	half(1);
	for(i = 0; i < 8; i++) {
		disc(draws[i].from, draws[i].size, draws[i].alpha, 0);
		disc(draws[i].from, draws[i].size, draws[i].alpha, 1);
	}
	check("memoire rendue", memory() == before);
	SDL_Quit();
	return 0;
}
