/* Versions réécrites du dessin (src/sml/graphics.c et sprite.c) : mêmes paramètres, mêmes pixels,
 * mais on découpe la zone une seule fois, puis on travaille par lignes entières. */
#include <sml/graphics.h>
#include <sml/sprite.h>
typedef uint32_t __attribute__((may_alias)) w32;
extern void* n_memcpy(void*, const void*, size_t);

static inline void fill16(uint16_t* d, uint16_t c, int n) {
	uint32_t w = c | ((uint32_t)c << 16);
	w32* p;
	if(((uintptr_t)d & 2) && n > 0) {
		*d++ = c;
		n--;
	}
	p = (w32*)d;
	for(; n >= 16; n -= 16, p += 8) {
		p[0] = w;
		p[1] = w;
		p[2] = w;
		p[3] = w;
		p[4] = w;
		p[5] = w;
		p[6] = w;
		p[7] = w;
	}
	for(; n >= 2; n -= 2)
		*p++ = w;
	if(n > 0)
		*(uint16_t*)p = c;
}
static inline void copy16(uint16_t* d, const uint16_t* s, int n) {
	if(n >= 24) {
		n_memcpy(d, s, n << 1);
		return;
	}
	for(; n >= 4; n -= 4, d += 4, s += 4) {
		uint32_t a = s[0], b = s[1], c = s[2], e = s[3];
		d[0] = a;
		d[1] = b;
		d[2] = c;
		d[3] = e;
	}
	while(n-- > 0)
		*d++ = *s++;
}
void n_gfx_tex_draw(int16_t inX, int16_t inY, gfx_texture* t) {
	int x = inX, y = inY, w, h, tw, sw;
	uint16_t* d;
	const uint16_t* s;
	if(t == NULL)
		return;
	tw = w = t->width;
	h = t->height;
	sw = gfx_render_target->width;
	s = t->address;
	if(x < 0) {
		s -= x;
		w += x;
		x = 0;
	}
	if(y < 0) {
		s -= y * tw;
		h += y;
		y = 0;
	}
	if(w > sw - x)
		w = sw - x;
	if(h > gfx_render_target->height - y)
		h = gfx_render_target->height - y;
	if(w <= 0)
		return;
	d = (uint16_t*)gfx_render_target->address + y * sw + x;
	for(; h > 0; h--, d += sw, s += tw)
		copy16(d, s, w);
}
void n_gfx_rect_fill_draw(int16_t inX, int16_t inY, int16_t inWidth, int16_t inHeight, gfx_color inColor) {
	int x = inX, y = inY, w = inWidth, h = inHeight, sw = gfx_render_target->width, sh = gfx_render_target->height;
	uint16_t* d;
	if((x + w) <= 0 || x >= sw || (y + h) <= 0 || y >= sh)
		return;
	if(w < 0) {
		x += w;
		w = -w;
	}
	if(h < 0) {
		y += h;
		h = -h;
	}
	if(x < 0) {
		w += x;
		x = 0;
	}
	if(x + w > sw)
		w = sw - x;
	if(y < 0) {
		h += y;
		y = 0;
	}
	if(y + h > sh)
		h = sh - y;
	d = (uint16_t*)gfx_render_target->address + y * sw + x;
	for(; h > 0; h--, d += sw)
		fill16(d, inColor, w);
}
void n_gfx_font_print(int16_t inX, int16_t inY, gfx_font* f, char* str) {
	const uint8_t* c = (const uint8_t*)str;
	int tx = inX, ty = inY, gw, gh, fw, sw, sh;
	const uint16_t* font;
	uint16_t* dst;
	uint16_t key;
	if(f == NULL || str == NULL || f->texture == NULL)
		return;
	fw = f->texture->width;
	gw = fw >> 4;
	gh = f->texture->height >> 4;
	font = f->texture->address;
	key = f->colorKey;
	sw = gfx_render_target->width;
	sh = gfx_render_target->height;
	dst = gfx_render_target->address;
	for(; *c; c++) {
		int ch = *c, w, h;
		const uint16_t* s;
		uint16_t* d;
		if(ch == ' ') {
			tx = (int16_t)(tx + gw);
			continue;
		}
		if(ch == '\t') {
			tx = (int16_t)(tx + (gw << 2));
			continue;
		}
		if(ch == '\r') {
			tx = inX;
			continue;
		}
		if(ch == '\n') {
			tx = inX;
			ty = (int16_t)(ty + gh);
			continue;
		}
		w = sw - tx < gw ? sw - tx : gw;
		h = sh - ty < gh ? sh - ty : gh;
		if(tx >= 0 && ty >= 0 && w > 0 && h > 0) {
			s = font + (ch >> 4) * gh * fw + (ch & 15) * gw;
			d = dst + ty * sw + tx;
			if(f->colorize) {
				uint32_t col = f->fontColor;
				for(; h; h--, s += fw - w, d += sw - w) {
					const uint16_t* e = s + w;
					do {
						uint32_t p = *s++;
						d++;
						if(p != key)
							d[-1] = ~p | col;
					} while(s < e);
				}
			} else
				for(; h; h--, s += fw - w, d += sw - w) {
					const uint16_t* e = s + w;
					do {
						uint32_t p = *s++;
						d++;
						if(p != key)
							d[-1] = p;
					} while(s < e);
				}
		}
		tx = (int16_t)(tx + gw);
	}
}
void n_sprite_draw(sprite* sp, int16_t inX, int16_t inY, uint16_t inFrame) {
	const uint16_t* p;
	int w, h, sw, sh, x = 0, y = 0;
	uint16_t* base;
	if(sp == NULL || inFrame >= sp->frame_count)
		return;
	w = sp->width;
	h = sp->height;
	sw = gfx_render_target->width;
	sh = gfx_render_target->height;
	if(inX >= sw || inY >= sh || inX + w < 0 || inY + h < 0)
		return;
	p = sp->frame_data[inFrame];
	base = gfx_render_target->address;
	while(y < h) {
		int n = *p++;
		if(n & 0x8000) {
			for(n &= 0x7fff; n > 0;) {
				int run = w - x, sy = inY + y;
				if(run > n)
					run = n;
				if((unsigned)sy < (unsigned)sh) {
					int a = inX + x, b = a + run;
					const uint16_t* q = p;
					if(a < 0) {
						q -= a;
						a = 0;
					}
					if(b > sw)
						b = sw;
					if(a < b)
						copy16(base + sy * sw + a, q, b - a);
				}
				p += run;
				n -= run;
				x += run;
				if(x >= w) {
					x = 0;
					y++;
				}
			}
		} else {
			x += n;
			while(x >= w) {
				x -= w;
				y++;
			}
		}
	}
}
