/* Encore des bugs : bords exacts de l'écran, triangles, rectangles, display_flip, strstr et clock (partie 6). */
#include "bench.h"
#include <sml/display.h>
#include <sml/graphics.h>
#include <sml/sprite.h>
#undef malloc
#undef free
#define SCREEN (320 * 240)
#define G (320 * 40) /* pixels de garde de chaque côté du framebuffer */
#define P(s) out(1, s)
#define N(v) outu(1, v, 0)
extern bool _memsys_init(void);
extern char* strstr(const char*, const char*);
extern unsigned long clock();
extern u32 ticks;
extern gfx_texture gfx_frame_buffer;
static u16 mem[G + SCREEN + G] __attribute__((aligned(4)));
static u16 lcd[SCREEN], src[SCREEN];
static u16 pix[128 * 128];
static gfx_texture rt = {mem + G, 320, 240}, tile = {pix, 32, 32}, letters = {pix, 128, 128};
static gfx_font font = {&letters, 0xF81F, false, 0};
static u32 calls, bad, total;
void* _lcd_get_frame(void) { return lcd; }
void _lcd_set_frame(void) {}
/* compte les pixels modifiés dans une zone, puis l'efface */
static u32 zone(u32 from, u32 n) {
	u32 i, c = 0, *w = (u32*)(mem + from);
	for(i = 0; i < n / 2; i++)
		if(w[i] != 0xAAAAAAAA) {
			c += (w[i] & 0xFFFF) != 0xAAAA;
			c += (w[i] >> 16) != 0xAAAA;
			w[i] = 0xAAAAAAAA;
		}
	return c;
}
static u32 outside(void) { return zone(0, G) + zone(G + SCREEN, G); }
static u32 inside(void) { return zone(G, SCREEN); }
/* compte un appel et les pixels qu'il a écrits juste avant ou juste après le framebuffer, sur g pixels */
static void count(u32 g) {
	u32 n = zone(G - g, g) + zone(G + SCREEN, g);
	calls++;
	bad += n != 0;
	total += n;
}
static void report(const char* name) {
	u32 far = outside();
	P(name);
	P(" : ");
	N(bad);
	P(" appels sur ");
	N(calls);
	P(" ecrivent hors du framebuffer, ");
	N(total + far);
	P(" pixels\n");
	calls = bad = total = 0;
	inside();
}
/* positions qui encadrent les bords de l'écran */
#define NB 14
static const int X[NB] = {-33, -2, -1, 0, 1, 2, 100, 200, 288, 318, 319, 320, 321, 322};
static const int Y[NB] = {-33, -2, -1, 0, 1, 2, 60, 120, 208, 238, 239, 240, 241, 242};
#define EACH(n, name, call)                                                 \
	do {                                                                    \
		for(a = 0; a < NB; a++)                                             \
			for(b = 0; b < NB; b++)                                         \
				for(c = 0; c < n; c++) {                                    \
					int x = X[a], y = Y[b], w = 1 + 20 * c, h = 1 + 15 * c; \
					(void)w;                                                \
					(void)h;                                                \
					call;                                                   \
					count(G);                                               \
				}                                                           \
		report(name);                                                       \
	} while(0)
static void edges(void) {
	int a, b, c, d;
	sprite* sp = sprite_create(32, 32);
	sp = sprite_frame_add_bitmap(sp, pix, 0xF81F);
	EACH(1, "gfx_tex_draw      ", gfx_tex_draw(x, y, &tile));
	EACH(1, "sprite_draw       ", sprite_draw(sp, x, y, 0));
	EACH(1, "gfx_font_print    ", gfx_font_print(x, y, &font, "AB"));
	EACH(3, "gfx_rect_fill_draw", gfx_rect_fill_draw(x, y, w, h, 0x1111));
	EACH(3, "gfx_rect_draw     ", gfx_rect_draw(x, y, w, h, 0x1111));
	for(a = 0; a < NB; a++)
		for(b = 0; b < NB; b++)
			for(c = 0; c < NB; c++)
				for(d = 0; d < NB; d++) {
					gfx_line_draw(X[a], Y[b], X[c], Y[d], 0x1111);
					count(3 * 320);
				}
	report("gfx_line_draw     ");
	for(c = 0; c < 6250; c++) {
		int p[6];
		for(a = 0; a < 6; a++)
			p[a] = (a & 1 ? Y : X)[rnd() % NB];
		if(c == 6000)
			report("gfx_tri_draw      ");
		(c < 6000 ? gfx_tri_draw : gfx_tri_fill_draw)(p[0], p[1], p[2], p[3], p[4], p[5], 0x1111);
		count(3 * 320);
	}
	report("gfx_tri_fill_draw ");
}
#define OUT(call)                           \
	do {                                    \
		call;                               \
		P(#call " ecrit ");                 \
		N(outside());                       \
		P(" pixels hors du framebuffer\n"); \
		inside();                           \
	} while(0)
#define IN(call, expected)                     \
	do {                                       \
		call;                                  \
		P(#call " ecrit ");                    \
		N(inside());                           \
		P(" pixels (attendu " expected ")\n"); \
	} while(0)
static void flip(const char* name, u32 w, u32 h, u32 flags) {
	display d;
	u32 i, n = 0;
	void* r;
	for(i = 0; i < SCREEN; i++) { /* chaque pixel de l'image contient ses coordonnées */
		lcd[i] = 0xFFFF;
		src[i] = (i / w) << 9 | i % w;
	}
	d.width = d.stride = w;
	d.height = h;
	d.flags = DISPLAY_FORMAT_RGB565 | flags;
	d.buffer = src;
	d.palette = 0;
	r = display_flip(&d);
	for(i = 0; i < SCREEN; i++)
		n += lcd[i] != 0xFFFF;
	P("flip ");
	P(name);
	P(" : ");
	N(n * 100 / SCREEN);
	P(r ? " % de l'ecran ecrit" : " % de l'ecran ecrit, renvoie NULL");
	if(n) {
		P(", en haut a gauche : pixel (");
		N(lcd[0] & 511);
		P(", ");
		N(lcd[0] >> 9);
		P(") de l'image");
	}
	P("\n");
	gfx_init(&d);
	gfx_render_target_swap();
	if(!gfx_frame_buffer.address)
		P("  apres gfx_render_target_swap(), les dessins suivants vont a l'adresse 0\n");
}
int main(void) {
	int y;
	u32 i;
	_memsys_init();
	inside();
	outside();
	gfx_render_target = &rt;
	edges();
	OUT(gfx_line_draw(0, 239, 319, 240, 1));
	OUT(gfx_line_draw(100, 230, 200, 240, 1));
	OUT(gfx_line_draw(200, 230, 100, 240, 1));
	OUT(gfx_tri_draw(160, 100, 60, 239, 260, 240, 1));
	gfx_line_draw(310, 100, 320, 200, 1);
	for(i = 0, y = 0; y < 240; y++)
		i += mem[G + y * 320] != 0xAAAA;
	inside();
	P("gfx_line_draw(310, 100, 320, 200, 1) ecrit ");
	N(i);
	P(" pixels sur le bord gauche de l'ecran (attendu 0)\n");
	IN(gfx_tri_fill_draw(-10, -10, 700, -10, -10, 500, 1), "76800");
	IN(gfx_rect_fill_draw(20, 20, -30, 10, 1), "200");
	IN(gfx_rect_fill_draw(40, 20, -30, 10, 1), "300");
	for(y = 0; y >= -3; y--) {
		gfx_rect_draw(10, y, 50, 40, 1);
		P("gfx_rect_draw(10, ");
		if(y < 0)
			P("-");
		N(-y);
		P(", 50, 40) : ");
		N(zone(G + 20 * 320, 320));
		P(" pixels sur la ligne 20 (attendu 2)\n");
		inside();
		outside();
	}
	gfx_render_target = &gfx_frame_buffer;
	flip("320x240 HFLIP           ", 320, 240, DISPLAY_HFLIP);
	flip("160x120 STRETCH         ", 160, 120, DISPLAY_STRETCH);
	flip("160x120 STRETCH + HFLIP ", 160, 120, DISPLAY_STRETCH | DISPLAY_HFLIP);
	flip("160x120 STRETCH + VFLIP ", 160, 120, DISPLAY_STRETCH | DISPLAY_VFLIP);
	flip("120x160 STRETCH + ROTATE", 120, 160, DISPLAY_STRETCH | DISPLAY_ROTATE);
	P("strstr(\"abc\", \"\") : decalage ");
	{
		const char* s = "abc";
		N(strstr(s, "") - s);
	}
	P(" (attendu 0)\n");
	for(i = 429496; i < 429498; i++) {
		ticks = i;
		P("clock() au tick ");
		N(i);
		P(" : ");
		N(clock());
		P("\n");
	}
	return 0;
}
