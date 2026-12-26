/* Vidéo avec SDL (SDL_CreateYUVOverlay) : les cinq formats, en taille réelle, doublée ou coupée par le bord de l'écran. Chaque point
 * est comparé à un modèle, calculé avec les formules de SDL, et chaque format est chronométré sur un écran entier, sans compter la
 * copie vers l'écran. */
#include "bench.h"
#include <SDL.h>
#include <string.h>
static SDL_Surface* screen;
static u16 model[320 * 240];
static u8 luma[240][320], red[120][160], blue[120][160]; /* une image, avec une couleur pour 2x2 points */

static int clip(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
/* Un point de la vidéo. shared est le nombre de lignes qui ont les mêmes couleurs. */
static u16 pixel(int x, int y, int shared) {
	int l = luma[y][x], cr = red[y / shared % 120][x / 2] - 128, cb = blue[y / shared % 120][x / 2] - 128;
	int r = clip(l + (int)(0.419 / 0.299 * cr));
	int g = clip(l + (int)(-(0.299 / 0.419) * cr) + (int)(-(0.114 / 0.331) * cb));
	int b = clip(l + (int)(0.587 / 0.331 * cb));
	return r >> 3 << 11 | g >> 2 << 5 | b >> 3;
}
static void fill(SDL_Overlay* o, int w, int h) {
	int x, y, planar = o->planes == 3, k, step;
	u8* p[3];
	for(k = 0; k < o->planes; k++) p[k] = o->pixels[k];
	if(planar) {
		int c = o->format == SDL_YV12_OVERLAY ? 1 : 2; /* plan de la composante rouge */
		for(y = 0; y < h; y++) memcpy(p[0] + y * o->pitches[0], luma[y], w);
		for(y = 0; y < h / 2; y++) {
			memcpy(p[c] + y * o->pitches[c], red[y], w / 2);
			memcpy(p[3 - c] + y * o->pitches[3 - c], blue[y], w / 2);
		}
		return;
	}
	step = o->format == SDL_UYVY_OVERLAY; /* la luminosité est en premier, sauf dans ce format */
	for(y = 0; y < h; y++)
		for(x = 0; x < w; x += 2) {
			u8* q = p[0] + y * o->pitches[0] + x * 2;
			u8 u = blue[y % 120][x / 2], v = red[y % 120][x / 2];
			int swap = o->format == SDL_YVYU_OVERLAY;
			q[step] = luma[y][x];
			q[step + 2] = luma[y][x + 1];
			q[1 - step] = swap ? v : u;
			q[3 - step] = swap ? u : v;
		}
}
static u32 wrong(void) {
	u32 n = 0;
	int x, y;
	for(y = 0; y < 240; y++)
		for(x = 0; x < 320; x++) n += ((u16*)((u8*)screen->pixels + y * screen->pitch))[x] != model[y * 320 + x];
	return n;
}
static void result(const char* name, u32 bad) {
	out(2, name);
	if(bad) {
		out(2, " : FAUX, ");
		outu(2, bad, 0);
		out(2, " points\n");
	} else out(2, " : ok\n");
}
/* Affiche une vidéo de w x h points à la position dx, dy, agrandie scale fois, sur un fond uni, et rend la durée d'un affichage */
static u32 show(u32 format, const char* name, int w, int h, int dx, int dy, int scale) {
	SDL_Overlay* o = SDL_CreateYUVOverlay(w, h, format, screen);
	SDL_Rect r = {dx, dy, w * scale, h * scale};
	int x, y, i, shared = format == SDL_YV12_OVERLAY || format == SDL_IYUV_OVERLAY ? 2 : 1;
	u32 c, d;
	if(!o) {
		result(name, 1);
		return 0;
	}
	SDL_LockYUVOverlay(o);
	fill(o, w, h);
	SDL_UnlockYUVOverlay(o);
	for(y = 0; y < 240; y++)
		for(x = 0; x < 320; x++) {
			int in = x >= dx && y >= dy && x < dx + w * scale && y < dy + h * scale;
			model[y * 320 + x] = in ? pixel((x - dx) / scale, (y - dy) / scale, shared) : 0x1234;
		}
	SDL_FillRect(screen, 0, 0x1234);
	COLD();
	c = CYC();
	for(i = 0; i < 4; i++) SDL_DisplayYUVOverlay(o, &r);
	c = CYC() - c;
	COLD();
	d = CYC();
	for(i = 0; i < 4; i++) SDL_UpdateRects(screen, 1, &r);
	d = CYC() - d;
	SDL_FreeYUVOverlay(o);
	result(name, wrong());
	return (c - d) / 4;
}
int main(int argc, char** argv) {
	static const struct {
		u32 format;
		const char* name;
	} formats[] = {{SDL_YV12_OVERLAY, "YV12"}, {SDL_IYUV_OVERLAY, "IYUV"}, {SDL_YUY2_OVERLAY, "YUY2"}, {SDL_UYVY_OVERLAY, "UYVY"},
		{SDL_YVYU_OVERLAY, "YVYU"}};
	int f, x, y;
	SDL_Init(SDL_INIT_VIDEO);
	screen = SDL_SetVideoMode(320, 240, 16, SDL_SWSURFACE);
	/* Des couleurs qui changent peu à peu, avec un peu de bruit, et des coins où elles débordent */
	for(y = 0; y < 240; y++)
		for(x = 0; x < 320; x++) luma[y][x] = clip((x * 3 + y * 2) / 4 - 20 + rnd() % 16);
	for(y = 0; y < 120; y++)
		for(x = 0; x < 160; x++) {
			red[y][x] = clip(x * 8 / 5 + rnd() % 8);
			blue[y][x] = clip(y * 17 / 8 + rnd() % 8);
		}
	for(f = 0; f < 5; f++) {
		u32 real = show(formats[f].format, formats[f].name, 320, 240, 0, 0, 1);
		u32 twice = show(formats[f].format, "   160x120, taille double", 160, 120, 0, 0, 2);
		show(formats[f].format, "   100x60, taille double, en 13, 7", 100, 60, 13, 7, 2);
		show(formats[f].format, "   coupee par le bord", 176, 144, -20, 130, 1);
		row(formats[f].name, real);
		row("   160x120, taille double", twice);
	}
	SDL_Quit();
	return 0;
}
