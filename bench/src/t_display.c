/* display_flip() : formats, tailles, retournements et filtres comparés à un modèle, puis durées (parties 4 et 6).
 * L'ancien SDK ne sait pas faire la plupart de ces images : seules les durées sont comparées. */
#include "bench.h"
#include <sml/display.h>
#define W 320
#define H 240
#define G (W * 8) /* pixels de garde de chaque côté de l'écran */
static u16 mem[2][G + W * H + G] __attribute__((aligned(32)));
static int frame, frames = 1, shift; /* shift : début de l'écran, en pixels, à côté d'une ligne de cache */
void* _lcd_get_frame(void) { return mem[frame] + G + shift; }
void _lcd_set_frame(void) { frame = (frame + 1) % frames; }
extern void heap_reset(void);
#ifndef ORIGINAL
/* Un composant de quelques bits, répété pour en faire 8 */
static u32 widen(u32 v, int bits) {
	u32 n, r = 0;
	for(n = 0, v = (v << (8 - bits)) & 255; n < 8; n += bits)
		r |= v >> n;
	return r;
}
/* Couleur RGB565 d'un pixel de l'image */
static u32 color(const display* d, int x, int y) {
	u32 i = y * d->stride + x, r, g, b;
	const u8* p = d->buffer;
	const u16* pal = d->palette;
	u32 v4 = i & 1 ? p[i / 2] & 15 : p[i / 2] >> 4, v16 = p[2 * i] | p[2 * i + 1] << 8;
	switch(d->flags & 15) {
	case DISPLAY_FORMAT_CLUT4:
		return pal[v4];
	case DISPLAY_FORMAT_CLUT8:
		return pal[p[i]];
	case DISPLAY_FORMAT_RGB565:
		return v16;
	case DISPLAY_FORMAT_GRAY4:
		r = g = b = widen(v4, 4);
		break;
	case DISPLAY_FORMAT_GRAY8:
		r = g = b = p[i];
		break;
	case DISPLAY_FORMAT_RGB332:
		r = widen(p[i] >> 5, 3), g = widen(p[i] >> 2, 3), b = widen(p[i], 2);
		break;
	case DISPLAY_FORMAT_RGBA2222:
		r = widen(p[i] >> 6, 2), g = widen(p[i] >> 4, 2), b = widen(p[i] >> 2, 2);
		break;
	case DISPLAY_FORMAT_RGBA5551:
		r = widen(v16 >> 11, 5), g = widen(v16 >> 6, 5), b = widen(v16 >> 1, 5);
		break;
	case DISPLAY_FORMAT_RGBA4444:
		r = widen(v16 >> 12, 4), g = widen(v16 >> 8, 4), b = widen(v16 >> 4, 4);
		break;
	case DISPLAY_FORMAT_RGB888:
		r = p[3 * i], g = p[3 * i + 1], b = p[3 * i + 2];
		break;
	default:
		r = p[4 * i], g = p[4 * i + 1], b = p[4 * i + 2];
	}
	return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
}
/* Filtre linéaire : position dans l'image du pixel i de l'écran, partie entière et reste sur 2 * screen */
static int first(int i, int size, int screen, int* rest) {
	int p = 2 * i * (size >= screen ? size : size - 1) + (size > screen ? size - screen : 0);
	*rest = p % (2 * screen);
	return p / (2 * screen);
}
/* Le pixel (x, y) de l'écran est-il juste ? */
static bool good(const display* d, int x, int y) {
	u32 got = mem[0][G + shift + y * W + x], f = d->flags, c[4];
	int nu = f & DISPLAY_ROTATE ? H : W, nv = f & DISPLAY_ROTATE ? W : H, w = d->width, h = d->height;
	int u = f & DISPLAY_ROTATE ? y : x, v = f & DISPLAY_ROTATE ? x : y, iu, iv, fu, fv, i, k;
	if(!(f & DISPLAY_STRETCH)) { /* image centrée sur fond noir */
		u -= (nu - w) / 2;
		v -= (nv - h) / 2;
		if(u < 0 || v < 0 || u >= w || v >= h)
			return got == 0;
		nu = w;
		nv = h;
	}
	if(f & (f & DISPLAY_ROTATE ? DISPLAY_VFLIP : DISPLAY_HFLIP))
		u = nu - 1 - u;
	if(f & DISPLAY_ROTATE ? !(f & DISPLAY_HFLIP) : f & DISPLAY_VFLIP) /* le haut de l'image va à droite */
		v = nv - 1 - v;
	if(!(f & DISPLAY_STRETCH))
		return got == color(d, u, v);
	if(!(f & DISPLAY_FILTER_LINEAR)) { /* pixel de l'image situé sous le centre de celui de l'écran, à 1/128 près */
		iu = (2 * u + 1) * w * 64 / nu;
		iv = (2 * v + 1) * h * 64 / nv;
		for(k = 0; k < 4; k++)
			if(got == color(d, (iu - (k & 1)) / 128, (iv - (k >> 1)) / 128))
				return true;
		return false;
	}
	/* moyenne de 4 pixels : erreur permise d'un niveau, plus 1/32 de l'écart entre ces pixels */
	iu = first(u, w, nu, &fu);
	iv = first(v, h, nv, &fv);
	for(k = 0; k < 4; k++)
		c[k] = color(d, iu + ((k & 1) && fu), iv + (k > 1 && fv));
	for(i = 0; i < 3; i++) {
		static const int shift[3] = {11, 5, 0}, mask[3] = {31, 63, 31};
		int unit = 4 * nu * nv, sum = 0, lo = 63, hi = 0, err;
		for(k = 0; k < 4; k++) {
			int n = c[k] >> shift[i] & mask[i];
			sum += n * (k & 1 ? fu : 2 * nu - fu) * (k > 1 ? fv : 2 * nv - fv);
			lo = n < lo ? n : lo;
			hi = n > hi ? n : hi;
		}
		err = (int)(got >> shift[i] & mask[i]) * unit - sum;
		if((err < 0 ? -err : err) > unit / 32 * (32 + hi - lo))
			return false;
	}
	return true;
}
/* Chaque format dans chaque orientation, avec une taille au hasard */
static void test(const char* name, u32 mode) {
	static const int sizes[8] = {1, 2, 160, 240, 319, 320, 321, 640};
	u32 format, way, i, images = 0, wrong = 0, over = 0, sum = 0;
	for(format = 1; format <= DISPLAY_FORMAT_LAST; format++)
		for(way = 0; way < 8; way++) {
			int w = 1 + rnd() % 700, h = 1 + rnd() % 500, nu = way & 4 ? H : W, nv = way & 4 ? W : H;
			display* d;
			u32 bytes;
			bool ok;
			if(rnd() & 1)
				w = sizes[rnd() % 8], h = sizes[rnd() % 8];
			if(!(mode & DISPLAY_STRETCH))
				w = (w - 1) % nu + 1, h = (h - 1) % nv + 1;
			d = display_create(w, h, w + rnd() % 5, format | way << 4 | mode, 0, 0);
			bytes = d->stride * h * (format == DISPLAY_FORMAT_RGBA8888  ? 8
			                         : format == DISPLAY_FORMAT_RGB888 ? 6
			                         : format == DISPLAY_FORMAT_RGB565 || format == DISPLAY_FORMAT_RGBA5551 ||
			                                 format == DISPLAY_FORMAT_RGBA4444
			                             ? 4
			                         : format == DISPLAY_FORMAT_GRAY4 || format == DISPLAY_FORMAT_CLUT4 ? 1
			                                                                                            : 2) /
			        2;
			for(i = 0; i < bytes / 4; i++)
				((u32*)d->buffer)[i] = rnd();
			for(i = 0; d->palette && i < (format == DISPLAY_FORMAT_CLUT4 ? 16 : 256); i++)
				((u16*)d->palette)[i] = rnd();
			for(i = 0; i < G + W * H + G; i++)
				mem[0][i] = 0xAAAA;
			shift = rnd() % 4 ? 0 : rnd() % 16;
			ok = display_flip(d) == d->buffer;
			for(i = 0; ok && i < 2000; i++)
				ok = i < 4 ? good(d, (i & 1) * (W - 1), (i >> 1) * (H - 1)) : good(d, rnd() % W, rnd() % H);
			images++;
			wrong += !ok;
			for(i = 0; i < W * H; i++)
				sum = sum * 31 + mem[0][G + shift + i];
			for(i = 0; i < G - 16; i++)
				over += (mem[0][i + shift + 16] != 0xAAAA) + (mem[0][G + shift + W * H + i] != 0xAAAA);
			shift = 0;
			display_delete(d);
			heap_reset();
		}
	out(1, name);
	outu(1, wrong, 0);
	out(1, " images fausses sur ");
	outu(1, images, 0);
	out(1, ", ");
	outu(1, over, 0);
	out(1, " pixels ecrits hors de l'ecran, empreinte ");
	outx(1, sum);
	out(1, "\n");
}
/* Les images des émulateurs dans chaque format : l'écran doit être celui que donne la même image en RGB565, que vérifient les essais
 * qui précèdent et, pour 256 pixels de large, l'application sml_256 */
static void same(void) {
	static const u16 sizes[7][2] = {{256, 224}, {256, 240}, {256, 192}, {160, 144}, {240, 160}, {320, 224}, {320, 240}};
	static const u8 bits[DISPLAY_FORMAT_LAST + 1] = {0, 4, 8, 4, 8, 8, 16, 24, 8, 16, 16, 32};
	u32 format, i, k, images = 0, wrong = 0;
	for(format = 1; format <= DISPLAY_FORMAT_LAST; format++)
		for(k = 0; k < 7; k++) {
			int w = sizes[k][0], h = sizes[k][1], stride = w + rnd() % 3 * 8;
			u32 mode = rnd() % 4 ? DISPLAY_STRETCH | (rnd() & (DISPLAY_FILTER_LINEAR | DISPLAY_KEEP_HEIGHT)) : 0, sum[2] = {0, 0}, side;
			display *d = display_create(w, h, stride, format | mode, 0, 0), *same = display_create(w, h, stride, DISPLAY_FORMAT_RGB565 | mode, 0, 0);
			for(i = 0; i < stride * h * bits[format] / 8; i++)
				((u8*)d->buffer)[i] = rnd() >> 9;
			for(i = 0; d->palette && i < (format == DISPLAY_FORMAT_CLUT4 ? 16 : 256); i++)
				((u16*)d->palette)[i] = rnd();
			for(i = 0; i < stride * h; i++)
				((u16*)same->buffer)[i] = color(d, i % stride, i / stride);
			for(side = 0; side < 2; side++) {
				display_flip(side ? same : d);
				for(i = 0; i < W * H; i++)
					sum[side] = sum[side] * 31 + mem[0][G + i];
			}
			images++;
			wrong += sum[0] != sum[1];
			display_delete(d);
			display_delete(same);
			heap_reset();
		}
	out(1, "images d'emulateurs dans chaque format : ");
	outu(1, wrong, 0);
	out(1, " differentes de l'image RGB565 sur ");
	outu(1, images, 0);
	out(1, "\n");
}
/* DISPLAY_DIRECT : l'application dessine dans la mémoire de l'écran, dont l'adresse change à chaque image */
static void direct(void) {
	display* d = display_create(W, H, 0, DISPLAY_FORMAT_RGB565 | DISPLAY_DIRECT, 0, 0);
	bool ok = d->buffer == mem[0] + G;
	frames = 2;
	ok = ok && display_flip(d) == mem[1] + G && d->buffer == mem[1] + G && display_flip(d) == mem[0] + G;
	frames = 1;
	display_delete(d);
	out(1, ok ? "affichage direct : adresses justes\n" : "affichage direct : adresses fausses\n");
	ok = !display_create(W, H, 0, DISPLAY_FORMAT_CLUT8 | DISPLAY_DIRECT, 0, 0) &&
	     !display_create(W, 120, 0, DISPLAY_FORMAT_RGB565 | DISPLAY_DIRECT, 0, 0) &&
	     !display_create(W, H, 0, DISPLAY_FORMAT_RGB565 | DISPLAY_DIRECT | DISPLAY_HFLIP, 0, 0);
	out(1, ok ? "affichage direct impossible : refuse\n" : "affichage direct impossible : accepte\n");
}
#endif
/* Image de 160 x 120 agrandie, noire sauf une ligne ou une colonne : combien de pixels de l'écran l'affichent ? */
static void last(const char* name, bool column) {
	display* d = display_create(160, 120, 0, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH, 0, 0);
	u32 i, n = 0;
	for(i = 0; i < 160 * 120; i++)
		((u16*)d->buffer)[i] = (column ? i % 160 == 159 : i / 160 == 119) ? 0xFFFF : 0;
	display_flip(d);
	for(i = 0; i < W * H; i++)
		n += mem[0][G + i] == 0xFFFF;
	out(1, name);
	outu(1, n, 0);
	out(1, " pixels de l'ecran\n");
	display_delete(d);
}
static void cost(const char* name, u32 w, u32 h, u32 flags) {
	display* d = display_create(w, h, 0, flags, 0, 0);
	u32 a;
	display_clear(d);
	COLDRUN(a, display_flip(d));
	row(name, a);
	display_delete(d);
}
int main(void) {
#ifndef ORIGINAL
	int i;
	test("sans etirement     : ", 0);
	test("etirement simple   : ", DISPLAY_STRETCH);
	for(i = 0; i < 4; i++)
		test("etirement lineaire : ", DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR);
	same();
	direct();
#endif
	last("agrandissement, derniere ligne de l'image   : ", false);
	last("agrandissement, derniere colonne de l'image : ", true);
	cost("RGB565 320x240", W, H, DISPLAY_FORMAT_RGB565);
	cost("RGB565 160x120 agrandi", 160, 120, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH);
	cost("RGB565 256x240 agrandi", 256, 240, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH);
	cost("RGB565 160x120 agrandi, filtre lineaire", 160, 120,
	     DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR);
#ifndef ORIGINAL
	cost("RGB565 640x480 reduit, filtre lineaire", 640, 480,
	     DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR);
	cost("RGB565 160x144 agrandi, filtre lineaire", 160, 144,
	     DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR);
	cost("RGB565 320x224 agrandi, filtre lineaire", W, 224,
	     DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR);
	cost("RGB565 368x240 reduit, filtre lineaire", 368, H,
	     DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR);
	cost("RGB565 512x240 reduit, filtre lineaire", 512, H,
	     DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR);
	cost("RGB565 320x240 HFLIP", W, H, DISPLAY_FORMAT_RGB565 | DISPLAY_HFLIP);
	cost("RGB565 240x320 ROTATE", H, W, DISPLAY_FORMAT_RGB565 | DISPLAY_ROTATE);
	cost("CLUT8 320x240", W, H, DISPLAY_FORMAT_CLUT8);
	cost("CLUT8 160x120 agrandi", 160, 120, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH);
	cost("RGBA5551 320x240", W, H, DISPLAY_FORMAT_RGBA5551);
	cost("RGB888 320x240", W, H, DISPLAY_FORMAT_RGB888);
	cost("RGBA8888 320x240", W, H, DISPLAY_FORMAT_RGBA8888);
	/* Les autres tailles des émulateurs */
	cost("RGB565 256x224 agrandi", 256, 224, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH);
	cost("CLUT8 256x224 agrandi", 256, 224, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH);
	cost("RGBA5551 256x224 agrandi", 256, 224, DISPLAY_FORMAT_RGBA5551 | DISPLAY_STRETCH);
	cost("RGB565 256x224 agrandi, filtre lineaire", 256, 224, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR);
	cost("CLUT8 256x224 agrandi, filtre lineaire", 256, 224, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR);
	cost("RGBA5551 256x224 agrandi, filtre lineaire", 256, 224, DISPLAY_FORMAT_RGBA5551 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR);
	cost("RGB565 240x160 agrandi", 240, 160, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH);
	cost("CLUT8 240x160 agrandi", 240, 160, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH);
	cost("RGB565 160x144 agrandi", 160, 144, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH);
	cost("CLUT8 160x144 agrandi", 160, 144, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH);
#endif
	return 0;
}
