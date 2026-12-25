/* Dessins de référence, point par point et sans optimisation : ce que les fonctions du SDK doivent produire. */
#include <sml/graphics.h>
#include <sml/sprite.h>
static void m_point(int x, int y, gfx_color c) {
	const gfx_texture* t = gfx_render_target;
	if(x >= 0 && x < t->width && y >= 0 && y < t->height)
		((gfx_color*)t->address)[y * t->width + x] = c;
}
static void m_tex_draw(int x, int y, const gfx_texture* t) {
	const gfx_color* p = t->address;
	int i, j;
	for(j = 0; j < t->height; j++)
		for(i = 0; i < t->width; i++)
			m_point(x + i, y + j, *p++);
}
/* Image dont la couleur key est transparente : ce que doit afficher un sprite */
static void m_sprite_draw(int x, int y, const u16* p, int w, int h, u16 key) {
	int i, j;
	for(j = 0; j < h; j++)
		for(i = 0; i < w; i++, p++)
			if(*p != key)
				m_point(x + i, y + j, *p);
}
/* Rectangle plein ou contour. Une taille négative s'étend vers la gauche ou vers le haut. */
static void m_rect(int x, int y, int w, int h, gfx_color c, bool full) {
	int i, j;
	if(w < 0) {
		x += w;
		w = -w;
	}
	if(h < 0) {
		y += h;
		h = -h;
	}
	for(j = 0; j < h; j++)
		for(i = 0; i < w; i++)
			if(full || !i || !j || i == w - 1 || j == h - 1)
				m_point(x + i, y + j, c);
}
static void m_font_print(int x0, int y, const gfx_font* f, const char* s) {
	const gfx_color* pix = f->texture->address;
	int w = f->texture->width >> 4, h = f->texture->height >> 4, x = x0, i, j;
	for(; *s; s++) {
		u8 c = *s;
		if(c == '\n')
			y += h;
		if(c == '\n' || c == '\r')
			x = x0;
		else if(c == ' ')
			x += w;
		else if(c == '\t')
			x += w * 4;
		else {
			for(j = 0; j < h; j++)
				for(i = 0; i < w; i++) {
					gfx_color p = pix[((c >> 4) * h + j) * f->texture->width + (c & 15) * w + i];
					if(p != f->colorKey)
						m_point(x + i, y + j, f->colorize ? ~p | f->fontColor : p);
				}
			x += w;
		}
	}
}
/* Ligne et triangle : mêmes calculs que le SDK, qui ne dessine pas le dernier point */
static void m_line(int x0, int y0, int x1, int y1, gfx_color c) {
	int dx = x1 - x0, dy = y1 - y0, step, p, i;
	bool steep = (dy < 0 ? -dy : dy) >= (dx < 0 ? -dx : dx);
	if(steep ? dy < 0 : dx < 0) {
		m_line(x1, y1, x0, y0, c);
		return;
	}
	if(!(steep ? dy : dx))
		return;
	step = steep ? (dx << 16) / dy : (dy << 16) / dx;
	p = ((steep ? x0 : y0) << 16) + 0x8000;
	for(i = 0; i < (steep ? dy : dx); i++, p += step)
		if(steep)
			m_point(p >> 16, y0 + i, c);
		else
			m_point(x0 + i, p >> 16, c);
}
static void m_tri(int x0, int y0, int x1, int y1, int x2, int y2, gfx_color c) {
	m_line(x0, y0, x1, y1, c);
	m_line(x1, y1, x2, y2, c);
	m_line(x2, y2, x0, y0, c);
}
static void m_tri_fill(int x0, int y0, int x1, int y1, int x2, int y2, gfx_color c) {
	int t, y, x, a, b, d01, d02, d12;
	bool right; /* le sommet du milieu est à droite du grand côté */
#define SWAP(i, j) (t = x##i, x##i = x##j, x##j = t, t = y##i, y##i = y##j, y##j = t)
	if(y0 > y1)
		SWAP(0, 1);
	if(y0 > y2)
		SWAP(0, 2);
	if(y1 > y2)
		SWAP(1, 2);
	right = (x1 - x0) * (y2 - y0) > (x2 - x0) * (y1 - y0);
	d01 = y1 > y0 ? (x1 - x0) * 65536 / (y1 - y0) : 0;
	d02 = y2 > y0 ? (x2 - x0) * 65536 / (y2 - y0) : 0;
	d12 = y2 > y1 ? (x2 - x1) * 65536 / (y2 - y1) : 0;
	for(y = y0; y < y2; y++) {
		a = (x0 * 65536 + 0x8000 + (y - y0) * d02) >> 16;
		b = (y < y1 ? x0 * 65536 + 0x8000 + (y - y0) * d01 : x1 * 65536 + 0x8000 + (y - y1) * d12) >> 16;
		for(x = right ? a : b; x < (right ? b : a); x++)
			m_point(x, y, c);
	}
}
