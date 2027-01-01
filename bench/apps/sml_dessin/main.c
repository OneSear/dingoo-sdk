/* Dessin de la SML : écrans que gfx_init() accepte ou refuse, lignes et triangles bien plus larges que l'écran, images enregistrées
 * sur une carte pleine (le mini-firmware s'arrête à 1 Mo), palette allouée par display_create(). Durée des lignes et triangles. */
#include "bench.h"
#include <stdio.h>
#include <string.h>
#include <sml/display.h>
#include <sml/graphics.h>
#include <sml/sprite.h>
#define W 320
#define H 240
static char line[160];
static gfx_color pixels[700 * 700];

static void check(const char* name, int32_t got, int32_t want) {
	if(got == want)
		sprintf(line, "%s : ok\n", name);
	else
		sprintf(line, "%s : FAUX (obtenu %d, attendu %d)\n", name, (int)got, (int)want);
	out(2, line);
}

static void displays(void) {
	static const struct {
		const char* name;
		u32 format;
		int accepted;
	} t[] = {{"gfx_init(), ecran RGB565 accepte", DISPLAY_FORMAT_RGB565, 1},     {"gfx_init(), ecran RGBA4444 accepte", DISPLAY_FORMAT_RGBA4444, 1},
	         {"gfx_init(), ecran CLUT8 refuse", DISPLAY_FORMAT_CLUT8, 0},         {"gfx_init(), ecran GRAY4 refuse", DISPLAY_FORMAT_GRAY4, 0},
	         {"gfx_init(), ecran RGB888 refuse", DISPLAY_FORMAT_RGB888, 0}};
	int i, bad = 0;
	display* d;
	for(i = 0; i < 5; i++) {
		d = display_create(W, H, W, t[i].format, NULL, NULL);
		check(t[i].name, gfx_init(d), t[i].accepted);
		display_delete(d);
	}

	/* Lignes de 200 pixels espacées de 256 : on dessine (199, 99), le coin du bas, qui doit se retrouver à sa place. */
	d = display_create(200, 100, 256, DISPLAY_FORMAT_RGB565, NULL, NULL);
	gfx_init(d);
	gfx_render_target_clear(0);
	gfx_point_draw(199, 99, 0x1234);
	check("ecran de 200x100, lignes espacees de 256 : point a sa place", ((gfx_color*)d->buffer)[99 * 256 + 199], 0x1234);
	gfx_render_target_clear(0);
	gfx_rect_fill_draw(10, 20, 30, 40, 0x1234);
	for(i = 0; i < 256 * 100; i++)
		bad += ((gfx_color*)d->buffer)[i] != (i % 256 >= 10 && i % 256 < 40 && i / 256 >= 20 && i / 256 < 60 ? 0x1234 : 0);
	check("   rectangle, pixels faux", bad, 0);
	display_delete(d);

	d = display_create(W, H, W, DISPLAY_FORMAT_CLUT8 | DISPLAY_PALETTE_STATIC, NULL, NULL);
	check("palette allouee par display_create(), que display_delete() doit liberer", (d->flags & DISPLAY_PALETTE_STATIC) == 0, 1);
	display_delete(d);
}

/* Abscisse, en 1/65536 de pixel, du côté a-b à la hauteur y */
static int64_t cross(const int16_t* x, const int16_t* y, int a, int b, int at) {
	return ((int64_t)x[a] << 16) + ((int64_t)(at - y[a]) * (x[b] - x[a]) * 65536) / (y[b] - y[a]);
}
#define NEAR 104858 /* 1,6 pixel : la précision demandée */
#define SHOWN(i, j) (pixels[(j) * W + (i)] != 0)

static void wide_lines(void) {
	static const int16_t t[][4] = {
	    {-25809, -29960, 23043, 26721}, {-26600, -20564, 31852, 24622}, {22049, -28671, -14064, 18922},  {15795, 15780, -18168, -18609},
	    {32184, 25408, -13044, -10459}, {25493, -20037, -25552, 20389}, {-24930, 22064, 28472, -24987}, {24311, 29641, -24303, -29332},
	    {-32768, 0, 32767, 239},        {-300, -200, 500, 400}};
	char name[80];
	int n, i, k;
	for(n = 0; n < (int)(sizeof t / sizeof *t); n++) {
		int16_t x[2] = {t[n][0], t[n][2]}, y[2] = {t[n][1], t[n][3]};
		int dx = x[1] - x[0], dy = y[1] - y[0], steep = (dy < 0 ? -dy : dy) >= (dx < 0 ? -dx : dx), missing = 0;
		memset(pixels, 0, W * H * 2);
		gfx_line_draw(x[0], y[0], x[1], y[1], 1);
		for(i = 0; i < (steep ? H : W); i++) {
			int at = (steep ? cross(x, y, 0, 1, i) : cross(y, x, 0, 1, i)) >> 16, found = 0;
			if(at < 2 || at >= (steep ? W : H) - 3)
				continue;
			for(k = at - 1; k <= at + 2; k++)
				found |= steep ? SHOWN(k, i) : SHOWN(i, k);
			missing += !found;
		}
		sprintf(name, "ligne (%d, %d) - (%d, %d), pixels qui manquent", x[0], y[0], x[1], y[1]);
		check(name, missing, 0);
	}
}

static int16_t far(int size) { return rnd() % 3 ? (int16_t)rnd() : (int16_t)(rnd() % size); }
static bool triangle_ok(const int16_t* x, const int16_t* y) {
	int i, j, e, top = y[0], bottom = y[0];
	for(e = 1; e < 3; e++) {
		top = y[e] < top ? y[e] : top;
		bottom = y[e] > bottom ? y[e] : bottom;
	}
	memset(pixels, 0, W * H * 2);
	gfx_tri_fill_draw(x[0], y[0], x[1], y[1], x[2], y[2], 1);
	for(j = 0; j < H; j++) {
		int64_t left = 1LL << 40, right = -left;
		if(j == top || j == bottom)
			continue;
		for(e = 0; e < 3; e++) {
			int a = e, b = (e + 1) % 3;
			if((y[a] < j) != (y[b] < j) || y[a] == j) {
				int64_t v = y[a] == j ? (int64_t)x[a] << 16 : cross(x, y, a, b, j);
				left = v < left ? v : left;
				right = v > right ? v : right;
			}
		}
		for(i = 0; i < W; i++) {
			int64_t v = (int64_t)i << 16;
			if(SHOWN(i, j) ? v < left - NEAR || v > right + NEAR : v > left + NEAR && v < right - NEAR)
				return false;
		}
	}
	return true;
}
static void wide_triangles(void) {
	int n, bad = 0;
	static const int16_t x[3] = {24090, -26111, 25028}, y[3] = {199, 125, -30508};
	check("triangle (24090, 199) (-26111, 125) (25028, -30508) juste", triangle_ok(x, y), 1);
	for(n = 0; n < 200; n++) {
		int16_t a[3], b[3];
		int k;
		for(k = 0; k < 3; k++) {
			a[k] = far(W);
			b[k] = far(H);
		}
		bad += !triangle_ok(a, b);
	}
	check("200 triangles dans -32768..32767, nombre de faux", bad, 0);
}

static void durations(void) {
	/* Des lignes et des triangles ordinaires, puis les très larges */
	u32 c;
	WARMRUN(c, gfx_line_draw(10, 10, 200, 100, 1));
	row("ligne (10, 10) - (200, 100)", c);
	WARMRUN(c, gfx_line_draw(-10, -10, 400, 300, 1));
	row("ligne (-10, -10) - (400, 300)", c);
	WARMRUN(c, gfx_line_draw(-26600, -20564, 31852, 24622, 1));
	row("ligne (-26600, -20564) - (31852, 24622)", c);
	WARMRUN(c, gfx_tri_fill_draw(10, 10, 110, 60, 30, 110, 1));
	row("triangle de 100x100", c);
	WARMRUN(c, gfx_tri_fill_draw(10, 10, 14, 12, 8, 15, 1));
	row("triangle de 6x5", c);
	WARMRUN(c, gfx_tri_fill_draw(24090, 199, -26111, 125, 25028, -30508, 1));
	row("triangle de 51139x30707", c);
}

static void full_card(void) {
	gfx_texture big = {pixels, 700, 700}, small = {pixels, 40, 30};
	sprite *s = sprite_create(400, 400), *few = sprite_create(40, 30);
	int i;
	memset(pixels, 0x55, sizeof pixels);
	check("gfx_tex_save_tga(), image de 40x30", gfx_tex_save_tga("small.tga", &small), 1);
	if(ALONE) /* sur la console, il reste de la place */
		check("gfx_tex_save_tga(), carte pleine", gfx_tex_save_tga("big.tga", &big), 0);
	few = sprite_frame_add_bitmap(few, pixels, 0);
	check("sprite_save(), image de 40x30", sprite_save(few, "small.spr"), 1);
	for(i = 0; i < 4; i++)
		s = sprite_frame_add_bitmap(s, pixels, 0);
	if(ALONE)
		check("sprite_save(), carte pleine", sprite_save(s, "big.spr"), 0);
	sprite_delete(few);
	sprite_delete(s);
}

int main(void) {
	gfx_texture screen = {pixels, W, H};
	displays();
	gfx_render_target_set(&screen);
	wide_lines();
	wide_triangles();
	durations();
	full_card();
	check("gfx_init(NULL)", gfx_init(NULL), 0); /* lisait à l'adresse 0 */
	return 0;
}
