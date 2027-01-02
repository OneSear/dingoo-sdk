/* Miroir, zoom, transparence, cercle et disque : dessins au hasard et à tous les bords exacts d'une petite image, comparés
 * point par point à un modèle, puis durée de chaque fonction. */
#include "bench.h"
#include "edges.h"
/* Image à dessiner avec un effet : une texture, ou les points d'un sprite, dont la couleur key est transparente */
typedef struct {
	const gfx_color* tex;
	const u16* dots;
	int w, h;
	u16 key;
} m_image;
/* Mélange de deux couleurs, composante par composante. a : part de s, sur 32 */
static gfx_color m_mix(gfx_color s, gfx_color d, int a) {
	static const u8 shift[] = {0, sizeof(gfx_color) == 2 ? 5 : 8, sizeof(gfx_color) == 2 ? 11 : 16};
	gfx_color c = 0;
	int i;
	for(i = 0; i < 3; i++) {
		int max = sizeof(gfx_color) == 4 ? 255 : i == 1 ? 63 : 31;
		c |= (gfx_color)(((s >> shift[i] & max) * a + (d >> shift[i] & max) * (32 - a)) / 32) << shift[i];
	}
	return c;
}
static void m_blend(int x, int y, gfx_color c, int alpha) {
	const gfx_texture* t = gfx_render_target;
	if(x >= 0 && x < t->width && y >= 0 && y < t->height)
		m_point(x, y, m_mix(c, ((gfx_color*)t->address)[y * t->width + x], (alpha + 4) / 8));
}
/* Dessine en x, y le point i, j de l'image */
static void m_dot(int x, int y, const m_image* m, int i, int j, int alpha) {
	int n = j * m->w + i;
	if(m->tex)
		m_blend(x, y, m->tex[n], alpha);
	else if(m->dots[n] != m->key)
		m_blend(x, y, m->dots[n], alpha);
}
static void m_flip(int x, int y, const m_image* m, int flip) {
	int i, j;
	for(j = 0; j < m->h; j++)
		for(i = 0; i < m->w; i++)
			m_dot(flip & GFX_FLIP_X ? x + m->w - 1 - i : x + i, flip & GFX_FLIP_Y ? y + m->h - 1 - j : y + j, m, i, j, 255);
}
static void m_alpha(int x, int y, const m_image* m, int alpha) {
	int i, j;
	for(j = 0; j < m->h; j++)
		for(i = 0; i < m->w; i++)
			m_dot(x + i, y + j, m, i, j, alpha);
}
static void m_rect_alpha(int x, int y, int w, int h, gfx_color c, int alpha) {
	int i, j;
	for(j = h < 0 ? h : 0; j < (h < 0 ? 0 : h); j++)
		for(i = w < 0 ? w : 0; i < (w < 0 ? 0 : w); i++)
			m_blend(x + i, y + j, c, alpha);
}
/* Zoom : le pixel i sur n prend la couleur de l'image à la position de son milieu, calculée en virgule fixe. Une taille
 * négative va vers la gauche ou vers le haut, et retourne l'image. */
static int m_zoom(int i, int size, int n) {
	u32 step = ((u32)size << 16) / n;
	return (i * step + step / 2) >> 16;
}
static void m_scaled(int x, int y, int w, int h, const m_image* m) {
	int i, j, aw = w < 0 ? -w : w, ah = h < 0 ? -h : h;
	for(j = 0; j < ah; j++)
		for(i = 0; i < aw; i++)
			m_dot(w < 0 ? x - 1 - i : x + i, h < 0 ? y - 1 - j : y + j, m, m_zoom(i, m->w, aw), m_zoom(j, m->h, ah), 255);
}
/* Disque : les points à moins de r + 0,5 du centre. Cercle : ceux qui touchent un point du dehors. */
static bool m_inside(long long x, long long y, long long r) { return r >= 0 && x * x + y * y <= r * r + r; }
static void m_circle(int cx, int cy, int r, gfx_color c, bool full) {
	int x, y;
	for(y = 0; y < gfx_render_target->height; y++)
		for(x = 0; x < gfx_render_target->width; x++) {
			int i = x - cx, j = y - cy;
			if(m_inside(i, j, r) && (full || !m_inside(i - 1, j, r) || !m_inside(i + 1, j, r) || !m_inside(i, j - 1, r) ||
			                         !m_inside(i, j + 1, r)))
				m_point(x, y, c);
		}
}

/* Couleur au hasard : l'octet inutilisé d'un pixel de 32 bits reste à 0, comme dans une vraie image */
static gfx_color color(void) { return sizeof(gfx_color) == 4 ? rnd() & 0xFFFFFF : rnd(); }
static int between(int a, int b) { return a + (int)(rnd() % (b - a + 1)); }
extern void heap_reset(void);
static u16 dots[64 * 64];
static gfx_color photo[64 * 64 + 1];
static gfx_texture tex;
static m_image m_tex, m_spr;
static sprite* spr;
/* Une nouvelle texture et un nouveau sprite, de la même taille */
static void images(int w, int h) {
	int i, n = w * h, left = 0, longest = 1 + rnd() % 60;
	bool opaque = rnd() & 1;
	tex.width = m_tex.w = m_spr.w = w;
	tex.height = m_tex.h = m_spr.h = h;
	tex.address = photo + (rnd() & 1);
	m_tex.tex = tex.address;
	m_spr.dots = dots;
	m_spr.key = KEY;
	for(i = 0; i < n; i++) {
		photo[i] = color();
		if(!left) {
			left = 1 + rnd() % longest;
			opaque = !opaque;
		}
		left--;
		dots[i] = opaque ? rnd() & 0xF7FF : KEY;
	}
	photo[n] = color();
	heap_reset();
	spr = sprite_frame_add_bitmap(sprite_create(w, h), dots, KEY);
}
/* Le fond doit être varié, pour les mélanges de couleurs */
static void background(void) {
	int i;
	for(i = 0; i < W * H; i++)
		A[G * W + i] = B[G * W + i] = color();
}
/* Position au hasard, souvent collée à un bord. s : taille du dessin, m : celle de l'image */
static int place(int s, int m) { return rnd() & 1 ? pos(rnd() % NP, s, m) : between(-s - 2, m + 2); }
static void flips(bool sprites) {
	static const u8 w[] = {1, 2, 3, 5, 23, 24, 25, 31, 32, 33, 47}, h[] = {1, 2, 7, 30, 33};
	u32 i, j, a, b, flip;
	for(i = 0; i < 11; i++)
		for(j = 0; j < 5; j++)
			for(flip = 0; flip < 4; flip++) {
				images(w[i], h[j]);
				for(a = 0; a < NP; a++)
					for(b = (a + flip) % 6; b < NP; b += 6) {
						int x = pos(a, w[i], W), y = pos(b, h[j], H);
						if(sprites)
							BOTH(sprite_draw_flip(spr, x, y, 0, flip), m_flip(x, y, &m_spr, flip));
						else
							BOTH(gfx_tex_draw_flip(x, y, &tex, flip), m_flip(x, y, &m_tex, flip));
					}
			}
	report(sprites ? "sprite_draw_flip        " : "gfx_tex_draw_flip       ");
}
static void zooms(bool sprites) {
	int k;
	for(k = 0; k < 4000; k++) {
		int w = between(-70, 70), h = between(-70, 70), x, y;
		if(k % 4 == 0)
			images(between(1, 47), between(1, 40));
		if(rnd() % 4 == 0)
			w = tex.width * between(-3, 3);
		if(rnd() % 4 == 0)
			h = tex.height * between(-3, 3);
		x = w < 0 ? place(-w, W) - w : place(w, W);
		y = h < 0 ? place(-h, H) - h : place(h, H);
		if(sprites)
			BOTH(sprite_draw_scaled(spr, x, y, w, h, 0), m_scaled(x, y, w, h, &m_spr));
		else
			BOTH(gfx_tex_draw_scaled(x, y, w, h, &tex), m_scaled(x, y, w, h, &m_tex));
	}
	report(sprites ? "sprite_draw_scaled      " : "gfx_tex_draw_scaled     ");
}
/* 0 : texture, 1 : sprite, 2 : rectangle */
static void alphas(int what) {
	static const u8 usual[] = {0, 3, 4, 123, 124, 128, 131, 132, 251, 252, 255};
	int k;
	background();
	for(k = 0; k < 4000; k++) {
		int alpha = k & 1 ? rnd() & 255 : usual[rnd() % sizeof usual], w = between(-40, 40), h = between(-40, 40), x, y;
		gfx_color c = color();
		if(k % 4 == 0)
			images(between(1, 47), between(1, 40));
		if(k % 32 == 0)
			background();
		if(what < 2) {
			x = place(tex.width, W);
			y = place(tex.height, H);
		} else {
			x = w < 0 ? place(-w, W) - w : place(w, W);
			y = h < 0 ? place(-h, H) - h : place(h, H);
		}
		if(what == 0)
			BOTH(gfx_tex_draw_alpha(x, y, &tex, alpha), m_alpha(x, y, &m_tex, alpha));
		if(what == 1)
			BOTH(sprite_draw_alpha(spr, x, y, 0, alpha), m_alpha(x, y, &m_spr, alpha));
		if(what == 2)
			BOTH(gfx_rect_fill_draw_alpha(x, y, w, h, c, alpha), m_rect_alpha(x, y, w, h, c, alpha));
	}
	report(what == 0 ? "gfx_tex_draw_alpha      " : what == 1 ? "sprite_draw_alpha       " : "gfx_rect_fill_draw_alpha");
}
static void circles(bool full) {
	static const int big[] = {100, 999, 32766, 32767};
	int k;
	for(k = 0; k < 2000; k++) {
		int r = between(-2, 40), x = between(-r - 2, W + r + 2), y = between(-r - 2, H + r + 2);
		gfx_color c = color();
		if(k % 100 == 0) { /* un bord ou le centre d'un très grand cercle */
			r = big[k / 100 % 4];
			x = k & 1 ? between(0, W) : between(0, W) - r;
			y = between(0, H);
		}
		BOTH((full ? gfx_circle_fill_draw : gfx_circle_draw)(x, y, r, c), m_circle(x, y, r, c, full));
	}
	/* Ceux qui touchent un bord, et ceux qui le dépassent d'un point : un cercle entier est dessiné autrement que les autres */
	for(k = 0; k < 16 * (H / 2); k++) {
		int r = k / 16, x = k & 1 ? r - (k >> 1 & 1) : W - 1 - r + (k >> 1 & 1), y = k & 4 ? r - (k >> 3 & 1) : H - 1 - r + (k >> 3 & 1);
		BOTH((full ? gfx_circle_fill_draw : gfx_circle_draw)(x, y, r, k), m_circle(x, y, r, k, full));
	}
	report(full ? "gfx_circle_fill_draw    " : "gfx_circle_draw         ");
}
int main(void) {
	gfx_render_target = &rt;
	flips(false);
	flips(true);
	zooms(false);
	zooms(true);
	alphas(0);
	alphas(1);
	alphas(2);
	circles(false);
	circles(true);
	return 0;
}
