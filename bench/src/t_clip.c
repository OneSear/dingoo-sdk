/* Dessins au hasard autour de l'écran : compte les pixels écrits hors du framebuffer (partie 6.1). */
#include "bench.h"
#include <sml/graphics.h>
#include <sml/sprite.h>
#include <sml/display.h>
#define G (320 * 170)
static u16 mem[G + 76800 + G] __attribute__((aligned(4)));
static u16 fontpix[128 * 128], tile[32 * 32], spb[32 * 32];
static gfx_texture rt;
static u32 lo, hi, hits;
static void reset(void) {
	u32 i;
	for(i = 0; i < G + 76800 + G; i++)
		mem[i] = 0xAAAA;
}
static u32 zone(u32 from, u32 n) {
	u32 i, c = 0;
	u32* w = (u32*)(mem + from);
	for(i = 0; i < n / 2; i++)
		if(w[i] != 0xAAAAAAAA) {
			c += (w[i] & 0xFFFF) != 0xAAAA;
			c += (w[i] >> 16) != 0xAAAA;
			w[i] = 0xAAAAAAAA;
		}
	return c;
}
static u32 check(void) { return zone(0, G) + zone(G + 76800, G); }
static int rx(void) { return (int)(rnd() % 520) - 100; }
static int ry(void) { return (int)(rnd() % 440) - 100; }
#define F(name, call)                                                                                           \
	do {                                                                                                        \
		u32 k, bad = 0, tot = 0, n;                                                                             \
		for(k = 0; k < 300; k++) {                                                                              \
			int x = rx(), y = ry(), x1 = rx(), y1 = ry(), x2 = rx(), y2 = ry(), w = rnd() % 90, h = rnd() % 60; \
			(void)x1;                                                                                           \
			(void)y1;                                                                                           \
			(void)x2;                                                                                           \
			(void)y2;                                                                                           \
			(void)w;                                                                                            \
			(void)h;                                                                                            \
			call;                                                                                               \
			n = check();                                                                                        \
			if(n) {                                                                                             \
				bad++;                                                                                          \
				tot += n;                                                                                       \
			}                                                                                                   \
		}                                                                                                       \
		out(1, name);                                                                                           \
		out(1, " : ");                                                                                          \
		outu(1, bad, 0);                                                                                        \
		out(1, " appels sur 300 ecrivent hors du framebuffer, ");                                               \
		outu(1, tot, 0);                                                                                        \
		out(1, " pixels\n");                                                                                    \
	} while(0)
int main(void) {
	u32 i;
	gfx_texture tx = {tile, 32, 32}, ft = {fontpix, 128, 128};
	gfx_font font = {&ft, 0xF81F, false, 0};
	sprite* sp;
	for(i = 0; i < 128 * 128; i++)
		fontpix[i] = 0;
	for(i = 0; i < 1024; i++)
		spb[i] = tile[i] = 0x1234;
	rt.address = mem + G;
	rt.width = 320;
	rt.height = 240;
	gfx_render_target = &rt;
	sp = sprite_create(32, 32);
	sp = sprite_frame_add_bitmap(sp, spb, 0xF81F);
	reset();
	F("gfx_tex_draw      ", gfx_tex_draw(x, y, &tx));
	F("gfx_rect_fill_draw", gfx_rect_fill_draw(x, y, w, h, 0x1111));
	F("gfx_rect_draw     ", gfx_rect_draw(x, y, w, h, 0x1111));
	F("gfx_line_draw     ", gfx_line_draw(x, y, x1, y1, 0x1111));
	F("  ligne horizontale", gfx_line_draw(x, y, x1, y, 0x1111));
	F("  ligne verticale ", gfx_line_draw(x, y, x, y1, 0x1111));
	F("gfx_tri_draw      ", gfx_tri_draw(x, y, x1, y1, x2, y2, 0x1111));
	F("gfx_tri_fill_draw ", gfx_tri_fill_draw(x, y, x1, y1, x2, y2, 0x1111));
	F("gfx_font_print    ", gfx_font_print(x, y, &font, "ABCDE"));
	F("sprite_draw       ", sprite_draw(sp, x, y, 0));
	F("gfx_point_draw    ", gfx_point_draw(x, y, 0x1111));
	reset();
	gfx_rect_draw(10, -5, 50, 20, 0x1111);
	out(1, "exemple : gfx_rect_draw(10, -5, 50, 20) ecrit ");
	outu(1, check(), 0);
	out(1, " pixels hors du framebuffer\n");
	reset();
	gfx_rect_draw(10, 230, 50, 20, 0x1111);
	out(1, "exemple : gfx_rect_draw(10, 230, 50, 20) ecrit ");
	outu(1, check(), 0);
	out(1, " pixels hors du framebuffer\n");
	return 0;
}
