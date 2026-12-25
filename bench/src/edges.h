/* Dessins dans une petite image, comparés point par point à ceux d'un modèle (model.h). L'image est entourée de lignes de
 * garde, pour repérer ce qui est écrit au dehors. */
#include "model.h"
extern void sprite_delete(sprite*);
#define W 32
#define H 30
#define G 48 /* lignes de garde au-dessus et au-dessous de l'image */
#define T ((H + 2 * G) * W)
#define KEY 0xF81F
static gfx_color A[T] __attribute__((aligned(32))), B[T] __attribute__((aligned(32)));
static gfx_texture rt = {0, W, H};
static gfx_color pix[128 * 128];
static u32 tests, bad, outside;
static bool same(u32 from, u32 to) { /* numéros de pixels, multiples de W */
	const u32 *a = (u32*)(A + from), *b = (u32*)(B + from), *end = (u32*)(A + to);
	u32 d = 0;
	for(; a < end; a += 8, b += 8)
		d |= (a[0] ^ b[0]) | (a[1] ^ b[1]) | (a[2] ^ b[2]) | (a[3] ^ b[3]) | (a[4] ^ b[4]) | (a[5] ^ b[5]) |
		     (a[6] ^ b[6]) | (a[7] ^ b[7]);
	return d == 0;
}
static void check(void) {
	u32 i;
	tests++;
	if(same(0, T))
		return;
	bad++;
	outside += !same(0, G * W) || !same((G + H) * W, T); /* le modèle n'écrit jamais hors de l'image */
	for(i = 0; i < sizeof A / 4; i++)
		((u32*)A)[i] = ((u32*)B)[i] = 0xAAAAAAAA;
}
/* le même dessin par le SDK et par le modèle, chacun dans son image */
#define BOTH(sdk, model)        \
	do {                        \
		rt.address = A + G * W; \
		sdk;                    \
		rt.address = B + G * W; \
		model;                  \
		check();                \
	} while(0)
static void report(const char* n) {
	out(1, n);
	outu(1, tests, 6);
	out(1, " dessins, faux=");
	outu(1, bad, 0);
	out(1, ", hors de l'image=");
	outu(1, outside, 0);
	out(1, "\n");
	tests = bad = outside = 0;
}
/* Les 12 positions qui encadrent les deux bords, pour un objet de taille s sur une image de taille m */
#define NP 12
static int pos(int k, int s, int m) {
	int d = k % 3 - 1;
	return k < 3 ? d - s : k < 6 ? d : k < 9 ? m - s + d : m + d;
}
