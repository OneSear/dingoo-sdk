/* Dessin : essais au hasard, comparés point par point à un modèle, puis durée de chaque fonction (partie 3.2). */
#include "bench.h"
#include <string.h>
#include "scene.h"
#include "model.h"
static gfx_color A[320 * 244] __attribute__((aligned(32))), B[320 * 244] __attribute__((aligned(32)));
static u32 bad, tests;
static void check(void) {
	const u32 *a = (u32*)A, *b = (u32*)B;
	u32 i;
	if(++tests % 8 == 0)
		for(i = 0; i < sizeof A / 4; i++)
			if(a[i] != b[i]) {
				bad++;
				memcpy(B, A, sizeof A);
				break;
			}
}
static void report(const char* n) {
	out(1, n);
	outu(1, tests, 0);
	out(1, " dessins, ecarts=");
	outu(1, bad, 0);
	out(1, "\n");
	bad = tests = 0;
}
/* le même dessin par le SDK et par le modèle, chacun dans son image */
#define BOTH(sdk, model)        \
	do {                        \
		rt.address = A + 640;   \
		sdk;                    \
		rt.address = B + 640;   \
		model;                  \
		check();                \
	} while(0)
#define X ((int)(rnd() % 400) - 40)
#define Y ((int)(rnd() % 320) - 40)
#define COST(name, call)  \
	do {                  \
		WARMRUN(a, call); \
		row(name, a);     \
	} while(0)
int main(void) {
	u32 i, k, a;
	display disp;
	scene();
	gfx_tex_draw(0, 0, NULL); /* une texture absente doit être ignorée */
	gfx_render_target = &rt;
	for(k = 0; k < 400; k++) {
		int x = X, y = Y;
		BOTH(gfx_tex_draw(x, y, &tx), m_tex_draw(x, y, &tx));
	}
	report("gfx_tex_draw       ");
	for(k = 0; k < 400; k++) {
		int x = X, y = Y, w = (int)(rnd() % 90) - 10, h = (int)(rnd() % 60) - 10;
		gfx_color c = rnd();
		BOTH(gfx_rect_fill_draw(x, y, w, h, c), m_rect(x, y, w, h, c, true));
	}
	report("gfx_rect_fill_draw ");
	for(k = 0; k < 400; k++) {
		int x = X, y = Y;
		BOTH(sprite_draw(sp, x, y, 0), m_sprite_draw(x, y, spb, 32, 32, KEY));
	}
	report("sprite_draw        ");
	for(k = 0; k < 200; k++) {
		char s[14];
		int x = X, y = Y;
		for(i = 0; i < 13; i++)
			s[i] = 1 + rnd() % 255;
		s[13] = 0;
		font.colorize = k & 1;
		font.fontColor = rnd();
		BOTH(gfx_font_print(x, y, &font, s), m_font_print(x, y, &font, s));
	}
	report("gfx_font_print     ");
	for(k = 0; k < 400; k++) {
		int x0 = rnd() % 320, y0 = rnd() % 240, x1 = rnd() % 320, y1 = rnd() % 240, x2 = rnd() % 320, y2 = rnd() % 240;
		gfx_color c = rnd();
		BOTH(gfx_tri_fill_draw(x0, y0, x1, y1, x2, y2, c), m_tri_fill(x0, y0, x1, y1, x2, y2, c));
	}
	report("gfx_tri_fill_draw  ");
	font.colorize = false;
	rt.address = A + 640;
	COLDRUN(a, gfx_tex_draw(0, 0, &bg));
	row("gfx_tex_draw fond 320x240", a);
	COST("gfx_tex_draw tuile 32x32", gfx_tex_draw(100, 100, &tx));
	COST("sprite_draw disque 32x32", sprite_draw(sp, 101, 100, 0));
	COST("gfx_rect_fill_draw 100x50", gfx_rect_fill_draw(10, 10, 100, 50, 0x1234));
	COST("gfx_rect_draw 100x50", gfx_rect_draw(10, 10, 100, 50, 0x1234));
	COST("gfx_font_print 13 car. 8x8", gfx_font_print(8, 8, &font, "SCORE 0012345"));
	COST("gfx_line_draw (10,10)-(200,100)", gfx_line_draw(10, 10, 200, 100, 0x1234));
	COST("gfx_tri_fill_draw, triangle de 100x100", gfx_tri_fill_draw(10, 10, 110, 60, 30, 110, 0x1234));
	COLDRUN(a, gfx_render_target_clear(0));
	row("gfx_render_target_clear", a);
	disp.width = disp.stride = 320;
	disp.height = 240;
	disp.flags = DISPLAY_FORMAT_RGB565;
	disp.buffer = big;
	disp.palette = 0;
	COLDRUN(a, display_flip(&disp));
	row("display_flip par copie", a);
	disp.flags |= DISPLAY_DIRECT;
	COLDRUN(a, display_flip(&disp));
	row("display_flip direct", a);
#ifndef ORIGINAL /* fonctions ajoutées depuis */
	COST("gfx_tex_draw_flip 32x32", gfx_tex_draw_flip(100, 100, &tx, GFX_FLIP_X));
	COST("sprite_draw_flip 32x32", sprite_draw_flip(sp, 101, 100, 0, GFX_FLIP_X));
	COST("gfx_tex_draw_scaled 32x32 en 64x64", gfx_tex_draw_scaled(100, 100, 64, 64, &tx));
	COST("sprite_draw_scaled 32x32 en 64x64", sprite_draw_scaled(sp, 101, 100, 64, 64, 0));
	COST("gfx_tex_draw_alpha 32x32, moitie", gfx_tex_draw_alpha(100, 100, &tx, 128));
	COST("gfx_tex_draw_alpha 32x32, quart", gfx_tex_draw_alpha(100, 100, &tx, 64));
	COST("sprite_draw_alpha 32x32, moitie", sprite_draw_alpha(sp, 101, 100, 0, 128));
	COST("sprite_draw_alpha 32x32, quart", sprite_draw_alpha(sp, 101, 100, 0, 64));
	COLDRUN(a, gfx_tex_draw_alpha(0, 0, &bg, 128));
	row("gfx_tex_draw_alpha 320x240, moitie", a);
	COLDRUN(a, gfx_tex_draw_alpha(0, 0, &bg, 64));
	row("gfx_tex_draw_alpha 320x240, quart", a);
	COLDRUN(a, gfx_rect_fill_draw_alpha(0, 0, 320, 240, 0, 128));
	row("gfx_rect_fill_draw_alpha 320x240, moitie", a);
	COLDRUN(a, gfx_rect_fill_draw_alpha(0, 0, 320, 240, 0, 64));
	row("gfx_rect_fill_draw_alpha 320x240, quart", a);
	COST("gfx_circle_draw, rayon 50", gfx_circle_draw(160, 120, 50, 0x1234));
	COST("gfx_circle_fill_draw, rayon 50", gfx_circle_fill_draw(160, 120, 50, 0x1234));
#endif
	return 0;
}
