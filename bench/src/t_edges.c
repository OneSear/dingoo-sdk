/* Dessins réécrits contre SDK, à tous les bords exacts d'une petite cible (partie 2.1). */
#include "bench.h"
#include <sml/graphics.h>
#include <sml/sprite.h>
extern void n_gfx_tex_draw(int16_t, int16_t, gfx_texture*),
    n_gfx_rect_fill_draw(int16_t, int16_t, int16_t, int16_t, gfx_color),
    n_gfx_font_print(int16_t, int16_t, gfx_font*, char*), n_sprite_draw(sprite*, int16_t, int16_t, uint16_t);
extern void sprite_delete(sprite*);
#define W 40
#define H 30
#define G 12 /* lignes de garde au-dessus et au-dessous de la cible */
#define T ((H + 2 * G) * W)
static u16 A[T] __attribute__((aligned(32))), B[T] __attribute__((aligned(32)));
static gfx_texture rt;
static u16 pix[128 * 128];
static u32 tests, bad, gA, gB;
static void clear(void) {
	u32 i;
	for(i = 0; i < T; i++)
		A[i] = B[i] = 0xAAAA;
}
static u32 guard(const u16* m) {
	const u32* p = (const u32*)m;
	u32 i, c = 0;
	for(i = 0; i < G * W / 2; i++)
		c |= (p[i] ^ 0xAAAAAAAA) | (p[(G + H) * W / 2 + i] ^ 0xAAAAAAAA);
	return c != 0;
}
static u32 differ(void) {
	const u32 *a = (const u32*)A, *b = (const u32*)B;
	u32 i, c = 0;
	for(i = 0; i < T / 2; i++)
		c |= a[i] ^ b[i];
	return c != 0;
}
static void check(void) {
	u32 d = differ(), a = guard(A), b = guard(B);
	tests++;
	bad += d;
	gA += a;
	gB += b;
	if(d || a || b)
		clear();
}
/* le même dessin avec les deux versions, chacune dans son image */
#define BOTH(sdk, fast)         \
	do {                        \
		rt.address = A + G * W; \
		sdk;                    \
		rt.address = B + G * W; \
		fast;                   \
		check();                \
	} while(0)
static void report(const char* n) {
	out(1, n);
	outu(1, tests, 6);
	out(1, " dessins, ecarts=");
	outu(1, bad, 0);
	out(1, ", dessins hors de la cible : SDK=");
	outu(1, gA, 0);
	out(1, " reecrit=");
	outu(1, gB, 0);
	out(1, "\n");
	tests = bad = gA = gB = 0;
	clear();
}
/* Les 12 positions qui encadrent les deux bords, pour un objet de taille s sur une cible de taille m */
#define NP 12
static int pos(int k, int s, int m) {
	int d = k % 3 - 1;
	return k < 3 ? d - s : k < 6 ? d : k < 9 ? m - s + d : m + d;
}
static void textures(void) {
	static const u16 w[] = {1, 2, 3, 5, 23, 24, 25, 32, 39, 40, 41, 55}, h[] = {1, 2, 7, 30, 33};
	u32 i, j, a, b;
	for(i = 0; i < 128 * 128; i++)
		pix[i] = rnd();
	for(i = 0; i < 12; i++)
		for(j = 0; j < 5; j++) {
			gfx_texture t = {pix + (i & 1), w[i], h[j]};
			for(a = 0; a < NP; a++)
				for(b = 0; b < NP; b++) {
					int x = pos(a, w[i], W), y = pos(b, h[j], H);
					BOTH(gfx_tex_draw(x, y, &t), n_gfx_tex_draw(x, y, &t));
				}
		}
	report("tex_draw  ");
}
static void rectangles(void) {
	static const int s[] = {-5, -1, 0, 1, 2, 3, 15, 16, 17, 30, 39, 40, 41};
	u32 i, j, a, b;
	for(i = 0; i < 13; i++)
		for(j = 0; j < 13; j++)
			for(a = 0; a < NP; a++)
				for(b = (a + i) & 1; b < NP; b += 2) {
					int x = pos(a, s[i], W), y = pos(b, s[j], H);
					u16 c = rnd();
					BOTH(gfx_rect_fill_draw(x, y, s[i], s[j], c), n_gfx_rect_fill_draw(x, y, s[i], s[j], c));
				}
	report("rect_fill ");
}
static void texts(void) {
	static const u16 w[] = {16, 48, 128}, h[] = {16, 80, 128};
	static char* txt[] = {"A", "\377\200", "AB\nC", "A\tB", "AB\rC", " A\n\nB", "", "ABCDEFGH"};
	u32 i, j, a, b;
	for(i = 0; i < 128 * 128; i++)
		pix[i] = (rnd() & 1) ? 0xF81F : rnd();
	for(i = 0; i < 9; i++) {
		gfx_texture t = {pix, w[i % 3], h[i / 3]};
		gfx_font f = {&t, 0xF81F, false, 0};
		for(j = 0; j < 8; j++)
			for(a = 0; a < NP; a++)
				for(b = 0; b < NP; b++) {
					int x = pos(a, w[i % 3] >> 4, W), y = pos(b, h[i / 3] >> 4, H);
					f.colorize = (a ^ b) & 1;
					f.fontColor = rnd();
					BOTH(gfx_font_print(x, y, &f, txt[j]), n_gfx_font_print(x, y, &f, txt[j]));
				}
	}
	report("font_print");
}
static void sprites(void) {
	static const u16 w[] = {1, 2, 7, 24, 25, 33, 40, 45}, h[] = {1, 2, 9, 31};
	u32 i, j, k, m, a, b;
	for(i = 0; i < 8; i++)
		for(j = 0; j < 4; j++)
			for(m = 0; m < 3; m++) { /* longues suites de pixels, pixels isolés, sprite entièrement opaque */
				u32 n = w[i] * h[j], left = 0, opaque = 0;
				sprite* sp;
				for(k = 0; k < n; k++) {
					if(!left) {
						left = m == 0 ? 1 + rnd() % 60 : m == 1 ? 1 + rnd() % 2 : n;
						opaque = m == 2 ? 1 : !opaque;
					}
					left--;
					pix[k] = opaque ? rnd() & 0xF7FF : 0xF81F;
				}
				sp = sprite_create(w[i], h[j]);
				sp = sprite_frame_add_bitmap(sp, pix, 0xF81F);
				for(a = 0; a < NP; a++)
					for(b = (a + m) & 1; b < NP; b += 2) {
						int x = pos(a, w[i], W), y = pos(b, h[j], H);
						BOTH(sprite_draw(sp, x, y, 0), n_sprite_draw(sp, x, y, 0));
					}
				sprite_delete(sp);
			}
	report("sprite    ");
}
int main(void) {
	rt.width = W;
	rt.height = H;
	gfx_render_target = &rt;
	clear();
	textures();
	rectangles();
	texts();
	sprites();
	return 0;
}
