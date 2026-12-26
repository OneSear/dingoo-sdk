/* SDL_DOUBLEBUF avec un mode plus petit que l'écran : l'image doit être entière, au milieu de l'écran, sur fond noir.
 * Chaque image que le contrôleur DMA envoie à l'écran est comparée à celle qui a été dessinée. Il faut l'option -l de mipsim. */
#include "bench.h"
#include <SDL.h>
#include <dingoo/jz4740.h>

static SDL_Color colors[64];
static u16 memory[320 * 240 + 16], *screen;

/* Couleur du point (x, y) de la n-ième image */
static u32 color_at(u32 x, u32 y, u32 n) { return (x * 5 ^ y * 3) + n * 17 & 63; }
static void draw(SDL_Surface* s, u32 n) {
	u32 value[64], i;
	int x, y;
	for(i = 0; i < 64; i++)
		value[i] = s->format->BitsPerPixel == 8 ? i : SDL_MapRGB(s->format, colors[i].r, colors[i].g, colors[i].b);
	if(SDL_MUSTLOCK(s))
		SDL_LockSurface(s);
	for(y = 0; y < s->h; y++)
		for(x = 0; x < s->w; x++) {
			u8* p = (u8*)s->pixels + y * s->pitch + x * s->format->BytesPerPixel;
			u32 v = value[color_at(x, y, n)];
			switch(s->format->BytesPerPixel) {
			case 1: *p = v; break;
			case 2: *(u16*)p = v; break;
			case 4: *(u32*)p = v; break;
			}
		}
	if(SDL_MUSTLOCK(s))
		SDL_UnlockSurface(s);
}
/* Nombre de points faux dans l'image qui part vers l'écran, lue comme le DMA : en mémoire vive, sans passer par le cache */
static u32 wrong_pixels(SDL_Surface* s, u32 n) {
	int left = (320 - s->w) / 2, top = (240 - s->h) / 2, x, y;
	u32 i, wrong = 0;
	for(i = 0; i < 320 * 240 * 2; i += 32)
		asm volatile(".set push\n.set mips32\ncache 0x11, 0(%0)\n.set pop" : : "r"((u8*)screen + i));
	sc(9007, (long)screen, REG_DMAC_DSAR(0) | 0x80000000, 320 * 240 * 2);
	for(y = 0; y < 240; y++)
		for(x = 0; x < 320; x++) {
			u16 want = 0;
			if(x >= left && x < left + s->w && y >= top && y < top + s->h) {
				SDL_Color* c = &colors[color_at(x - left, y - top, n)];
				want = (c->r >> 3) << 11 | (c->g >> 2) << 5 | c->b >> 3;
			}
			wrong += screen[y * 320 + x] != want;
		}
	return wrong;
}
int main(int argc, char** argv) {
	static const u16 sizes[4][2] = {{160, 120}, {256, 224}, {320, 200}, {320, 240}};
	int size, bits;
	u32 i, wrong;
	SDL_Surface* s;
	if(!(REG_LCD_CFG & LCD_CFG_LCDPIN_MASK))
		out(2, "ecran eteint : lancer mipsim avec l'option -l\n");
	screen = (u16*)(((u32)memory + 31) & ~31); /* début d'une ligne de cache */
	for(i = 0; i < 64; i++) {
		colors[i].r = rnd();
		colors[i].g = rnd();
		colors[i].b = rnd();
	}
	SDL_Init(SDL_INIT_VIDEO);
	SDL_ShowCursor(SDL_DISABLE);
	for(size = 0; size < 4; size++)
		for(bits = 8; bits <= 32; bits *= 2) {
			s = SDL_SetVideoMode(sizes[size][0], sizes[size][1], bits, SDL_DOUBLEBUF);
			SDL_SetColors(s, colors, 0, 64);
			for(i = wrong = 0; i < 4; i++) {
				draw(s, i);
				SDL_Flip(s);
				wrong += wrong_pixels(s, i);
				SDL_Delay(10);
			}
			out(2, "SDL_Flip(), mode ");
			outu(2, s->w, 0);
			out(2, "x");
			outu(2, s->h, 0);
			out(2, ", ");
			outu(2, bits, 2);
			out(2, " bits : ");
			if(wrong) {
				out(2, "FAUX (obtenu ");
				outu(2, wrong / 4, 0);
				out(2, " points faux par image, attendu 0)\n");
			} else
				out(2, "ok\n");
		}
	SDL_Quit();
	return 0;
}
