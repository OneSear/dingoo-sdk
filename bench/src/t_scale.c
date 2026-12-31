/* sml/scale.h : images de 160 à 640 points de large, comparées point par point au modèle de modele_scale.h, à toutes sortes
 * d'adresses, d'un seul coup, par paquets de lignes, ligne par ligne, avec des lignes que le programme écrit lui-même et avec des
 * lignes données deux fois ou en avance. Puis toutes les largeurs possibles, et la durée d'une image, caches vides (partie 3.22). */
#include "modele_scale.h"
#include <string.h>
#include <sml/scale.h>
#define IW 700
static u16 image[IW * 490] __attribute__((aligned(32)));
static u16 screen[340 * 260 + 64] __attribute__((aligned(32)));
static u16 row_a[320], row_b[320];
static u32 images, wrong, area = sizeof screen / 2; /* area : ce que one() contrôle de screen[] */
/* Une ligne de la destination, sans changer la hauteur : les points qui la font sont les mêmes pour toute l'image */
static struct {
	u16 a, b, way;
} points[320];
static void model_points(u32 sw, u32 dw, bool linear) {
	u32 x, a, b;
	for(x = 0; x < dw; x++) {
		points[x].way = scale_point(sw, dw, x, linear, &a, &b);
		points[x].a = a;
		points[x].b = b;
	}
}
static void model_line(u16* out, const u16* s, u32 dw) {
	u32 x;
	for(x = 0; x < dw; x++)
		out[x] = points[x].way == ONE ? s[points[x].a] : blend(points[x].way, s[points[x].a], s[points[x].b]);
}
enum { WHOLE, ONE_BY_ONE, SOME, PLACE, AGAIN, WAYS };
static bool draw(u16* d, int dp, u32 dw, u32 dl, const u16* s, int sp, u32 sw, u32 sl, bool linear, int way) {
	static u16 line[IW];
	scale_image im;
	u32 y, n;
	if(way == WHOLE && linear)
		return scale_linear(d, dp, dw, dl, s, sp, sw, sl);
	if(!scale_begin(&im, d, dp, dw, dl, sw, sl, linear))
		return false;
	for(y = 0; y < sl; y += n, s = (const u16*)((const u8*)s + (int)n * sp)) {
		n = way == WHOLE ? sl : 1;
		if(way == SOME) {
			n = 1 + rnd() % 9;
			n = n > sl - y ? sl - y : n;
			scale_lines(&im, s, sp, n);
		} else if(way == ONE_BY_ONE) { /* toujours dans le même tampon, à trois adresses */
			memcpy(line + y % 3, s, sw * 2);
			scale_lines(&im, line + y % 3, 0, 1);
		} else if(way == AGAIN) { /* d'autres lignes ici ou plus loin, puis les bonnes, avec celles d'avant qui en dépendent */
			u32 k, at = y + rnd() % 6, m = 1 + rnd() % 5;
			n = 1 + rnd() % 9;
			n = n > sl - y ? sl - y : n;
			if(at < sl && rnd() % 2) {
				scale_seek(&im, at);
				scale_lines(&im, image + rnd() % 64 * 2, sp, m > sl - at ? sl - at : m);
			}
			for(k = rnd() % 3 % (y + 1); linear && scale_mixed(sl, dl, y - k);)
				k++;
			if(im.line != y - k)
				scale_seek(&im, y - k);
			scale_lines(&im, (const u16*)((const u8*)s - (int)k * sp), sp, n + k);
		} else if(way == PLACE && sw == dw && scale_place(&im)) { /* écrite par le programme lui-même */
			memcpy(scale_place(&im), s, sw * 2);
			scale_lines(&im, 0, 0, 1);
		} else
			scale_lines(&im, s, sp, n);
	}
	return true;
}
/* Une image de sw x sl points, à so points du début de image[], lignes espacées de sp points, devient dw x dl points à d0 points du
 * début de screen[], lignes espacées de dp points. Rien ne doit être écrit ailleurs. */
static void one(u32 sw, u32 sl, u32 dw, u32 dl, bool linear, u32 sp, u32 dp, u32 so, u32 d0, int way) {
	u32 i, x, y, a, b, bad = 0, n = area, last = ~0u;
	for(i = 0; i < n; i++)
		screen[i] = 0xAAAA;
	images++;
	if(!draw(screen + d0, dp * 2, dw, dl, image + so, sp * 2, sw, sl, linear, way)) {
		wrong++;
		return;
	}
	model_points(sw, dw, linear);
	for(i = 0; i < d0; i++)
		bad += screen[i] != 0xAAAA;
	for(y = 0; d0 + y * dp < n; y++) {
		const u16* got = screen + d0 + y * dp;
		u32 end = n - (d0 + y * dp) < dp ? n - (d0 + y * dp) : dp;
		if(y >= dl) {
			for(x = 0; x < end; x++)
				bad += got[x] != 0xAAAA;
			continue;
		}
		int mix = scale_row(sl, dl, y, linear, &a, &b);
		if(a != last)
			model_line(row_a, image + so + a * sp, dw);
		last = a;
		if(mix != ONE)
			model_line(row_b, image + so + b * sp, dw);
		for(x = 0; x < dw; x++)
			bad += got[x] != (mix == ONE ? row_a[x] : blend(mix, row_a[x], row_b[x]));
		for(; x < end; x++)
			bad += got[x] != 0xAAAA;
	}
	wrong += bad != 0;
}
static void report(const char* name) {
	out(1, name);
	outu(1, wrong, 0);
	out(1, " images fausses sur ");
	outu(1, images, 0);
	out(1, "\n");
	images = wrong = 0;
}
/* Les tailles des consoles et d'autres, dans des dispositions tirées au hasard */
static void sizes(const char* name, u32 sw, u32 dw, bool linear) {
	static const u16 h[][2] = {{144, 240}, {144, 216}, {160, 213}, {152, 228}, {224, 240}, {240, 240}, {288, 240}, {480, 240}, {1, 7}, {5, 1}};
	u32 k;
	for(k = 0; k < sizeof h / sizeof *h; k++) {
		one(sw, h[k][0], dw, h[k][1], linear, sw, 320, 0, 0, k % WAYS);
		one(sw, h[k][0], dw, h[k][1], linear, sw + 2 * (rnd() % 20), 320 + 2 * (rnd() % 8), 2 * (rnd() % 16), 2 * (rnd() % 16), (k + 1) % WAYS);
		one(sw, h[k][0], dw, h[k][1], linear, sw + rnd() % 20, 320 + rnd() % 16, rnd() % 32, rnd() % 32, (k + 2) % WAYS);
		one(sw, h[k][0], dw, h[k][1], linear, sw, 320, 0, 0, AGAIN);
	}
	report(name);
}
/* La même largeur, et assez de points pour que chaque ligne de l'écran soit réservée d'avance dans le cache : rien ne doit changer
 * à côté d'elle, quelle que soit son adresse */
static void large(const char* name, bool linear) {
	u32 k, w, h;
	for(k = 0; k < 64; k++) {
		w = 16 * (14 + rnd() % 7);
		h = 8192 / w + 1 + rnd() % 40;
		one(w, h, w, h + rnd() % 30, linear, w + rnd() % 20, w + 1 + rnd() % 20, rnd() % 32, k % 32, WHOLE);
	}
	report(name);
}
/* Toutes les largeurs, jusqu'à 656 points pour 328 : celles que scale.h ne connaît pas sont refusées sans que rien ne soit écrit, et
 * les autres font l'image attendue, plus haute ou moins haute. */
static bool take(u32 sw, u32 dw, bool linear, u32 dl, u32 sl) {
	scale_image im;
	return linear ? scale_linear(screen + 16, 640, dw, dl, image, IW * 2, sw, sl) : scale_begin(&im, screen + 16, 640, dw, dl, sw, sl, false);
}
static void widths(bool linear) {
	static u16 known[400][2];
	u32 sw, dw, i, n = 0, bad = 0;
	for(i = 0; i < sizeof screen / 2; i++)
		screen[i] = 0xAAAA;
	for(sw = 0; sw <= 656; sw++)
		for(dw = 0; dw <= 328; dw++)
			if(!sw || !dw || dw > 320 || !(linear ? scale_known(sw, dw) : sw == dw || (sw * 5 == dw * 4 && sw % 64 == 0)))
				bad += take(sw, dw, linear, 3, 3);
			else if(n < sizeof known / sizeof *known) {
				known[n][0] = sw;
				known[n++][1] = dw;
			}
	bad += take(256, 320, linear, 0, 3) + take(256, 320, linear, 3, 0);
	for(i = 0; i < sizeof screen / 2; i++)
		bad += screen[i] != 0xAAAA;
	area = 12 * 336 + 64;
	for(i = 0; i < n; i++) {
		sw = known[i][0];
		dw = known[i][1];
		one(sw, 5 + rnd() % 4, dw, 3 + rnd() % 8, linear, sw + rnd() % 20, 320 + rnd() % 16, rnd() % 32, rnd() % 32, i % WAYS);
	}
	for(i = area; i < sizeof screen / 2; i++)
		bad += screen[i] != 0xAAAA;
	area = sizeof screen / 2;
	outu(1, n, 0);
	out(1, linear ? " largeurs acceptees, lissees" : " largeurs acceptees, au plus proche");
	report(bad ? ", FAUX : " : ", les autres refusees : ");
}
static void cost(const char* name, u32 sw, u32 sl, u32 dw, u32 dl) {
	u32 a;
	COLDRUN(a, scale_linear(screen, 640, dw, dl, image, sw * 2, sw, sl));
	row(name, a);
}
int main(void) {
	u32 i;
	for(i = 0; i < sizeof image / 4; i++)
		((u32*)image)[i] = rnd();
	sizes("160 -> 320, lisse          : ", 160, 320, true);
	sizes("160 -> 240, lisse          : ", 160, 240, true);
	sizes("240 -> 320, lisse          : ", 240, 320, true);
	sizes("256 -> 320, lisse          : ", 256, 320, true);
	sizes("288 -> 320, lisse          : ", 288, 320, true);
	sizes("304 -> 320, lisse          : ", 304, 320, true);
	sizes("336 -> 320, lisse          : ", 336, 320, true);
	sizes("352 -> 320, lisse          : ", 352, 320, true);
	sizes("368 -> 320, lisse          : ", 368, 320, true);
	sizes("384 -> 320, lisse          : ", 384, 320, true);
	sizes("448 -> 320, lisse          : ", 448, 320, true);
	sizes("512 -> 320, lisse          : ", 512, 320, true);
	sizes("640 -> 320, lisse          : ", 640, 320, true);
	sizes("224 -> 192, lisse          : ", 224, 192, true);
	sizes("240 -> 192, lisse          : ", 240, 192, true);
	sizes("320 -> 256, lisse          : ", 320, 256, true);
	sizes("320 -> 320, lisse          : ", 320, 320, true);
	sizes("250 -> 250, lisse          : ", 250, 250, true);
	sizes("256 -> 320, au plus proche : ", 256, 320, false);
	sizes("250 -> 250, au plus proche : ", 250, 250, false);
	large("224 a 320, meme largeur, lisse          : ", true);
	large("224 a 320, meme largeur, au plus proche : ", false);
	widths(true);
	widths(false);
	cost("160x144 -> 320x240", 160, 144, 320, 240);
	cost("160x144 -> 240x216", 160, 144, 240, 216);
	cost("240x160 -> 320x240", 240, 160, 320, 240);
	cost("240x160 -> 320x213", 240, 160, 320, 213);
	cost("240x224 -> 320x240", 240, 224, 320, 240);
	cost("256x224 -> 320x240", 256, 224, 320, 240);
	cost("256x192 -> 320x240", 256, 192, 320, 240);
	cost("288x224 -> 320x240", 288, 224, 320, 240);
	cost("304x224 -> 320x240", 304, 224, 320, 240);
	cost("320x224 -> 320x240", 320, 224, 320, 240);
	cost("336x240 -> 320x240", 336, 240, 320, 240);
	cost("352x240 -> 320x240", 352, 240, 320, 240);
	cost("368x240 -> 320x240", 368, 240, 320, 240);
	cost("384x224 -> 320x240", 384, 224, 320, 240);
	cost("448x224 -> 320x240", 448, 224, 320, 240);
	cost("512x240 -> 320x240", 512, 240, 320, 240);
	cost("640x240 -> 320x240", 640, 240, 320, 240);
	cost("640x480 -> 320x240", 640, 480, 320, 240);
	cost("224x288 -> 192x240", 224, 288, 192, 240);
	cost("224x256 -> 192x240", 224, 256, 192, 240);
	cost("240x320 -> 192x240", 240, 320, 192, 240);
	return 0;
}
