/* Dessin : SDK contre versions réécrites, puis image type complète (parties 3.2, 5, A.2 et A.5).
 * Chaque dessin est fait par les deux versions, dont on compare les pixels.
 * FLIP_COPY    : mesure aussi l'image type avec la recopie finale de display_flip().
 * PROFILE_ONLY : s'arrête après l'image type dessinée par le SDK, pour en établir le profil. */
#include "bench.h"
#include <sml/graphics.h>
#include <sml/sprite.h>
#include <sml/display.h>
extern void n_gfx_tex_draw(int16_t, int16_t, gfx_texture*),
    n_gfx_rect_fill_draw(int16_t, int16_t, int16_t, int16_t, gfx_color),
    n_gfx_font_print(int16_t, int16_t, gfx_font*, char*), n_sprite_draw(sprite*, int16_t, int16_t, uint16_t);
extern void* n_memcpy(void*, const void*, size_t);
extern void __dcache_writeback_all(void);
extern u16 lcd_mem[];
static u16 FB1[(320 * 244)] __attribute__((aligned(32))), FB2[(320 * 244)] __attribute__((aligned(32)));
static gfx_texture rt;
static u16 fontpix[128 * 128], big[320 * 240] __attribute__((aligned(32))), tile[32 * 32], spb[32 * 32];
static int cmpfb(void) {
	u32 i;
	const u32 *a = (u32*)FB1, *b = (u32*)FB2;
	for(i = 0; i < 160 * 244; i++)
		if(a[i] != b[i])
			return 1;
	return 0;
}
#define BOTH(orig, fast)          \
	do {                          \
		rt.address = FB1 + 640;   \
		orig;                     \
		rt.address = FB2 + 640;   \
		fast;                     \
		tests++;                  \
		if(k % 8 == 7 && cmpfb()) \
			bad++;                \
	} while(0)
int main(void) {
	u32 i, k, a, b, bad, tests;
	gfx_texture tx = {tile, 32, 32}, bg = {big, 320, 240}, ft = {fontpix, 128, 128};
	gfx_font font = {&ft, 0xF81F, false, 0};
	sprite* sp;
	display disp;
	gfx_tex_draw(0, 0, NULL); /* une texture absente doit être ignorée */
	rt.width = 320;
	rt.height = 240;
	gfx_render_target = &rt;
	for(i = 0; i < 128 * 128; i++)
		fontpix[i] = (rnd() % 100) < 35 ? 0x0000 : 0xF81F;
	for(i = 0; i < 320 * 240; i++)
		big[i] = rnd();
	for(i = 0; i < 1024; i++)
		tile[i] = rnd();
	/* sprite de 32x32 en forme de disque, coins transparents */
	for(i = 0; i < 1024; i++) {
		int dx = (int)(i & 31) * 2 - 31, dy = (int)(i >> 5) * 2 - 31;
		spb[i] = dx * dx + dy * dy < 31 * 31 ? (rnd() | 1) & 0xF7FF : 0xF81F;
	}
	sp = sprite_create(32, 32);
	sp = sprite_frame_add_bitmap(sp, spb, 0xF81F);

	bad = tests = 0;
	for(k = 0; k < 400; k++) {
		int x = (int)(rnd() % 400) - 40, y = (int)(rnd() % 320) - 40;
		BOTH(gfx_tex_draw(x, y, &tx), n_gfx_tex_draw(x, y, &tx));
	}
	out(1, "tex_draw   ecarts=");
	outu(1, bad, 0);
	out(1, "/");
	outu(1, tests, 0);
	bad = tests = 0;
	for(k = 0; k < 400; k++) {
		int x = (int)(rnd() % 400) - 40, y = (int)(rnd() % 320) - 40, w = (int)(rnd() % 90) - 10,
		    h = (int)(rnd() % 60) - 10;
		u16 c = rnd();
		BOTH(gfx_rect_fill_draw(x, y, w, h, c), n_gfx_rect_fill_draw(x, y, w, h, c));
	}
	out(1, "\nrect_fill  ecarts=");
	outu(1, bad, 0);
	out(1, "/");
	outu(1, tests, 0);
	bad = tests = 0;
	for(k = 0; k < 400; k++) {
		int x = (int)(rnd() % 400) - 40, y = (int)(rnd() % 320) - 40;
		BOTH(sprite_draw(sp, x, y, 0), n_sprite_draw(sp, x, y, 0));
	}
	out(1, "\nsprite     ecarts=");
	outu(1, bad, 0);
	out(1, "/");
	outu(1, tests, 0);
	bad = tests = 0;
	for(k = 0; k < 200; k++) {
		char s[14];
		int x = (int)(rnd() % 400) - 40, y = (int)(rnd() % 320) - 40;
		for(i = 0; i < 13; i++)
			s[i] = 1 + rnd() % 255;
		s[13] = 0;
		font.colorize = k & 1;
		font.fontColor = rnd();
		BOTH(gfx_font_print(x, y, &font, s), n_gfx_font_print(x, y, &font, s));
	}
	out(1, "\nfont_print ecarts=");
	outu(1, bad, 0);
	out(1, "/");
	outu(1, tests, 0);
	out(1, "\nFB crc=");
	outx(1, crc(FB1, sizeof FB1));
	out(1, " ");
	outx(1, crc(FB2, sizeof FB2));
	out(1, "\n");

	font.colorize = false;
	rt.address = FB1 + 640;
	COLDRUN(a, gfx_tex_draw(0, 0, &bg));
	COLDRUN(b, n_gfx_tex_draw(0, 0, &bg));
	row("gfx_tex_draw fond 320x240", a, b);
	WARMRUN(a, gfx_tex_draw(100, 100, &tx));
	WARMRUN(b, n_gfx_tex_draw(100, 100, &tx));
	row("gfx_tex_draw tuile 32x32", a, b);
	WARMRUN(a, sprite_draw(sp, 101, 100, 0));
	WARMRUN(b, n_sprite_draw(sp, 101, 100, 0));
	row("sprite_draw disque 32x32", a, b);
	WARMRUN(a, gfx_rect_fill_draw(10, 10, 100, 50, 0x1234));
	WARMRUN(b, n_gfx_rect_fill_draw(10, 10, 100, 50, 0x1234));
	row("gfx_rect_fill_draw 100x50", a, b);
	WARMRUN(a, gfx_font_print(8, 8, &font, "SCORE 0012345"));
	WARMRUN(b, n_gfx_font_print(8, 8, &font, "SCORE 0012345"));
	row("gfx_font_print 13 car. 8x8", a, b);
	disp.width = 320;
	disp.height = 240;
	disp.stride = 320;
	disp.flags = DISPLAY_FORMAT_RGB565;
	disp.buffer = big;
	disp.palette = 0;
	COLDRUN(a, display_flip(&disp));
	COLDRUN(b, (n_memcpy(lcd_mem, big, 153600), __dcache_writeback_all()));
	row("display_flip : memcpy par lignes de cache", a, b);
	COLDRUN(b, __dcache_writeback_all());
	row("display_flip : echange de buffers sans copie", a, b);
	{ /* image type : fond, 30 sprites, 40 tuiles, 6 rectangles, 4 lignes de texte */
		int j;
#define FRAME(T, S, R, F)                             \
	do {                                              \
		T(0, 0, &bg);                                 \
		for(j = 0; j < 30; j++)                       \
			S(sp, (j * 37) % 290, (j * 53) % 210, 0); \
		for(j = 0; j < 40; j++)                       \
			T((j * 41) % 288, (j * 29) % 208, &tx);   \
		for(j = 0; j < 6; j++)                        \
			R(j * 50, 220, 40, 12, j * 999);          \
		for(j = 0; j < 4; j++)                        \
			F(8, 8 + j * 10, &font, "SCORE 0012345"); \
	} while(0)
		disp.buffer = rt.address;
#ifdef PROFILE_ONLY
		sc(9006, 0, 0, 0);
		COLD();
		FRAME(gfx_tex_draw, sprite_draw, gfx_rect_fill_draw, gfx_font_print);
		display_flip(&disp);
		sc(4001, 0, 0, 0);
#endif
		COLDRUN(a, FRAME(gfx_tex_draw, sprite_draw, gfx_rect_fill_draw, gfx_font_print); display_flip(&disp));
#ifdef FLIP_COPY
		COLDRUN(b, FRAME(n_gfx_tex_draw, n_sprite_draw, n_gfx_rect_fill_draw, n_gfx_font_print); display_flip(&disp));
		row("IMAGE : segments, flip par copie", a, b);
#endif
		COLDRUN(b, FRAME(n_gfx_tex_draw, n_sprite_draw, n_gfx_rect_fill_draw, n_gfx_font_print);
		        __dcache_writeback_all());
		row("IMAGE COMPLETE type (fond+30 sprites+40 tuiles+HUD+flip)", a, b);
	}
	return 0;
}
