/* Programme qui ne donne jamais DISPLAY_STRETCH ni DISPLAY_LINES à display_create() : les boucles de scale.h, 42 Ko, ne sont pas dedans
 * (voir sml/display.h). S'il change d'avis ensuite, toutes les images s'affichent quand même à leur place, centrées, étirées ou
 * lissées, d'un coup ou ligne par ligne. Chaque point d'une image a une couleur à lui : sa place sur l'écran se vérifie point par point. */
#include "bench.h"
#include "memoire.h"
#include <string.h>
#include <dingoo/slcd.h>
#include <sml/display.h>
#include <sml/scale.h>
#define DW 320
#define DH 240

extern __typeof__(scale_linear) scale_linear __attribute__((weak));
extern __typeof__(scale_256_nearest) scale_256_nearest __attribute__((weak));

static u16 image[DW * DH] __attribute__((aligned(32)));
static u8 bytes[DW * DH] __attribute__((aligned(32)));
static u16 palette[256] __attribute__((aligned(4)));
static u16 first[DW * DH];
static u32 firmware; /* ce que coûte _lcd_set_frame() dans le mini-firmware, qui recopie l'image et en fait la somme */

static void check(const char* what, u32 bad) {
	out(2, what);
	if(bad) {
		out(2, " : FAUX (obtenu ");
		outu(2, bad, 0);
		out(2, ", attendu 0)\n");
	} else
		out(2, " : ok\n");
}
/* Affiche l'image, d'un coup ou huit lignes à la fois. _display_create_plain() est la fonction qui remplace display_create() */
static void show(u32 w, u32 h, u32 flags, const void* pixels, void* colors, int lines) {
	u32 y, size = (flags & 15) == DISPLAY_FORMAT_RGB565 ? 2 : 1;
	display* d = _display_create_plain(w, h, 0, flags | (lines ? DISPLAY_LINES : 0), lines ? NULL : (void*)pixels, colors);
	memset(_lcd_get_frame(), 0x55, DW * DH * 2);
	if(!d)
		return;
	for(y = 0; lines && y < h; y += 8)
		display_lines(d, y, h - y < 8 ? h - y : 8, (const u8*)pixels + y * w * size);
	display_flip(d);
	display_delete(d);
}
static void cost(const char* name, u32 w, u32 h, u32 flags, const void* pixels, void* colors) {
	display* d = _display_create_plain(w, h, 0, flags, (void*)pixels, colors);
	u32 c;
	display_flip(d);
	COLDRUN(c, display_flip(d));
	row(name, c - firmware);
	display_delete(d);
}
/* Points qui ne viennent pas du bon endroit de l'image, à un point près quand elle est étirée, ou qui ne sont pas noirs autour */
static u32 misplaced(u32 w, u32 h, int aw, int ah) {
	const u16* lcd = _lcd_get_frame();
	int x, y, left = (DW - aw) / 2, top = (DH - ah) / 2, near = aw != (int)w || ah != (int)h;
	u32 bad = 0;
	for(y = 0; y < DH; y++)
		for(x = 0; x < DW; x++, lcd++) {
			int u = x - left, v = y - top, dx, dy;
			if(u < 0 || v < 0 || u >= aw || v >= ah) {
				bad += *lcd != 0;
				continue;
			}
			if(!near) {
				bad += *lcd != (u16)(v * w + u + 1);
				continue;
			}
			dx = (int)((u16)(*lcd - 1) % w) - u * (int)w / aw;
			dy = (int)((u16)(*lcd - 1) / w) - v * (int)h / ah;
			bad += dx < -1 || dx > 1 || dy < -1 || dy > 1;
		}
	return bad;
}
/* Une image lissée : rouge de gauche à droite, bleu de haut en bas ; un point de l'écran en est à deux niveaux au plus */
static u32 rough(u32 w, u32 h) {
	const u16* lcd = _lcd_get_frame();
	int x, y;
	u32 bad = 0;
	for(y = 0; y < DH; y++)
		for(x = 0; x < DW; x++, lcd++) {
			int red = (*lcd >> 11) - x * 31 / (DW - 1), blue = (*lcd & 31) - y * 31 / (DH - 1);
			bad += red < -2 || red > 2 || blue < -2 || blue > 2;
		}
	return bad;
}

int main(void) {
	static const struct {
		const char* name;
		u16 w, h;
		u32 flags;
		u16 aw, ah;
	} t[] = {
		{"320x240", 320, 240, 0, 320, 240},
		{"160x144, centree", 160, 144, 0, 160, 144},
		{"256x224, etiree", 256, 224, DISPLAY_STRETCH, 320, 240},
		{"256x224, etiree en largeur", 256, 224, DISPLAY_STRETCH | DISPLAY_KEEP_HEIGHT, 320, 224},
		{"160x144 sur 240x216", 160, 144, DISPLAY_SIZE(240, 216), 240, 216},
		{"320x200, etiree en hauteur", 320, 200, DISPLAY_STRETCH, 320, 240},
	};
	u32 i, j, a, b, c;
	char line[80];
	display* d;
	out(2, "-- boucles de scale.h\n");
	check("scale_linear() et scale_256_nearest() : hors du programme", (scale_linear != NULL) + (scale_256_nearest != NULL));
	out(2, "-- au plus proche\n");
	for(i = 0; i < sizeof t / sizeof *t; i++) {
		for(j = 0; j < (u32)t[i].w * t[i].h; j++)
			image[j] = j + 1;
		show(t[i].w, t[i].h, DISPLAY_FORMAT_RGB565 | t[i].flags, image, NULL, 0);
		strcpy(line, t[i].name);
		check(strcat(line, " : place"), misplaced(t[i].w, t[i].h, t[i].aw, t[i].ah));
		memcpy(first, _lcd_get_frame(), sizeof first);
		show(t[i].w, t[i].h, DISPLAY_FORMAT_RGB565 | t[i].flags, image, NULL, 1);
		strcpy(line, t[i].name);
		check(strcat(line, ", ligne par ligne : memes points"), memcmp(first, _lcd_get_frame(), sizeof first) != 0);
	}
	out(2, "-- lissees\n");
	for(i = 0; i < 2; i++) {
		u32 w = i ? 320 : 256, h = 224, flags = DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR;
		for(j = 0; j < w * h; j++)
			image[j] = (j % w * 31 / (w - 1)) << 11 | j / w * 31 / (h - 1);
		show(w, h, DISPLAY_FORMAT_RGB565 | flags, image, NULL, 0);
		check(i ? "320x224 : degrade" : "256x224 : degrade", rough(w, h));
		memcpy(first, _lcd_get_frame(), sizeof first);
		show(w, h, DISPLAY_FORMAT_RGB565 | flags, image, NULL, 1);
		check(i ? "320x224, ligne par ligne : memes points" : "256x224, ligne par ligne : memes points",
			memcmp(first, _lcd_get_frame(), sizeof first) != 0);
		for(j = 0; j < 256; j++)
			palette[j] = j * 0x0841;
		for(j = 0; j < w * h; j++)
			bytes[j] = rnd();
		show(w, h, DISPLAY_FORMAT_CLUT8 | flags, bytes, palette, 0);
		memcpy(first, _lcd_get_frame(), sizeof first);
		for(j = 0; j < w * h; j++)
			image[j] = palette[bytes[j]];
		show(w, h, DISPLAY_FORMAT_RGB565 | flags, image, NULL, 0);
		check(i ? "320x224, palette : memes points que ses couleurs" : "256x224, palette : memes points que ses couleurs",
			memcmp(first, _lcd_get_frame(), sizeof first) != 0);
		show(w, h, DISPLAY_FORMAT_CLUT8 | flags, bytes, palette, 1);
		check(i ? "320x224, palette, ligne par ligne : memes points" : "256x224, palette, ligne par ligne : memes points",
			memcmp(first, _lcd_get_frame(), sizeof first) != 0);
	}
	out(2, "-- memoire\n");
	a = memory();
	d = _display_create_plain(320, 224, 0, DISPLAY_FORMAT_RGB565 | DISPLAY_LINES, NULL, NULL);
	b = memory();
	check("DISPLAY_LINES : l'image est gardee en memoire", !d || b - a < 320 * 224 * 2);
	display_delete(d);
	c = memory();
	check("display_delete() : tout est rendu", c != a);
	out(2, "-- reglages changes apres display_create()\n");
	for(j = 0; j < 256 * 224; j++)
		image[j] = j + 1;
	d = display_create(256, 224, 0, DISPLAY_FORMAT_RGB565, image, NULL);
	display_flip(d);
	check("256x224, centree : place", misplaced(256, 224, 256, 224));
	d->flags |= DISPLAY_STRETCH;
	display_flip(d);
	check("256x224, etiree ensuite : place", misplaced(256, 224, 320, 240));
	d->flags |= DISPLAY_FILTER_LINEAR;
	check("256x224, lissee ensuite : affichee", display_flip(d) != (void*)image);
	display_delete(d);
	out(2, "-- cycles par image, caches vides\n");
	COLDRUN(firmware, _lcd_set_frame());
	for(i = 0; i < sizeof t / sizeof *t; i++)
		cost(t[i].name, t[i].w, t[i].h, DISPLAY_FORMAT_RGB565 | t[i].flags, image, NULL);
	cost("256x224, lissee", 256, 224, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, image, NULL);
	cost("256x224, lissee, palette", 256, 224, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, bytes, palette);
	return 0;
}
