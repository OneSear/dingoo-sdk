/* Dessins à tous les bords exacts d'une petite image, comparés point par point à un modèle (parties 2.1 et 6.1). */
#include "bench.h"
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
static void textures(void) {
	static const u16 w[] = {1, 2, 3, 5, 23, 24, 25, 31, 32, 33, 47}, h[] = {1, 2, 7, 30, 33};
	u32 i, j, a, b;
	for(i = 0; i < 128 * 128; i++)
		pix[i] = rnd();
	for(i = 0; i < 11; i++)
		for(j = 0; j < 5; j++) {
			gfx_texture t = {pix + (i & 1), w[i], h[j]};
			for(a = 0; a < NP; a++)
				for(b = 0; b < NP; b++) {
					int x = pos(a, w[i], W), y = pos(b, h[j], H);
					BOTH(gfx_tex_draw(x, y, &t), m_tex_draw(x, y, &t));
				}
		}
	report("gfx_tex_draw      ");
}
static void rectangles(bool full) {
	static const int s[] = {-33, -5, -1, 0, 1, 2, 3, 15, 16, 17, 30, 31, 32, 33};
	u32 i, j, a, b;
	for(i = 0; i < 14; i++)
		for(j = 0; j < 14; j++)
			for(a = 0; a < NP; a++)
				for(b = (a + i) & 1; b < NP; b += 2) {
					int x = pos(a, s[i], W), y = pos(b, s[j], H);
					gfx_color c = rnd();
					BOTH((full ? gfx_rect_fill_draw : gfx_rect_draw)(x, y, s[i], s[j], c), m_rect(x, y, s[i], s[j], c, full));
				}
	report(full ? "gfx_rect_fill_draw" : "gfx_rect_draw     ");
}
static void texts(void) {
	static const u16 w[] = {16, 48, 128}, h[] = {16, 80, 128};
	static char* txt[] = {"A", "\377\200", "AB\nC", "A\tB", "AB\rC", " A\n\nB", "", "ABCDEFGH"};
	u32 i, j, a, b;
	for(i = 0; i < 128 * 128; i++)
		pix[i] = (rnd() & 1) ? KEY : rnd();
	for(i = 0; i < 9; i++) {
		gfx_texture t = {pix, w[i % 3], h[i / 3]};
		gfx_font f = {&t, KEY, false, 0};
		for(j = 0; j < 8; j++)
			for(a = 0; a < NP; a++)
				for(b = 0; b < NP; b++) {
					int x = pos(a, w[i % 3] >> 4, W), y = pos(b, h[i / 3] >> 4, H);
					f.colorize = (a ^ b) & 1;
					f.fontColor = rnd();
					BOTH(gfx_font_print(x, y, &f, txt[j]), m_font_print(x, y, &f, txt[j]));
				}
	}
	report("gfx_font_print    ");
}
static void sprites(void) {
	static const u16 w[] = {1, 2, 7, 24, 25, 32, 33, 45}, h[] = {1, 2, 9, 31};
	static u16 dots[45 * 31];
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
					dots[k] = opaque ? rnd() & 0xF7FF : KEY;
				}
				sp = sprite_create(w[i], h[j]);
				sp = sprite_frame_add_bitmap(sp, dots, KEY);
				for(a = 0; a < NP; a++)
					for(b = (a + m) & 1; b < NP; b += 2) {
						int x = pos(a, w[i], W), y = pos(b, h[j], H);
						BOTH(sprite_draw(sp, x, y, 0), m_sprite_draw(x, y, dots, w[i], h[j], KEY));
					}
				sprite_delete(sp);
			}
	report("sprite_draw       ");
}
/* Lignes et triangles : toutes les lignes entre 14 positions, puis des triangles tirés au hasard */
#define NB 14
static const int X[NB] = {-20, -2, -1, 0, 1, 2, 10, 20, W - 2, W - 1, W, W + 1, W + 2, W + 20};
static const int Y[NB] = {-20, -2, -1, 0, 1, 2, 7, 19, H - 2, H - 1, H, H + 1, H + 2, H + 20};
static void lines(void) {
	u32 a, b, c, d;
	for(a = 0; a < NB; a++)
		for(b = 0; b < NB; b++)
			for(c = 0; c < NB; c++)
				for(d = (a + b + c) % 3; d < NB; d += 3)
					BOTH(gfx_line_draw(X[a], Y[b], X[c], Y[d], 0x1111), m_line(X[a], Y[b], X[c], Y[d], 0x1111));
	report("gfx_line_draw     ");
}
static void triangles(bool full) {
	u32 i;
	for(i = 0; i < 10000; i++) {
		int a = X[rnd() % NB], b = Y[rnd() % NB], c = X[rnd() % NB], d = Y[rnd() % NB], e = X[rnd() % NB], f = Y[rnd() % NB];
		BOTH((full ? gfx_tri_fill_draw : gfx_tri_draw)(a, b, c, d, e, f, 0x2222),
		     (full ? m_tri_fill : m_tri)(a, b, c, d, e, f, 0x2222));
	}
	report(full ? "gfx_tri_fill_draw " : "gfx_tri_draw      ");
}
int main(void) {
	gfx_render_target = &rt;
	textures();
	rectangles(true);
	rectangles(false);
	texts();
	sprites();
	lines();
	triangles(false);
	triangles(true);
	return 0;
}
