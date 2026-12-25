/* Chargement d'une image TGA : appels au firmware et durée (partie 3.4). */
#include "bench.h"
#include <stdio.h>
#include <stdlib.h>
#include <sml/graphics.h>
char* _app_path = ""; /* défini par entry_point.c dans une vraie application */
static u8 file[18 + 320 * 240 * 3];
static u32 pos, calls;
void* fsys_fopen(const char* a, const char* b) {
	(void)a;
	(void)b;
	pos = 0;
	return (void*)4;
}
int fsys_feof(void* f) {
	(void)f;
	calls++;
	return pos >= sizeof file;
}
int fsys_fclose(void* f) {
	(void)f;
	calls++;
	return 0;
}
extern void* n_memcpy(void*, const void*, size_t);
int fsys_fread(void* p, size_t s, size_t n, void* f) {
	u32 k = s * n;
	(void)f;
	calls++;
	if(k == 1)
		*(u8*)p = file[pos];
	else
		n_memcpy(p, file + pos, k);
	pos += k;
	return n;
}
static u16 rd16(const u8* p) { return p[0] | (p[1] << 8); }
/* même résultat que gfx_tex_load_tga(), avec une seule lecture par ligne */
static gfx_texture* n_load(const char* path) {
	u8 h[18];
	FILE* f = fopen(path, "rb");
	int w, ht, j, i;
	gfx_texture* t;
	u8* line;
	if(!f)
		return NULL;
	fread(h, 1, 18, f);
	w = rd16(h + 12);
	ht = rd16(h + 14);
	t = malloc(sizeof(gfx_texture) + w * ht * 2);
	line = malloc(w * 3);
	if(!t || !line) {
		fclose(f);
		return NULL;
	}
	t->address = t + 1;
	t->width = w;
	t->height = ht;
	for(j = 0; j < ht; j++) {
		u16* d = (u16*)t->address + ((h[17] & 0x20) ? j : ht - 1 - j) * w;
		const u8* s = line;
		fread(line, 3, w, f);
		for(i = 0; i < w; i++, s += 3)
			*d++ = ((s[2] & 0xF8) << 8) | ((s[1] & 0xFC) << 3) | (s[0] >> 3);
	}
	free(line);
	fclose(f);
	return t;
}
int main(void) {
	u32 i, a, b, ca, cb;
	gfx_texture *t, *u;
	for(i = 0; i < sizeof file; i++)
		file[i] = rnd();
	for(i = 0; i < 18; i++)
		file[i] = 0;
	file[2] = 2;
	file[12] = 320 & 255;
	file[13] = 320 >> 8;
	file[14] = 240;
	file[16] = 24;
	calls = 0;
	COLDRUN(a, t = gfx_tex_load_tga("/a.tga"));
	ca = calls;
	calls = 0;
	COLDRUN(b, u = n_load("/a.tga"));
	cb = calls;
	out(1, "TGA ecart=");
	outu(1, crc(t->address, 153600) != crc(u->address, 153600), 0);
	out(1, " appels firmware : SDK=");
	outu(1, ca, 0);
	out(1, " par lignes=");
	outu(1, cb, 0);
	out(1, "\n");
	row("chargement TGA 320x240 (firmware compte pour ~0)", a, b);
	return 0;
}
