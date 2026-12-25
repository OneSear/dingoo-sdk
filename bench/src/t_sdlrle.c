/* SDL : une surface SDL_RLEACCEL, dessinée en entier ou par morceaux puis modifiée, donne-t-elle la même image que sans
 * cette option ? */
#include "bench.h"
#include "SDL.h"
extern void heap_reset(void);
#define W 60
#define H 40
static u16 screen[2][100 * 80] __attribute__((aligned(32)));
static const struct {
	const char* name;
	int bpp, alpha; /* -1 : transparence de chaque pixel */
} kind[] = {
    {"8 bits, transparente", 8, 0},
    {"16 bits, transparente", 16, 0},
    {"16 bits, transparente et alpha 100", 16, 100},
    {"16 bits, transparente et alpha 128", 16, 128},
    {"32 bits, alpha par pixel", 32, -1},
};
static u32 key(int bpp) { return bpp == 8 ? 5 : 0xF81F; }

static SDL_Surface* create(int bpp) {
	SDL_Color c[256];
	SDL_Surface* s;
	int i;
	if(bpp == 32)
		return SDL_CreateRGBSurface(SDL_SWSURFACE, W, H, 32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000);
	if(bpp == 16)
		return SDL_CreateRGBSurface(SDL_SWSURFACE, W, H, 16, 0xF800, 0x07E0, 0x1F, 0);
	for(i = 0; i < 256; i++) {
		c[i].r = i * 7;
		c[i].g = i * 3;
		c[i].b = i;
	}
	s = SDL_CreateRGBSurface(SDL_SWSURFACE, W, H, 8, 0, 0, 0, 0);
	SDL_SetColors(s, c, 0, 256);
	return s;
}

/* Même contenu dans les deux surfaces : des cases opaques et des cases transparentes */
static void fill(SDL_Surface** s, int bpp) {
	int x, y, i;
	SDL_LockSurface(s[0]);
	SDL_LockSurface(s[1]);
	for(y = 0; y < H; y++)
		for(x = 0; x < W; x++) {
			bool hole = (x / 7 + y / 5) & 1;
			u32 v = rnd();
			if(bpp == 32) /* ce que garde une surface RLE : 5 bits par couleur et 4 de transparence */
				v = hole ? v & 0xF8F8F8 : (v & 0xF8F8F8) | ((x ^ y) & 3 ? 0xFF000000 : v & 0xF0000000);
			else
				v = hole ? key(bpp) : v & 0xFFDF;
			for(i = 0; i < 2; i++) {
				u8* line = (u8*)s[i]->pixels + y * s[i]->pitch;
				if(bpp == 8)
					line[x] = v;
				else if(bpp == 16)
					((u16*)line)[x] = v;
				else
					((u32*)line)[x] = v;
			}
		}
	SDL_UnlockSurface(s[0]);
	SDL_UnlockSurface(s[1]);
}

/* Plus grand écart entre les deux images, en niveaux de rouge, de vert ou de bleu */
static int gap(void) {
	static const u8 shift[3] = {11, 5, 0}, mask[3] = {31, 63, 31};
	int i, c, worst = 0;
	for(i = 0; i < 100 * 80; i++)
		for(c = 0; c < 3; c++) {
			int e = (screen[0][i] >> shift[c] & mask[c]) - (screen[1][i] >> shift[c] & mask[c]);
			if(e < 0)
				e = -e;
			if(e > worst)
				worst = e;
		}
	return worst;
}

int main(void) {
	u32 k, n, i, j, bad;
	for(k = 0; k < sizeof kind / sizeof *kind; k++) {
		const int bpp = kind[k].bpp;
		int worst = 0, e;
		for(n = bad = 0; n < 40; n++) {
			SDL_Surface *s[2], *d[2];
			heap_reset();
			for(i = 0; i < 2; i++) {
				d[i] = SDL_CreateRGBSurfaceFrom(screen[i], 100, 80, 16, 200, 0xF800, 0x07E0, 0x1F, 0);
				SDL_FillRect(d[i], 0, 0x1234 + n * 77);
				s[i] = create(bpp);
			}
			fill(s, bpp);
			for(i = 0; i < 2; i++) {
				const u32 rle = i ? 0 : SDL_RLEACCEL;
				if(kind[k].alpha >= 0)
					SDL_SetColorKey(s[i], SDL_SRCCOLORKEY | rle, key(bpp));
				if(kind[k].alpha)
					SDL_SetAlpha(s[i], SDL_SRCALPHA | rle, kind[k].alpha < 0 ? 255 : kind[k].alpha);
			}
			for(j = 0; j < 12; j++) {
				bool whole = rnd() & 1;
				SDL_Rect from, to, to2;
				from.x = rnd() % W;
				from.y = rnd() % H;
				from.w = 1 + rnd() % 30;
				from.h = 1 + rnd() % 20;
				to.x = (int)(rnd() % 120) - 20;
				to.y = (int)(rnd() % 100) - 20;
				to2 = to;
				if(j == 7)
					fill(s, bpp);
				SDL_BlitSurface(s[0], whole ? 0 : &from, d[0], &to);
				SDL_BlitSurface(s[1], whole ? 0 : &from, d[1], &to2);
			}
			e = gap();
			bad += e != 0;
			if(e > worst)
				worst = e;
		}
		out(1, kind[k].name);
		out(1, " : ");
		outu(1, bad, 0);
		out(1, " images differentes sur 40, ecart maximal de ");
		outu(1, worst, 0);
		out(1, " niveaux\n");
	}
	return 0;
}
