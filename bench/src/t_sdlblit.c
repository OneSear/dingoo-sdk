/* SDL : pixels produits par chaque sorte de copie, comparés au résultat exact, puis durée d'un sprite de 32x32. */
#include "bench.h"
#include "SDL.h"
extern void heap_reset(void);
enum { KEY = 1, ALPHA = 2, PIXEL_ALPHA = 4, RLE = 8 };
enum { NOISE, DISC, EMPTY, FULL, SHAPES };
static const struct {
	const char* name;
	int bpp, flags;
} kind[] = {
    {"8 bits, opaque", 8, 0},
    {"8 bits, transparente", 8, KEY},
    {"8 bits, alpha", 8, ALPHA},
    {"8 bits, transparente et alpha", 8, KEY | ALPHA},
    {"16 bits, opaque", 16, 0},
    {"16 bits, transparente", 16, KEY},
    {"16 bits, transparente, RLE", 16, KEY | RLE},
    {"16 bits, alpha", 16, ALPHA},
    {"16 bits, transparente et alpha", 16, KEY | ALPHA},
    {"16 bits, transparente et alpha, RLE", 16, KEY | ALPHA | RLE},
    {"32 bits, opaque", 32, 0},
    {"32 bits, transparente", 32, KEY},
    {"32 bits, alpha par pixel", 32, PIXEL_ALPHA},
    {"32 bits, alpha par pixel, RLE", 32, PIXEL_ALPHA | RLE},
};
#define KINDS ((int)(sizeof kind / sizeof *kind))
#define W 160
#define H 100
static u16 screen[W * H] __attribute__((aligned(32))), before[W * H];
static u32 pixels[100 * 64];
static SDL_Color palette[256];

/* Image de w x h pixels. Sa couleur transparente entoure la forme choisie. */
static SDL_Surface* image(int k, int w, int h, int shape, int alpha) {
	const int bpp = kind[k].bpp, flags = kind[k].flags, rle = flags & RLE ? SDL_RLEACCEL : 0;
	const int pitch = w + rnd() % 9;
	const u32 key = rnd() & (bpp == 8 ? 0xFF : bpp == 16 ? 0xFFFF : 0xFFFFFF);
	SDL_Surface* s;
	int x, y;
	for(y = 0; y < h; y++)
		for(x = 0; x < w; x++) {
			int a = 2 * x - w + 1, b = 2 * y - h + 1;
			bool inside = shape == NOISE ? rnd() & 1 : shape == DISC ? a * a + b * b < w * h : shape == FULL;
			u32 v = inside ? rnd() : key;
			if(bpp == 8)
				((u8*)pixels)[y * pitch + x] = v;
			else if(bpp == 16)
				((u16*)pixels)[y * pitch + x] = v;
			else if(flags & PIXEL_ALPHA) /* opaque dans trois pixels sur quatre */
				pixels[y * pitch + x] = (rnd() & 0xFFFFFF) | (!inside ? 0 : v & 3 ? 0xFF000000 : v & 0xFF000000);
			else
				pixels[y * pitch + x] = v & 0xFFFFFF;
		}
	if(bpp == 16)
		s = SDL_CreateRGBSurfaceFrom(pixels, w, h, 16, pitch * 2, 0xF800, 0x07E0, 0x1F, 0);
	else if(bpp == 32)
		s = SDL_CreateRGBSurfaceFrom(pixels, w, h, 32, pitch * 4, 0xFF0000, 0xFF00, 0xFF,
		                             flags & PIXEL_ALPHA ? 0xFF000000 : 0);
	else {
		for(x = 0; x < 256; x++) {
			palette[x].r = rnd();
			palette[x].g = rnd();
			palette[x].b = rnd();
		}
		s = SDL_CreateRGBSurfaceFrom(pixels, w, h, 8, pitch, 0, 0, 0, 0);
		SDL_SetColors(s, palette, 0, 256);
	}
	if(flags & KEY)
		SDL_SetColorKey(s, SDL_SRCCOLORKEY | rle, key);
	if(flags & ALPHA)
		SDL_SetAlpha(s, SDL_SRCALPHA | rle, alpha);
	if(flags & PIXEL_ALPHA)
		SDL_SetAlpha(s, SDL_SRCALPHA | rle, 255);
	return s;
}

/* Écart, en 1/255 de niveau, entre un pixel de l'écran et le mélange exact. Zéro pour une copie sans mélange. */
static int error(u16 got, u16 old, const SDL_Surface* s, u32 v, int k, int alpha) {
	static const u8 shift[3] = {11, 5, 0}, mask[3] = {31, 63, 31};
	int i, worst = 0;
	u16 color;
	if(kind[k].flags & PIXEL_ALPHA)
		alpha = v >> 24;
	else if(!(kind[k].flags & ALPHA))
		alpha = 255;
	if((kind[k].flags & KEY) && v == s->format->colorkey)
		alpha = 0;
	if(kind[k].bpp == 8)
		v = palette[v].r << 16 | palette[v].g << 8 | palette[v].b;
	color = kind[k].bpp == 16 ? v : (v >> 8 & 0xF800) | (v >> 5 & 0x07E0) | (v >> 3 & 0x1F);
	for(i = 0; i < 3; i++) {
		int from = old >> shift[i] & mask[i], to = color >> shift[i] & mask[i];
		int e = (got >> shift[i] & mask[i]) * 255 - (from * (255 - alpha) + to * alpha);
		if(e < 0)
			e = -e;
		if(e > worst)
			worst = e;
	}
	return worst;
}

int main(void) {
	int k, i, x, y;
	u32 c;
	for(k = 0; k < KINDS; k++) {
		int worst = 0;
		u32 sum = 0;
		rs_ = 1234 + k;
		for(i = 0; i < W * H; i++)
			screen[i] = rnd();
		for(i = 0; i < 100; i++) {
			int w = 1 + rnd() % (i & 1 ? 20 : 90), h = 1 + rnd() % (i & 1 ? 20 : 60);
			int alpha = i % 8 ? 1 + rnd() % 254 : 128;
			SDL_Rect from, to;
			SDL_Surface *d, *s;
			int left, top;
			heap_reset();
			d = SDL_CreateRGBSurfaceFrom(screen, W, H, 16, W * 2, 0xF800, 0x07E0, 0x1F, 0);
			s = image(k, w, h, rnd() % SHAPES, alpha);
			from.x = rnd() % w;
			from.y = rnd() % h;
			from.w = 1 + rnd() % (w - from.x);
			from.h = 1 + rnd() % (h - from.y);
			if(i % 4 == 0) {
				from.x = from.y = 0;
				from.w = w;
				from.h = h;
			}
			to.x = left = (int)(rnd() % (W + 60)) - 40;
			to.y = top = (int)(rnd() % (H + 40)) - 30;
			for(x = 0; x < W * H; x++)
				before[x] = screen[x];
			SDL_BlitSurface(s, i % 4 ? &from : 0, d, &to);
			for(y = 0; y < H; y++)
				for(x = 0; x < W; x++) {
					u16 got = screen[y * W + x], old = before[y * W + x];
					int sx = x - left + from.x, sy = y - top + from.y, e;
					if(x < left || y < top || x >= left + from.w || y >= top + from.h)
						e = got == old ? 0 : 1 << 20;
					else {
						const u8* line = (const u8*)pixels + sy * s->pitch;
						u32 v = kind[k].bpp == 8 ? line[sx] : kind[k].bpp == 16 ? ((u16*)line)[sx] : ((u32*)line)[sx];
						e = error(got, old, s, v, k, alpha);
					}
					if(e > worst)
						worst = e;
				}
			sum = sum * 31 + crc(screen, sizeof screen);
		}
		out(1, kind[k].name);
		out(1, " : ");
		outx(1, sum);
		if(worst >> 20)
			out(1, ", pixels modifies hors de l'image\n");
		else {
			out(1, ", ecart maximal de ");
			outu(1, worst * 100 / 255, 0);
			out(1, " centiemes de niveau\n");
		}
	}
	for(k = 0; k < KINDS; k++) {
		SDL_Surface *d, *s;
		SDL_Rect to;
		rs_ = 99;
		heap_reset();
		d = SDL_CreateRGBSurfaceFrom(screen, W, H, 16, W * 2, 0xF800, 0x07E0, 0x1F, 0);
		s = image(k, 32, 32, DISC, 100);
		WARMRUN(c, (to.x = 101, to.y = 50, SDL_BlitSurface(s, 0, d, &to)));
		row(kind[k].name, c);
	}
	return 0;
}
