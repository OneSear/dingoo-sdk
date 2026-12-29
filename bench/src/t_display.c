/* display_flip() : formats, tailles, retournements et filtres comparés à un modèle, puis durées (parties 4 et 6).
 * L'ancien SDK ne sait pas faire la plupart de ces images : seules les durées sont comparées.
 * Avec -DZONES : images affichées sur une partie de l'écran (DISPLAY_SIZE) ou données par paquets de lignes (display_lines).
 * Avec -DCACHE en plus : moins d'images, pour l'option -z de mipsim.
 * Avec -DPSX : seulement les images de la PlayStation et de l'arcade, de 256 à 640 points de large. */
#include "modele_scale.h"
#include <string.h>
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
static const u16* rows; /* palette de chaque ligne de l'image, quand elle change en cours de route */
static bool no_tables;  /* display_create() n'a pas eu de mémoire pour les tables de scale.c */
/* Couleur RGB565 d'un pixel de 16 bits */
static u32 color16(u32 format, u32 v16) {
	u32 r, g, b;
	switch(format) {
	case DISPLAY_FORMAT_RGBA5551:
		r = widen(v16 >> 11, 5), g = widen(v16 >> 6, 5), b = widen(v16 >> 1, 5);
		break;
	case DISPLAY_FORMAT_ABGR1555: /* le bit le plus faible du vert reste à 0, comme avec SDL */
		r = widen(v16, 5), g = (v16 >> 5 & 31) << 3, b = widen(v16 >> 10, 5);
		break;
	case DISPLAY_FORMAT_RGBA4444:
		r = widen(v16 >> 12, 4), g = widen(v16 >> 8, 4), b = widen(v16 >> 4, 4);
		break;
	default:
		return v16;
	}
	return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
}
/* Couleur RGB565 d'un pixel de l'image */
static u32 color(const display* d, int x, int y) {
	u32 i = y * d->stride + x, r, g, b;
	const u8* p = d->buffer;
	const u16* pal = rows ? rows + 256 * y : d->palette;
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
	case DISPLAY_FORMAT_ABGR1555:
	case DISPLAY_FORMAT_RGBA4444:
		return color16(d->flags & 15, v16);
	case DISPLAY_FORMAT_RGB888:
		r = p[3 * i], g = p[3 * i + 1], b = p[3 * i + 2];
		break;
	default:
		r = p[4 * i], g = p[4 * i + 1], b = p[4 * i + 2];
	}
	return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
}
/* Mélange des pixels xa et xb d'une ligne lissée par scale.h. Une image de 16 bits qui devient plus étroite est mélangée dans son
 * propre format, puis seulement convertie. */
static u32 mixed(const display* d, int way, int xa, int xb, int y, int nu) {
	static const u8 low[3][4] = {{11, 6, 1, 31}, {12, 8, 4, 15}, {10, 5, 0, 31}};
	u32 format = d->flags & 15, i, r = 0, p, q;
	const u16* line = (const u16*)d->buffer + y * d->stride;
	const u8* at = format == DISPLAY_FORMAT_RGBA5551 ? low[0] : format == DISPLAY_FORMAT_RGBA4444 ? low[1] : low[2];
	if((format != DISPLAY_FORMAT_ABGR1555 && format != DISPLAY_FORMAT_RGBA5551 && format != DISPLAY_FORMAT_RGBA4444) || d->width <= nu)
		return blend(way, color(d, xa, y), color(d, xb, y));
	for(i = 0; i < 3; i++) {
		p = line[xa] >> at[i] & at[3];
		q = line[xb] >> at[i] & at[3];
		r |= (way == ONE ? p : way == HALF ? (p + q + 1) >> 1 : p - (p >> 2) + (q >> 2)) << at[i];
	}
	return color16(format, r);
}
/* Filtre linéaire : position dans l'image du pixel i de l'écran, partie entière et reste sur 2 * screen */
static int first(int i, int size, int screen, int* rest) {
	int p = 2 * i * (size >= screen ? size : size - 1) + (size > screen ? size - screen : 0);
	*rest = p % (2 * screen);
	return p / (2 * screen);
}
/* Zone de l'écran, au milieu, que cette image recouvre : tout ce qui l'entoure est noir */
static void area(const display* d, int* zw, int* zh) {
	u32 f = d->flags;
	bool rotate = f & DISPLAY_ROTATE, keep = f & DISPLAY_KEEP_HEIGHT;
	*zw = rotate ? d->height : d->width;
	*zh = rotate ? d->width : d->height;
	if(f & DISPLAY_STRETCH) {
		if(!keep || !rotate)
			*zw = f >> 16 ? (f >> 16 & 255) * 2 : W;
		if(!keep || rotate)
			*zh = f >> 16 ? f >> 24 : H;
	}
}
/* Cette image est-elle lissée par les fonctions de scale.h, pour une zone de nu x nv ? */
static bool scaled(const display* d, int nu, int nv) {
	return (d->flags & (DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR | DISPLAY_HFLIP | DISPLAY_VFLIP | DISPLAY_ROTATE)) ==
	           (DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR) &&
	       scale_known(d->width, nu) && nv <= d->height * 2 && d->height <= nv * 2;
}
static const u8 bits[DISPLAY_FORMAT_LAST + 1] = {0, 4, 8, 4, 8, 8, 16, 24, 8, 16, 16, 32, 16};
/* Le pixel (x, y) de l'écran est-il juste ? */
static bool good(const display* d, int x, int y) {
	u32 got = mem[0][G + shift + y * W + x], f = d->flags, c[4];
	bool rotate = f & DISPLAY_ROTATE;
	int zw, zh, nu, nv, w = d->width, h = d->height, u, v, iu, iv, fu, fv, i, k;
	area(d, &zw, &zh);
	x -= (W - zw) / 2;
	y -= (H - zh) / 2;
	if(x < 0 || y < 0 || x >= zw || y >= zh)
		return got == 0;
	nu = rotate ? zh : zw;
	nv = rotate ? zw : zh;
	u = rotate ? y : x;
	v = rotate ? x : y;
	if(f & (rotate ? DISPLAY_VFLIP : DISPLAY_HFLIP))
		u = nu - 1 - u;
	if(rotate ? !(f & DISPLAY_HFLIP) : f & DISPLAY_VFLIP) /* le haut de l'image va à droite */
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
	if(scaled(d, nu, nv)) {
		u32 xa, xb, ya, yb;
		int across = scale_point(w, nu, u, true, &xa, &xb), down = scale_row(h, nv, v, true, &ya, &yb);
		if(across == HALF && bits[d->flags & 15] == 8 && !no_tables && scale_colors_known(w, nu))
			across = HALVES;
		c[0] = mixed(d, across, xa, xb, ya, nu);
		return got == (down == ONE ? c[0] : blend(down, c[0], mixed(d, across, xa, xb, yb, nu)));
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
		if((err < 0 ? -err : err) * 32 > unit * (32 + hi - lo))
			return false;
	}
	return true;
}
/* Octets d'un pixel de l'image de d, à l'écart de n pixels de son début, recopiés à l'adresse to : ligne donnée à display_lines() */
static void line_copy(const display* d, int y, u8* to) {
	u32 b = bits[d->flags & 15], start = y * d->stride, x;
	const u8* p = d->buffer;
	if(b != 4) {
		memcpy(to, p + start * b / 8, d->width * b / 8);
		return;
	}
	for(x = 0; x < d->width; x++) {
		u32 i = start + x, v = i & 1 ? p[i / 2] & 15 : p[i / 2] >> 4;
		to[x / 2] = x & 1 ? (to[x / 2] & 0xF0) | v : v << 4;
	}
}
/* Nombre de lignes, au hasard, à redonner avant la ligne y : la première ne doit pas être mélangée à celle d'avant */
static u32 lines_back(const display* d, u32 y) {
	int zw, zh;
	u32 k = rnd() % 3 % (y + 1);
	area(d, &zw, &zh);
	while(d->flags & DISPLAY_FILTER_LINEAR && scaled(d, zw, zh) && scale_mixed(d->height, zh, y - k))
		k++;
	return k;
}
/* La même image, donnée par paquets de 1 à 8 lignes à un écran DISPLAY_LINES : l'écran doit être exactement le même. Parfois, d'autres
 * lignes sont données d'abord, au même endroit ou plus loin : les bonnes les remplacent. */
static bool by_lines(const display* d) {
	static u16 seen[W * H];
	static u32 space[(712 * 4 * 11 + 32) / 4];
	u32 b = bits[d->flags & 15], y, n, k, stride = (d->width + 1 & ~1) + rnd() % 4 * 2, unit = b == 32 ? 4 : b == 16 ? 2 : 1;
	display* l = display_create(d->width, d->height, stride, (d->flags & ~(DISPLAY_BUFFER_STATIC | DISPLAY_PALETTE_STATIC)) | DISPLAY_LINES, 0, d->palette);
	bool ok = l != 0;
	memcpy(seen, mem[0] + G + shift, sizeof seen);
	for(y = 0; y < W * H; y++)
		mem[0][G + shift + y] = 0xAAAA;
	for(y = 0; ok && y < d->height; y += n) {
		u8* some = (u8*)space + rnd() % 32 / unit * unit;
		u32 at = y + rnd() % 6;
		n = 1 + rnd() % 8;
		n = n > d->height - y ? d->height - y : n;
		if(y && at < d->height && rnd() % 4 == 0) {
			memset(space, 0x55, sizeof space);
			display_lines(l, at, d->height - at > 3 ? 3 : d->height - at, some);
		}
		k = lines_back(d, y);
		for(at = 0; at < n + k; at++)
			line_copy(d, y - k + at, some + at * stride * b / 8);
		display_lines(l, y - k, n + k, some);
		memset(space, 0x55, sizeof space); /* elles ne servent plus */
	}
	ok = ok && display_flip(l) != 0 && !memcmp(seen, mem[0] + G + shift, sizeof seen);
	display_delete(l);
	return ok;
}
/* Chaque format dans chaque orientation, avec une taille au hasard, sur tout l'écran ou bien, avec zone, sur une partie de l'écran */
static void test(const char* name, u32 mode, bool zone) {
	static const int sizes[8] = {1, 2, 160, 240, 319, 320, 321, 640}, emu[10] = {160, 240, 256, 320, 384, 288, 304, 144, 192, 224};
	u32 format, way, i, images = 0, wrong = 0, over = 0, sum = 0, lines = 0;
	for(format = 1; format <= DISPLAY_FORMAT_LAST; format++)
		for(way = 0; way < 8; way++) {
			int w = 1 + rnd() % 700, h = 1 + rnd() % 500, nu = way & 4 ? H : W, nv = way & 4 ? W : H;
			display* d;
			u32 bytes, size = 0;
			bool ok;
			if(rnd() & 1)
				w = sizes[rnd() % 8], h = sizes[rnd() % 8];
			else if(zone && way == 0 && rnd() % 4)
				w = emu[rnd() % 7], h = emu[rnd() % 10];
			if(!(mode & DISPLAY_STRETCH))
				w = (w - 1) % nu + 1, h = (h - 1) % nv + 1;
			if(zone) { /* taille au hasard, ou bien largeur d'une console pour scale.h, hauteur gardée une fois sur trois */
				size = rnd() % 4 ? DISPLAY_SIZE(16 + rnd() % 20 * 16, way & 4 ? 16 + rnd() % 15 * 16 : 1 + rnd() % H)
				                 : DISPLAY_SIZE(rnd() & 1 ? 240 : 320, way & 4 ? 208 : 144 + rnd() % 97);
				if(rnd() % 3 == 0) {
					size |= DISPLAY_KEEP_HEIGHT;
					h = (h - 1) % nv + 1;
				}
			}
			d = display_create(w, h, w + rnd() % 5, format | way << 4 | mode | size, 0, 0);
			bytes = d->stride * h * bits[format] / 8;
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
			lines += !by_lines(d);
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
	outu(1, lines, 0);
	out(1, " differentes par paquets de lignes, ");
	outu(1, over, 0);
	out(1, " pixels ecrits hors de l'ecran, empreinte ");
	outx(1, sum);
	out(1, "\n");
}
/* Les images des émulateurs dans chaque format : l'écran doit être celui que donne la même image en RGB565, que vérifient les essais
 * qui précèdent. L'écran a parfois une taille choisie. */
static void same(void) {
	static const u16 sizes[7][2] = {{256, 224}, {256, 240}, {256, 192}, {160, 144}, {240, 160}, {320, 224}, {320, 240}};
	static u16 first[W * H];
	u32 format, i, k, images = 0, wrong = 0;
	for(format = 1; format <= DISPLAY_FORMAT_LAST; format++)
		for(k = 0; k < 7; k++) {
			int w = sizes[k][0], h = sizes[k][1], stride = w + rnd() % 3 * 8;
			u32 mode = rnd() % 4 ? DISPLAY_STRETCH | (rnd() & (DISPLAY_FILTER_LINEAR | DISPLAY_KEEP_HEIGHT)) : 0, side, far = 0, allowed;
			if((mode & DISPLAY_STRETCH) && rnd() % 3 == 0)
				mode |= DISPLAY_SIZE(rnd() & 1 ? 240 : 320, 144 + rnd() % 97);
			display *d = display_create(w, h, stride, format | mode, 0, 0), *same = display_create(w, h, stride, DISPLAY_FORMAT_RGB565 | mode, 0, 0);
			for(i = 0; i < stride * h * bits[format] / 8; i++)
				((u8*)d->buffer)[i] = rnd() >> 9;
			for(i = 0; d->palette && i < (format == DISPLAY_FORMAT_CLUT4 ? 16 : 256); i++)
				((u16*)d->palette)[i] = rnd();
			for(i = 0; i < stride * h; i++)
				((u16*)same->buffer)[i] = color(d, i % stride, i / stride);
			for(side = 0; side < 2; side++) {
				display_flip(side ? same : d);
				if(!side)
					memcpy(first, mem[0] + G, sizeof first);
			}
			/* Les moitiés de couleurs ne sont pas arrondies pareil quand scale.c part de points de 8 bits */
			allowed = (mode & DISPLAY_FILTER_LINEAR) && bits[format] == 8 ? 1 : 0;
			for(i = 0; i < W * H; i++) {
				u32 a = first[i], b = mem[0][G + i], r = (a >> 11) - (b >> 11), g = (a >> 5 & 63) - (b >> 5 & 63), l = (a & 31) - (b & 31);
				far += r + allowed > 2 * allowed || g + allowed > 2 * allowed || l + allowed > 2 * allowed;
			}
			images++;
			wrong += far != 0;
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
/* Écrans verticaux de l'arcade, tournés sans changer de taille : chaque point de l'écran. Largeurs de ligne au hasard, dont celles qui
 * mettent beaucoup de lignes au même endroit du cache. */
static void rotated(void) {
	static const u16 sizes[6][2] = {{224, 288}, {224, 256}, {240, 320}, {240, 240}, {208, 300}, {100, 77}};
	u32 i, k, way, images = 0, wrong = 0;
	for(k = 0; k < 12; k++)
		for(way = 0; way < 4; way++) {
			int w = sizes[k / 2][0], h = sizes[k / 2][1], stride = rnd() % 3 ? w + rnd() % 9 * 2 : 512 << rnd() % 2;
			u32 format = k & 1 ? DISPLAY_FORMAT_CLUT8 : DISPLAY_FORMAT_RGB565;
			display* d = display_create(w, h, stride, format | DISPLAY_ROTATE | way << 4, 0, 0);
			bool ok = true;
			for(i = 0; i < stride * h * bits[format] / 32; i++)
				((u32*)d->buffer)[i] = rnd();
			for(i = 0; d->palette && i < 256; i++)
				((u16*)d->palette)[i] = rnd();
			display_flip(d);
			for(i = 0; i < W * H; i++)
				ok = ok && good(d, i % W, i / W);
			images++;
			wrong += !ok;
			display_delete(d);
			heap_reset();
		}
	out(1, "images tournees sans changer de taille : ");
	outu(1, wrong, 0);
	out(1, " fausses sur ");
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
/* DISPLAY_LINES : ce que l'on peut faire d'autre que donner toutes les lignes l'une après l'autre */
static void say(const char* name, bool ok) {
	out(1, name);
	out(1, ok ? " : ok\n" : " : FAUX\n");
}
/* Nombre de points de la ligne y de l'écran, de x0 à x1 non compris, qui n'ont pas cette couleur */
static u32 other(int side, int x0, int x1, int y, u32 c) {
	u32 n = 0;
	for(; x0 < x1; x0++)
		n += mem[side][G + y * W + x0] != c;
	return n;
}
static void lines(void) {
	static u16 line[W], palette[256] __attribute__((aligned(4)));
	static u8 index[W];
	const u32 base = DISPLAY_FORMAT_RGB565 | DISPLAY_LINES, wide = DISPLAY_FORMAT_CLUT8 | DISPLAY_LINES | DISPLAY_STRETCH;
	display *d, *e;
	u32 i, x, y, bad = 0;
	/* image de 200 x 100 au milieu : lignes de la couleur c + y */
#define SEND(first, end, c)                 \
	for(y = first; y < (end); y++) {        \
		for(x = 0; x < W; x++)              \
			line[x] = (c) + y;              \
		display_lines(d, y, 1, line);       \
	}
#define SHOWN(side, first, end, c) \
	for(y = first; y < (end); y++) \
	bad += other(side, 60, 260, 70 + y, (c) + y)
#define BLACK(side)                                                                                    \
	for(y = 0; y < H; y++)                                                                             \
	bad += y < 70 || y >= 170 ? other(side, 0, W, y, 0) : other(side, 0, 60, y, 0) + other(side, 260, W, y, 0)
	for(i = 0; i < W * H; i++)
		mem[0][G + i] = mem[1][G + i] = 0xAAAA;
	d = display_create(200, 100, 0, base, 0, 0);
	SEND(0, 100, 0x1000);
	bad += display_flip(d) != mem[0] + G;
	SHOWN(0, 0, 100, 0x1000);
	BLACK(0);
	say("lignes : image entiere, bords noirs", !bad);
	SEND(10, 20, 0x2000); /* les lignes que l'on ne donne pas gardent celles de l'image d'avant */
	SEND(50, 51, 0x2000);
	display_flip(d);
	SHOWN(0, 0, 10, 0x1000);
	SHOWN(0, 10, 20, 0x2000);
	SHOWN(0, 20, 50, 0x1000);
	SHOWN(0, 50, 51, 0x2000);
	SHOWN(0, 51, 100, 0x1000);
	say("lignes : celles qui manquent restent comme elles etaient", !bad);
	SEND(0, 60, 0x3000); /* image abandonnée, puis recommencée, dans un autre ordre */
	SEND(40, 100, 0x4000);
	SEND(0, 40, 0x4000);
	display_flip(d);
	SHOWN(0, 0, 100, 0x4000);
	BLACK(0);
	say("lignes : une ligne remplace celle que l'on a deja donnee", !bad);
	/* un autre écran affiché entre deux lignes, puis des bords à refaire */
	e = display_create(W, H, 0, DISPLAY_FORMAT_RGB565, 0, 0);
	for(i = 0; i < W * H; i++)
		((u16*)e->buffer)[i] = 0x5555;
	SEND(0, 30, 0x5000);
	display_flip(e);
	SEND(30, 100, 0x5000);
	display_flip(d);
	for(y = 0; y < 30; y++)
		bad += other(0, 60, 260, 70 + y, 0x5555);
	SHOWN(0, 30, 100, 0x5000);
	BLACK(0);
	say("lignes : apres un autre ecran, nouvelle image et bords noirs", !bad);
	/* appels sans effet */
	for(x = 0; x < W; x++)
		line[x] = 0x7777;
	display_lines(0, 0, 1, line);
	display_lines(d, 0, 1, 0);
	display_lines(d, 0, 0, line);
	display_lines(d, 100, 1, line);
	display_lines(d, 99, 2, line);
	display_lines(d, 1, 0xFFFFFFFF, line);
	display_lines(e, 0, 1, line);
	display_palette_update(0);
	display_palette_update(d);
	bad += display_flip(d) != mem[0] + G;
	SHOWN(0, 30, 100, 0x5000);
	BLACK(0);
	say("lignes : appels sans effet", !bad);
	display_delete(e);
	/* le firmware donne tour à tour deux mémoires pour l'écran */
	frames = 2;
	SEND(0, 100, 0x6000);
	bad += display_flip(d) != mem[0] + G;
	SEND(0, 100, 0x7000);
	bad += display_flip(d) != mem[1] + G;
	SHOWN(0, 0, 100, 0x6000);
	BLACK(0);
	SHOWN(1, 0, 100, 0x7000);
	BLACK(1);
	mem[0][G] = mem[1][G] = 0x1234; /* les bords, noirs dans les deux, ne sont plus dessinés */
	SEND(0, 100, 0x6000);
	display_flip(d);
	SEND(0, 100, 0x7000);
	display_flip(d);
	bad += mem[0][G] != 0x1234 || mem[1][G] != 0x1234;
	frames = 1;
	frame = 0;
	say("lignes : deux memoires d'ecran, bords noirs dessines une fois dans chacune", !bad);
	display_delete(d);
	/* palette : lue à la première ligne, puis quand le programme le demande. Assez de points pour les tables du MXU. */
	for(i = 0; i < 2; i++) {
		d = display_create(256, 224, 0, wide | (i ? DISPLAY_FILTER_LINEAR : 0), 0, palette);
		memset(index, 7, sizeof index);
		palette[7] = 0x1111;
		for(y = 0; y < 224; y++) {
			if(y == 112) {
				palette[7] = 0x2222;
				display_palette_update(d);
			}
			display_lines(d, y, 1, index);
		}
		display_flip(d);
		for(y = 0; y < 119; y++)
			bad += other(0, 0, W, y, 0x1111);
		for(y = 121; y < H; y++)
			bad += other(0, 0, W, y, 0x2222);
		palette[7] = 0x3333; /* entre deux images, rien à demander */
		for(y = 0; y < 224; y++)
			display_lines(d, y, 1, index);
		display_flip(d);
		for(y = 0; y < H; y++)
			bad += other(0, 0, W, y, 0x3333);
		display_delete(d);
	}
	say("lignes : palette changee au milieu d'une image, puis entre deux images", !bad);
	/* ce qui n'est pas possible */
	bad += display_create(W, H, 0, base, line, 0) != 0;
	bad += display_create(W, H, 0, base | DISPLAY_DIRECT, 0, 0) != 0;
	bad += display_create(W + 1, 100, 0, base, 0, 0) != 0;
	bad += display_create(160, 144, 0, DISPLAY_FORMAT_RGB565 | DISPLAY_SIZE(250, 216), 0, 0) != 0;
	bad += display_create(160, 144, 0, DISPLAY_FORMAT_RGB565 | DISPLAY_SIZE(336, 216), 0, 0) != 0;
	bad += display_create(160, 144, 0, DISPLAY_FORMAT_RGB565 | DISPLAY_SIZE(240, 241), 0, 0) != 0;
	bad += display_create(160, 144, 0, DISPLAY_FORMAT_RGB565 | DISPLAY_SIZE(0, 216), 0, 0) != 0;
	bad += display_create(160, 144, 0, DISPLAY_FORMAT_RGB565 | DISPLAY_SIZE(240, 0), 0, 0) != 0;
	bad += display_create(160, 144, 0, DISPLAY_FORMAT_RGB565 | DISPLAY_SIZE(240, 216) | DISPLAY_ROTATE, 0, 0) != 0;
	d = display_create(160, 144, 0, DISPLAY_FORMAT_RGB565 | DISPLAY_SIZE(240, 224) | DISPLAY_ROTATE, 0, 0);
	bad += d == 0;
	display_delete(d);
	say("taille ou options impossibles : refusees", !bad);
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
#ifdef ZONES
	display_flip(d); /* les bords noirs et les tables des couleurs ne sont faits que cette fois */
#endif
	COLDRUN(a, display_flip(d));
	row(name, a);
	display_delete(d);
}
#ifndef ORIGINAL
#ifdef PSX
/* Les largeurs de la PlayStation et de l'arcade, dans tous les formats de plus de 4 bits, avec et sans lissage, à des hauteurs
 * diverses : tous les points sont vérifiés, puis la même image est donnée par paquets de lignes */
static void playstation(void) {
	static const u16 widths[10] = {368, 384, 512, 640, 256, 288, 304, 336, 352, 448}, heights[7] = {240, 224, 256, 480, 216, 288, 121};
	static u16 first[W * H];
	u32 k, images = 0, wrong = 0, sliced = 0;
	for(k = 0; k < 10 * 11; k++) {
		int w = widths[k % 10], h = heights[k % 7], stride = rnd() & 1 ? w : w + rnd() % 9, i, x, y, side;
		u32 format = 3 + rnd() % (DISPLAY_FORMAT_LAST - 2), mode = DISPLAY_STRETCH | (rnd() % 4 ? DISPLAY_FILTER_LINEAR : 0), bad = 0;
		display *d, *l;
		if(bits[format] == 4 || rnd() & 1)
			format = DISPLAY_FORMAT_ABGR1555;
		if(rnd() % 3 == 0)
			mode |= DISPLAY_SIZE(rnd() & 1 ? 240 : 320, 144 + rnd() % 97);
		else if(h <= H && rnd() % 3 == 0)
			mode |= DISPLAY_KEEP_HEIGHT;
		d = display_create(w, h, stride, format | mode, 0, 0);
		if(!d) {
			wrong++;
			continue;
		}
		for(i = 0; i < stride * h * bits[format] / 32; i++)
			((u32*)d->buffer)[i] = rnd() >> 7 ^ rnd() << 11;
		for(i = 0; d->palette && i < 256; i++)
			((u16*)d->palette)[i] = rnd();
		display_flip(d);
		for(y = 0; y < H; y++)
			for(x = 0; x < W; x++)
				bad += !good(d, x, y);
		memcpy(first, mem[0] + G, sizeof first);
		memset(mem[0] + G, 0x55, sizeof first);
		l = display_create(w, h, stride, format | mode | DISPLAY_LINES, 0, d->palette);
		for(y = 0; l && y < h; y += side) {
			side = 1 + rnd() % 9;
			side = side > h - y ? h - y : side;
			display_lines(l, y, side, (u8*)d->buffer + y * stride * bits[format] / 8);
		}
		display_flip(l);
		sliced += !l || memcmp(first, mem[0] + G, sizeof first) != 0;
		display_delete(l);
		display_delete(d);
		heap_reset();
		images++;
		wrong += bad != 0;
	}
	out(1, "largeurs de la PlayStation et de l'arcade : ");
	outu(1, wrong, 0);
	out(1, " images fausses sur ");
	outu(1, images, 0);
	out(1, ", ");
	outu(1, sliced, 0);
	out(1, " differentes par paquets de lignes\n");
}
/* Une image de PlayStation, là où elle est dans une mémoire vidéo de 1 024 points de large */
static void cost_vram(const char* name, u32 w, u32 flags) {
	static u16 vram[1024 * H] __attribute__((aligned(32)));
	display* d = display_create(w, H, 1024, DISPLAY_FORMAT_ABGR1555 | DISPLAY_STRETCH | flags, vram + 32, 0);
	u32 a;
	display_flip(d);
	COLDRUN(a, display_flip(d));
	row(name, a);
	display_delete(d);
}
/* Une image de ses vidéos : des points de 24 bits dans la même mémoire, dont les lignes de 2 048 octets ne font pas un nombre entier de
 * points. Il faut donc donner les lignes une par une */
static void cost_movie(const char* name, u32 w, u32 flags) {
	static u8 vram[2048 * H] __attribute__((aligned(32)));
	display* d = display_create(w, H, 0, DISPLAY_FORMAT_RGB888 | DISPLAY_LINES | DISPLAY_STRETCH | flags, 0, 0);
	u32 a, c, y;
	display_flip(d);
	COLD();
	c = CYC();
	for(y = 0; y < H; y++)
		display_lines(d, y, 1, vram + y * 2048);
	display_flip(d);
	a = CYC() - c;
	row(name, a);
	display_delete(d);
}
#endif
/* La même, donnée par paquets de 8 lignes par un émulateur qui vient de les dessiner : elles sont dans le cache */
static void send(display* d, const void* lines) {
	u32 y;
	for(y = 0; y < d->height; y += 8)
		display_lines(d, y, 8, lines);
	display_flip(d);
}
static void cost_lines(const char* name, u32 w, u32 h, u32 flags) {
	static u16 lines[W * 8] __attribute__((aligned(32)));
	display* d = display_create(w, h, 0, flags | DISPLAY_LINES, 0, 0);
	u32 a, c;
	memset(lines, 0, sizeof lines);
	send(d, lines); /* les bords noirs ne sont dessinés que cette fois */
	COLD();
	memset(lines, 0, w * ((flags & 15) == DISPLAY_FORMAT_CLUT8 ? 8 : 16));
	c = CYC();
	send(d, lines);
	a = CYC() - c;
	row(name, a);
	display_delete(d);
}
#endif
#ifdef ZONES
/* Les images de 8 bits lissées, que scale.c fait directement à partir de leurs couleurs : chaque largeur, entières ou données par
 * paquets de lignes, avec une palette qui change en cours d'image, une mémoire parfois trop pleine pour les tables, et autour de
 * l'image un dessin de l'application qui doit rester. Tous les points sont vérifiés. */
static void smooth(void) {
	extern bool heap_may_fail;
	static const u16 widths[8][2] = {{160, 320}, {160, 240}, {240, 320}, {256, 320}, {384, 320}, {224, 192}, {240, 192}, {320, 256}};
	static const u8 formats[8] = {DISPLAY_FORMAT_CLUT8, DISPLAY_FORMAT_CLUT8, DISPLAY_FORMAT_CLUT8, DISPLAY_FORMAT_CLUT8,
	                              DISPLAY_FORMAT_CLUT8, DISPLAY_FORMAT_GRAY8, DISPLAY_FORMAT_RGB332, DISPLAY_FORMAT_RGBA2222};
	static u16 noise[W * H], palettes[480][256], palette[256] __attribute__((aligned(4)));
	static u8 image[480 * 400 + 8] __attribute__((aligned(4)));
	u32 k, images = 0, wrong = 0, edges = 0, packets = 0, changes = 0, full = 0, sum = 0;
	for(k = 0; k < 8 * 12; k++) {
		int w = widths[k % 8][0], zw = widths[k % 8][1], zh = 100 + rnd() % 141, low = (zh + 1) / 2, h = low + rnd() % (2 * zh - low + 1);
		u32 format = formats[rnd() % 8], mode = DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR | DISPLAY_SIZE(zw, zh), i, x, y, n, bad = 0, side = 0;
		int left = (W - zw) / 2, top = (H - zh) / 2, stride = rnd() & 1 ? w : w + rnd() % 17;
		bool sliced = rnd() & 1, clut = format == DISPLAY_FORMAT_CLUT8;
		display model, *d;
		u8* pixels = image + rnd() % 8;
		h = h > 480 ? 480 : h;
		stride = stride > 400 ? 400 : stride;
		if(!sliced)
			pixels = image;
		no_tables = rnd() % 4 == 0;
		if(no_tables) { /* il ne reste que de quoi créer l'écran */
			malloc((6 << 20) - (sliced ? 1200 : 100) - (clut ? 0 : 520));
			heap_may_fail = true;
			full++;
		}
		for(i = 0; i < 256; i++)
			palette[i] = rnd();
		for(i = 0; i < sizeof image; i++)
			image[i] = rnd() >> 7;
		d = display_create(w, h, stride, format | mode | (sliced ? DISPLAY_LINES : 0), sliced ? 0 : image, clut ? palette : 0);
		heap_may_fail = false;
		if(!d) {
			wrong++;
			heap_reset();
			continue;
		}
		shift = rnd() % 4 ? 0 : rnd() % 16;
		model = *d;
		model.buffer = pixels;
		for(n = 0; n < 2; n++) { /* deux images : à la seconde, les bords ne sont plus refaits */
			for(i = 0; n == 1 && i < W * H; i++)
				mem[0][G + shift + i] = noise[i] = rnd();
			for(y = 0; sliced && y < h; y += side) {
				u32 j;
				if(clut && rnd() % 6 == 0) {
					for(j = rnd() % 40; j; j--)
						palette[rnd() & 255] = rnd();
					display_palette_update(d);
					changes++;
				}
				side = 1 + rnd() % 9;
				side = side > h - y ? h - y : side;
				for(j = 0; j < side; j++)
					memcpy(palettes[y + j], palette, sizeof palette);
				display_lines(d, y, side, pixels + y * stride);
				packets++;
			}
			display_flip(d);
		}
		rows = sliced && clut ? palettes[0] : 0;
		for(y = 0; y < H; y++)
			for(x = 0; x < W; x++) {
				u32 got = mem[0][G + shift + y * W + x];
				sum = sum * 31 + got;
				if(x >= left && x < left + zw && y >= top && y < top + zh)
					bad += !good(&model, x, y);
				else
					edges += got != noise[y * W + x];
			}
		rows = 0;
		shift = 0;
		no_tables = false;
		images++;
		wrong += bad != 0;
		display_delete(d);
		heap_reset();
	}
	outu(1, wrong, 0);
	out(1, " images de 8 bits lissees fausses sur ");
	outu(1, images, 0);
	out(1, " (");
	outu(1, packets, 0);
	out(1, " paquets, ");
	outu(1, changes, 0);
	out(1, " changements de palette, ");
	outu(1, full, 0);
	out(1, " fois sans memoire), ");
	outu(1, edges, 0);
	out(1, " points changes autour, empreinte ");
	outx(1, sum);
	out(1, "\n");
}
int main(void) {
	int i;
#ifdef CACHE
	test("sans etirement     : ", 0, false);
	test("etirement simple   : ", DISPLAY_STRETCH, true);
	test("etirement lineaire : ", DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, true);
	rotated();
	smooth();
	lines();
	return 0;
#endif
	for(i = 0; i < 2; i++)
		test("taille choisie           : ", DISPLAY_STRETCH, true);
	for(i = 0; i < 4; i++)
		test("lineaire, taille choisie : ", DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, true);
	smooth();
	lines();
	/* Ce que les émulateurs affichent, lissé : en plein écran, à une taille choisie, écrans verticaux de l'arcade compris, puis par
	 * paquets de lignes. */
#define SMOOTH (DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR)
#define FULL(w, h) \
	cost("RGB565 " #w "x" #h " plein ecran, filtre lineaire", w, h, DISPLAY_FORMAT_RGB565 | SMOOTH); \
	cost("CLUT8 " #w "x" #h " plein ecran, filtre lineaire", w, h, DISPLAY_FORMAT_CLUT8 | SMOOTH)
#define SIZED(w, h, zw, zh) \
	cost("RGB565 " #w "x" #h " sur " #zw "x" #zh ", filtre lineaire", w, h, DISPLAY_FORMAT_RGB565 | SMOOTH | DISPLAY_SIZE(zw, zh)); \
	cost("CLUT8 " #w "x" #h " sur " #zw "x" #zh ", filtre lineaire", w, h, DISPLAY_FORMAT_CLUT8 | SMOOTH | DISPLAY_SIZE(zw, zh))
	FULL(160, 144);
	FULL(160, 152);
	FULL(240, 160);
	FULL(240, 224);
	FULL(256, 192);
	FULL(256, 224);
	FULL(288, 224);
	FULL(304, 224);
	FULL(320, 200);
	FULL(320, 224);
	FULL(384, 224);
	SIZED(160, 144, 240, 216);
	SIZED(160, 152, 240, 228);
	SIZED(240, 160, 320, 213);
	SIZED(288, 224, 288, 240);
	SIZED(304, 224, 304, 240);
	SIZED(224, 288, 192, 240);
	SIZED(240, 320, 192, 240);
	cost("RGB565 224x288 tourne", 224, 288, DISPLAY_FORMAT_RGB565 | DISPLAY_ROTATE);
	cost("CLUT8 224x288 tourne", 224, 288, DISPLAY_FORMAT_CLUT8 | DISPLAY_ROTATE);
	cost_lines("par 8 lignes, RGB565 160x144 sur 240x216, filtre lineaire", 160, 144, DISPLAY_FORMAT_RGB565 | SMOOTH | DISPLAY_SIZE(240, 216));
	cost_lines("par 8 lignes, CLUT8 160x144 sur 240x216, filtre lineaire", 160, 144, DISPLAY_FORMAT_CLUT8 | SMOOTH | DISPLAY_SIZE(240, 216));
	cost_lines("par 8 lignes, RGB565 240x160 sur 320x213, filtre lineaire", 240, 160, DISPLAY_FORMAT_RGB565 | SMOOTH | DISPLAY_SIZE(320, 213));
	cost_lines("par 8 lignes, CLUT8 240x224 agrandi, filtre lineaire", 240, 224, DISPLAY_FORMAT_CLUT8 | SMOOTH);
	cost_lines("par 8 lignes, RGB565 256x224 agrandi", 256, 224, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH);
	cost_lines("par 8 lignes, CLUT8 256x224 agrandi", 256, 224, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH);
	cost_lines("par 8 lignes, RGB565 256x224 agrandi, filtre lineaire", 256, 224, DISPLAY_FORMAT_RGB565 | SMOOTH);
	cost_lines("par 8 lignes, CLUT8 256x192 agrandi, filtre lineaire", 256, 192, DISPLAY_FORMAT_CLUT8 | SMOOTH);
	cost_lines("par 8 lignes, RGB565 320x224 agrandi, filtre lineaire", W, 224, DISPLAY_FORMAT_RGB565 | SMOOTH);
	cost_lines("par 8 lignes, CLUT8 320x224 agrandi, filtre lineaire", W, 224, DISPLAY_FORMAT_CLUT8 | SMOOTH);
	cost_lines("par 8 lignes, RGB565 320x224, hauteur gardee", W, 224, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_KEEP_HEIGHT);
	cost_lines("par 8 lignes, CLUT8 320x224, hauteur gardee", W, 224, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH | DISPLAY_KEEP_HEIGHT);
	return 0;
}
#elif defined PSX
#define SMOOTH (DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR)
#define WIDTH(w) \
	cost("RGB565 " #w "x240", w, H, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH); \
	cost("RGB565 " #w "x240, filtre lineaire", w, H, DISPLAY_FORMAT_RGB565 | SMOOTH); \
	cost_vram("ABGR1555 " #w "x240", w, 0); \
	cost_vram("ABGR1555 " #w "x240, filtre lineaire", w, DISPLAY_FILTER_LINEAR)
int main(void) {
	playstation();
	WIDTH(256);
	WIDTH(320);
	WIDTH(368);
	WIDTH(384);
	WIDTH(512);
	WIDTH(640);
	cost("RGB565 288x240, filtre lineaire", 288, H, DISPLAY_FORMAT_RGB565 | SMOOTH);
	cost("RGB565 304x240, filtre lineaire", 304, H, DISPLAY_FORMAT_RGB565 | SMOOTH);
	cost("RGB565 336x240, filtre lineaire", 336, H, DISPLAY_FORMAT_RGB565 | SMOOTH);
	cost("RGB565 352x240, filtre lineaire", 352, H, DISPLAY_FORMAT_RGB565 | SMOOTH);
	cost("RGB565 448x224, filtre lineaire", 448, 224, DISPLAY_FORMAT_RGB565 | SMOOTH);
	cost("RGB565 640x480, filtre lineaire", 640, 480, DISPLAY_FORMAT_RGB565 | SMOOTH);
	cost_movie("RGB888 256x240, ligne par ligne, filtre lineaire", 256, DISPLAY_FILTER_LINEAR);
	cost_movie("RGB888 320x240, ligne par ligne", 320, 0);
	cost_movie("RGB888 640x240, ligne par ligne, filtre lineaire", 640, DISPLAY_FILTER_LINEAR);
	return 0;
}
#else
int main(void) {
#ifndef ORIGINAL
	int i;
	test("sans etirement     : ", 0, false);
	test("etirement simple   : ", DISPLAY_STRETCH, false);
	for(i = 0; i < 4; i++)
		test("etirement lineaire : ", DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, false);
	same();
	rotated();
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
#endif
