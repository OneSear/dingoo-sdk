/* Images TGA et sprites (parties 3.4 et 6.1) : pixels lus dans chaque sorte de TGA, image ou sprite enregistré puis relu,
 * appels au firmware et durée. */
#include "bench.h"
#include <stdlib.h>
#include <sml/graphics.h>
#include <sml/sprite.h>
#define FILE_MAX (18 + 255 + 320 * 240 * 4 * 2)
#include "fsys.h"
static u16 want[320 * 240];
/* Un pixel du fichier, et la couleur qui doit s'afficher */
static u16 pixel(u8* p, int bpp) {
	u32 v = rnd();
	p[0] = v;
	p[1] = v >> 8;
	if(bpp == 16) /* 1 bit de transparence, puis 5 bits par couleur */
		return ((v & 0x7C00) << 1) | ((v & 0x3E0) << 1) | ((v >> 4) & 0x20) | (v & 0x1F);
	p[2] = v >> 16;
	if(bpp == 32)
		p[3] = v >> 24;
	return ((v >> 8) & 0xF800) | ((v >> 5) & 0x07E0) | ((v >> 3) & 0x1F);
}
static void make(int w, int h, int ident, int bpp, bool rle, bool down) {
	int i, n = 0, x, y, bytes = bpp / 8;
	u8* p = file;
	for(i = 0; i < 18 + ident; i++)
		*p++ = i < 18 ? 0 : 0x33;
	file[0] = ident;
	file[2] = rle ? 10 : 2;
	file[12] = w;
	file[13] = w >> 8;
	file[14] = h;
	file[15] = h >> 8;
	file[16] = bpp;
	file[17] = (down ? 0x20 : 0) | (bpp == 32 ? 8 : 0);
	for(i = 0; i < w * h; i += n) {
		u8 head = rnd(); /* paquet : 1 à 128 pixels, répétés ou non */
		n = rle ? (head & 127) + 1 : 1;
		if(n > w * h - i)
			n = w * h - i;
		if(rle)
			*p++ = (head & 128) | (n - 1);
		for(x = 0; x < n; x++) {
			static u16 c;
			if(!rle || !x || !(head & 128)) {
				c = pixel(p, bpp);
				p += bytes;
			}
			y = down ? (i + x) / w : h - 1 - (i + x) / w;
			want[y * w + (i + x) % w] = c;
		}
	}
	file_size = p - file;
}
static void load(const char* n, int w, int h, int ident, int bpp, bool rle, bool down) {
	gfx_texture* t;
	u32 i, ok = 0;
	make(w, h, ident, bpp, rle, down);
	t = gfx_tex_load_tga_from_buffer(file, file_size);
	for(i = 0; t && t->width == w && i < (u32)(w * h); i++)
		ok += ((u16*)t->address)[i] == want[i];
	out(1, n);
	outu(1, ok * 100 / (w * h), 3);
	out(1, " % de pixels justes\n");
	heap_reset();
}
/* Image enregistrée puis relue, avec ou sans la mémoire qu'il faut pour la convertir en une fois */
extern bool heap_may_fail;
static void save(const char* n, bool full) {
	gfx_texture *t = gfx_tex_allocate(50, 40), *r;
	u32 i, calls;
	bool ok;
	for(i = 0; i < 50 * 40; i++)
		((u16*)t->address)[i] = want[i] = rnd();
	heap_may_fail = full;
	while(full && malloc(1000)) {
	}
	file_calls = 0;
	ok = gfx_tex_save_tga("/a.tga", t) && file_size == 18 + 50 * 40 * 3;
	calls = file_calls;
	heap_may_fail = false;
	heap_reset();
	r = gfx_tex_load_tga("/a.tga");
	ok = ok && r && r->width == 50 && r->height == 40 && !memcmp(r->address, want, 50 * 40 * 2);
	out(1, n);
	out(1, ok ? "juste, " : "faux, ");
	outu(1, calls, 0);
	out(1, " appels au firmware\n");
	heap_reset();
}
static void save_sprite(void) {
	sprite *s = sprite_create(40, 30), *r[2];
	u32 i, k, n, ok = 0;
	for(k = 0; k < 3; k++) {
		for(i = 0; i < 40 * 30; i++)
			want[i] = i % 7 < k * 3 ? 0xF81F : rnd();
		s = sprite_frame_add_bitmap(s, want, 0xF81F);
	}
	sprite_save(s, "/a.spr");
	r[0] = sprite_load("/a.spr");
	r[1] = sprite_load_from_buffer(file, file_size);
	for(i = 0; i < 2; i++)
		for(k = 0; r[i] && r[i]->width == 40 && r[i]->height == 30 && k < 3; k++) {
			n = sprite_frame_len(s, k);
			ok += sprite_frame_len(r[i], k) == n && !memcmp(r[i]->frame_data[k], s->frame_data[k], n * 2);
		}
	out(1, "sprite enregistre puis relu : ");
	outu(1, ok, 0);
	out(1, " images justes sur 6\n");
	heap_reset();
}
int main(void) {
	u32 a;
	gfx_texture* t;
	load("TGA 24 bits                       : ", 50, 40, 0, 24, false, false);
	load("TGA 24 bits, de haut en bas       : ", 50, 40, 0, 24, false, true);
	load("TGA 24 bits, champ identification : ", 50, 40, 5, 24, false, false);
	load("TGA 16 bits                       : ", 50, 40, 0, 16, false, false);
	load("TGA 32 bits                       : ", 50, 40, 0, 32, false, true);
	load("TGA 24 bits, compresse            : ", 50, 40, 0, 24, true, false);
	load("TGA 16 bits, compresse            : ", 51, 40, 9, 16, true, true);
	load("TGA 32 bits, compresse            : ", 51, 40, 0, 32, true, false);
	save("TGA enregistre puis relu                    : ", false);
	save("TGA enregistre puis relu, memoire presque pleine : ", true);
	save_sprite();
	make(320, 240, 0, 24, false, false);
	file_calls = 0;
	COLDRUN(a, t = gfx_tex_load_tga("/a.tga"));
	out(1, "TGA 320x240 : ");
	outu(1, file_calls, 0);
	out(1, " appels au firmware, image ");
	out(1, memcmp(t->address, want, 153600) ? "fausse\n" : "juste\n");
	row("chargement TGA 320x240 (firmware compte pour presque rien)", a);
	return 0;
}
