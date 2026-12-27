/* Images de 256 points de large, comme celles de beaucoup d'émulateurs, sur les 320 points de l'écran : scale_256_nearest() et
 * scale_256_linear() comparées, point par point, à un modèle écrit simplement, pour des images au hasard à toutes les adresses.
 * Puis display_flip(), qui s'en sert pour un écran de 256 points de large avec DISPLAY_STRETCH : au plus proche, l'image doit
 * rester celle d'avant. Enfin la durée d'une image de 256x224, caches vides, comme dans un émulateur qui vient de la dessiner. */
#include "bench.h"
#include <string.h>
#include <dingoo/slcd.h>
#include <sml/display.h>
#include <sml/scale.h>
#define SW 256
#define DW 320
#define DH 240
#define LINES 480 /* hauteur de la plus grande image essayée */
static u16 image[(SW + 16) * LINES + 64] __attribute__((aligned(32)));
static u16 screen[(DW + 20) * LINES + 256] __attribute__((aligned(32)));
static u16 want[DW * LINES];
static u32 from[LINES];

/* ---- Modèle : chaque composante à part ---- */
#define RED(c) ((c) >> 11 & 31)
#define GREEN(c) ((c) >> 5 & 63)
#define BLUE(c) ((c) & 31)
#define COLOR(r, g, b) ((r) << 11 | (g) << 5 | (b))
/* Un quart de a, arrondi vers le bas, et trois quarts de b, arrondis vers le haut */
static u32 quarter(u32 a, u32 b) {
	return COLOR(RED(b) - (RED(b) >> 2) + (RED(a) >> 2), GREEN(b) - (GREEN(b) >> 2) + (GREEN(a) >> 2),
	             BLUE(b) - (BLUE(b) >> 2) + (BLUE(a) >> 2));
}
/* Moyenne, arrondie vers le haut */
static u32 half(u32 a, u32 b) {
	return COLOR((RED(a) + RED(b) + 1) >> 1, (GREEN(a) + GREEN(b) + 1) >> 1, (BLUE(a) + BLUE(b) + 1) >> 1);
}
/* Une ligne. Au plus proche, le point x de l'écran est celui que display_flip() a toujours choisi : position de départ et pas en
 * 16.16, tous deux arrondis vers le bas. */
static void model_line(u16* d, const u16* s, int linear) {
	u32 step = (SW << 16) / DW, pos = step >> 1;
	int i;
	if(!linear) {
		for(i = 0; i < DW; i++, pos += step)
			d[i] = s[pos >> 16];
		return;
	}
	for(i = 0; i < SW / 4; i++, s += 4, d += 5) {
		d[0] = s[0];
		d[1] = quarter(s[0], s[1]);
		d[2] = half(s[1], s[2]);
		d[3] = quarter(s[3], s[2]);
		d[4] = s[3];
	}
}
/* L'image attendue, dans want[] : dl lignes de 320 points pour sl lignes de 256 points, espacées de sp octets. Les lignes sont
 * choisies comme les points. Avec le lissage, la dernière copie d'une ligne répétée est la moyenne de ses deux voisines. */
static void model(const u16* s, int sp, u32 sl, u32 dl, int linear) {
	u32 step = dl == sl ? 0x10000 : (sl << 16) / dl, pos = dl == sl ? 0 : step >> 1, j, i;
	for(j = 0; j < dl; j++, pos += step) {
		from[j] = pos >> 16;
		model_line(want + j * DW, (const u16*)((const u8*)s + (int)from[j] * sp), linear);
	}
	for(j = 1; linear && j + 1 < dl; j++)
		if(from[j] == from[j - 1] && from[j + 1] == from[j] + 1)
			for(i = 0; i < DW; i++)
				want[j * DW + i] = half(want[(j - 1) * DW + i], want[(j + 1) * DW + i]);
}

/* ---- Comparaisons ---- */
static u32 wrong, outside, cases;
static void report(const char* name) {
	out(2, name);
	if(wrong || outside) {
		out(2, " : FAUX (obtenu ");
		outu(2, wrong, 0);
		out(2, " points faux et ");
		outu(2, outside, 0);
		out(2, " ecrits ailleurs, attendu 0)\n");
	} else {
		out(2, " : ok (");
		outu(2, cases, 0);
		out(2, " images)\n");
	}
	wrong = outside = cases = 0;
}
/* Une image de sl lignes, à so points du début de image[], devient dl lignes à d_o points du début de screen[]. sp et dp sont les
 * écarts entre deux lignes, en octets : négatifs, les lignes vont de bas en haut. Tout ce qui entoure les 320 points de chaque
 * ligne doit rester intact. */
static void one(int linear, u32 so, int sp, u32 sl, u32 d_o, int dp, u32 dl) {
	u32 i, j, n = sizeof screen / 2, pitch = (dp < 0 ? -dp : dp) / 2;
	const u16* s = image + so;
	u16* d = screen + d_o;
	if(sp < 0)
		s = (const u16*)((const u8*)s - (int)(sl - 1) * sp);
	if(dp < 0)
		d = (u16*)((u8*)d - (int)(dl - 1) * dp);
	for(i = 0; i < n; i++)
		screen[i] = 0xAAAA;
	model(s, sp, sl, dl, linear);
	(linear ? scale_256_linear : scale_256_nearest)(d, dp, dl, s, sp, sl);
	for(j = 0; j < dl; j++) {
		const u16* line = (const u16*)((const u8*)d + (int)j * dp);
		for(i = 0; i < DW; i++)
			wrong += line[i] != want[j * DW + i];
	}
	for(i = 0; i < n; i++)
		if(i < d_o || (i - d_o) / pitch >= dl || (i - d_o) % pitch >= DW)
			outside += screen[i] != 0xAAAA;
	cases++;
}
static void checks(int linear) {
	const char* q = linear ? "lisse" : "plus proche";
	char name[100];
	u32 i;
	/* image et destination à toutes les adresses paires d'un mot et d'une ligne de cache, lignes plus espacées que leur largeur */
	for(i = 0; i < 48; i++)
		one(linear, i % 5, 512 + 2 * (i % 7), 9, 16 + i % 17, 640 + 2 * (i % 3), 9);
	strcpy(name, q), strcat(name, ", 9 lignes a toutes les adresses");
	report(name);
	/* mémoire d'écran qui commence à chaque endroit d'une ligne de cache */
	for(i = 0; i < 16; i++)
		one(linear, 0, 512, 5, 16 + i, 640, 5);
	strcpy(name, q), strcat(name, ", ecran a chaque adresse d'une ligne de cache");
	report(name);
	/* hauteurs des émulateurs, gardées ou étirées sur les 240 lignes de l'écran */
	one(linear, 0, 512, 224, 0, 640, 224);
	one(linear, 0, 512, 239, 0, 640, 239);
	one(linear, 0, 512, 240, 0, 640, 240);
	one(linear, 0, 512, 192, 0, 640, 192);
	strcpy(name, q), strcat(name, ", 224, 239, 240 et 192 lignes gardees");
	report(name);
	one(linear, 0, 512, 224, 0, 640, 240);
	one(linear, 0, 512, 239, 0, 640, 240);
	one(linear, 0, 512, 192, 0, 640, 240);
	one(linear, 3, 540, 224, 5, 660, 240);
	strcpy(name, q), strcat(name, ", 224, 239 et 192 lignes etirees sur 240");
	report(name);
	/* autres hauteurs : lignes répétées plusieurs fois, une seule ligne, hauteur réduite */
	one(linear, 0, 512, 120, 0, 640, 240);
	one(linear, 0, 512, 100, 0, 640, 240);
	one(linear, 0, 512, 1, 0, 640, 240);
	one(linear, 0, 512, 224, 0, 640, 448);
	one(linear, 0, 512, 7, 0, 640, 3);
	one(linear, 0, 512, 448, 0, 640, 240);
	one(linear, 0, 512, 250, 0, 640, 240);
	one(linear, 1, 514, 1, 3, 646, 1);
	strcpy(name, q), strcat(name, ", autres hauteurs");
	report(name);
	/* lignes rangées de bas en haut, dans l'image, dans la destination, puis dans les deux */
	one(linear, 0, -512, 224, 0, 640, 240);
	one(linear, 0, 512, 224, 0, -640, 240);
	one(linear, 1, -520, 30, 7, -652, 31);
	strcpy(name, q), strcat(name, ", lignes de bas en haut");
	report(name);
	/* rien à faire : aucun point ne doit changer */
	for(i = 0; i < sizeof screen / 2; i++)
		screen[i] = 0xAAAA;
	(linear ? scale_256_linear : scale_256_nearest)(screen, 640, 0, image, 512, 224);
	(linear ? scale_256_linear : scale_256_nearest)(screen, 640, 240, image, 512, 0);
	for(i = 0; i < sizeof screen / 2; i++)
		outside += screen[i] != 0xAAAA;
	cases = 2;
	strcpy(name, q), strcat(name, ", aucune ligne");
	report(name);
}
/* Couleur unie : elle ne doit ni foncer ni éclaircir. Points noirs et blancs mêlés : seulement des gris, sans teinte. */
static void plain(void) {
	u32 i, j, bad = 0;
	for(j = 0; j < 3; j++) {
		u32 c = j == 0 ? 0xFFFF : j == 1 ? 0x0000 : rnd() & 0xFFFF;
		for(i = 0; i < SW * 2; i++)
			image[i] = c;
		scale_256_linear(screen, 640, 3, image, 512, 2);
		for(i = 0; i < DW * 3; i++)
			bad += screen[i] != c;
	}
	out(2, bad ? "lisse, couleur unie : FAUX (elle change)\n" : "lisse, couleur unie : ok\n");
	for(i = 0, bad = 0; i < SW; i++)
		image[i] = rnd() & 1 ? 0xFFFF : 0;
	scale_256_linear(screen, 640, 1, image, 512, 1);
	for(i = 0; i < DW; i++) {
		u32 c = screen[i];
		bad += RED(c) != BLUE(c) || (GREEN(c) >> 1) != BLUE(c); /* un gris, du noir au blanc */
	}
	out(2, bad ? "lisse, noir et blanc : FAUX (points colores)\n" : "lisse, noir et blanc : ok\n");
}

/* ---- display_flip() ---- */
/* Filtre linéaire de display_flip(), pour les images qui ne passent pas par scale.h, vérifié comme dans le test « display »
 * (src/t_display.c). Position dans l'image du point i de l'écran : partie entière, et reste sur 2 * screen. */
static int first(int i, int size, int screen, int* rest) {
	int p = 2 * i * (size >= screen ? size : size - 1) + (size > screen ? size - screen : 0);
	*rest = p % (2 * screen);
	return p / (2 * screen);
}
/* Moyenne de 4 points : erreur permise d'un niveau, plus 1/32 de l'écart entre ces points */
static int bilinear(u32 got, u32 stride, int w, int h, int x, int y) {
	int fu, fv, iu = first(x, w, DW, &fu), iv = first(y, h, DH, &fv), i, k;
	u32 c[4];
	for(k = 0; k < 4; k++)
		c[k] = image[(iv + (k > 1 && fv)) * stride + iu + ((k & 1) && fu)];
	for(i = 0; i < 3; i++) {
		static const int shift[3] = {11, 5, 0}, mask[3] = {31, 63, 31};
		int unit = 4 * DW * DH, sum = 0, lo = 63, hi = 0, err;
		for(k = 0; k < 4; k++) {
			int n = c[k] >> shift[i] & mask[i];
			sum += n * (k & 1 ? fu : 2 * DW - fu) * (k > 1 ? fv : 2 * DH - fv);
			lo = n < lo ? n : lo;
			hi = n > hi ? n : hi;
		}
		err = (int)(got >> shift[i] & mask[i]) * unit - sum;
		if((err < 0 ? -err : err) > unit / 32 * (32 + hi - lo))
			return 0;
	}
	return 1;
}
/* Une image de w x h points, lignes espacées de stride points, affichée avec ces options. L'écran entier est comparé au modèle
 * de scale.h, retourné s'il le faut, ou bien (old) au filtre linéaire que display_flip() garde pour les autres images. */
static void flip(u32 w, u32 h, u32 stride, u32 flags, int old) {
	display* d = display_create(w, h, stride, DISPLAY_FORMAT_RGB565 | flags, image, NULL);
	const u16* lcd = _lcd_get_frame();
	u32 x, y;
	cases++;
	if(!d || display_flip(d) != (void*)image) {
		wrong += DW * DH;
		return;
	}
	if(!old)
		model(image, stride * 2, h, DH, (flags & DISPLAY_FILTER_LINEAR) != 0);
	for(y = 0; y < DH; y++)
		for(x = 0; x < DW; x++) {
			u32 u = flags & DISPLAY_HFLIP ? DW - 1 - x : x, v = flags & DISPLAY_VFLIP ? DH - 1 - y : y;
			wrong += old ? !bilinear(lcd[y * DW + x], stride, w, h, u, v) : lcd[y * DW + x] != want[v * DW + u];
		}
	display_delete(d);
}
static void flips(void) {
	static const u32 heights[] = {240, 239, 224, 192, 200, 216, 232, 160, 144, 121, 120, 100, 17, 1, 241, 256, 448, 478};
	u32 i;
	for(i = 0; i < sizeof heights / sizeof *heights; i++)
		flip(SW, heights[i], SW + (i % 3 == 1 ? 1 : i % 3 == 2 ? 8 : 0), DISPLAY_STRETCH, 0);
	report("display_flip(), DISPLAY_STRETCH, de 1 a 478 lignes : memes points qu'avant");
	for(i = 0; i < 11; i++)
		flip(SW, heights[i], SW + (i % 3 == 1 ? 1 : i % 3 == 2 ? 8 : 0), DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, 0);
	report("display_flip(), DISPLAY_FILTER_LINEAR, de 120 a 240 lignes : filtre de scale.h");
	flip(SW, 119, SW, DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, 1);
	flip(SW, 100, SW + 1, DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, 1);
	flip(SW, 241, SW, DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, 1);
	flip(SW, 448, SW + 8, DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, 1);
	report("display_flip(), DISPLAY_FILTER_LINEAR, autres hauteurs : filtre lineaire d'avant");
	flip(SW, 224, SW, DISPLAY_STRETCH | DISPLAY_HFLIP, 0);
	flip(SW, 224, SW, DISPLAY_STRETCH | DISPLAY_VFLIP, 0);
	flip(SW, 192, SW + 1, DISPLAY_STRETCH | DISPLAY_HFLIP | DISPLAY_VFLIP, 0);
	flip(SW, 224, SW, DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR | DISPLAY_HFLIP, 1);
	flip(SW, 224, SW, DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR | DISPLAY_VFLIP, 1);
	report("display_flip(), image retournee : memes points qu'avant, filtre lineaire d'avant");
	flip(252, 224, 252, DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, 1);
	flip(260, 224, 260, DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, 1);
	report("display_flip(), 252 et 260 points de large : filtre lineaire d'avant");
}

/* ---- Durées, caches vides ---- */
static u32 firmware; /* ce que coûte _lcd_set_frame() dans le mini-firmware, qui recopie l'image et en fait la somme */
static void flip_cost(const char* name, u32 w, u32 h, u32 flags) {
	display* d = display_create(w, h, w, DISPLAY_FORMAT_RGB565 | flags, image, NULL);
	u32 c;
	display_flip(d);
	COLDRUN(c, display_flip(d));
	row(name, c - firmware);
	display_delete(d);
}
static void copy(void) {
	u32 j;
	for(j = 0; j < 224; j++)
		memcpy(screen + j * DW, image + j * SW, SW * 2);
}
#define SCALE(q, so, d_o, sl, dl) (q ? scale_256_linear : scale_256_nearest)(screen + (d_o), 640, dl, image + (so), 512, sl)
int main(void) {
	u32 i, c;
	for(i = 0; i < sizeof image / 2; i++)
		image[i] = rnd();
	checks(0);
	checks(1);
	plain();
	for(i = 0; i < sizeof image / 2; i++)
		image[i] = rnd();
	flips();
	for(i = 0; i < sizeof image / 2; i++)
		image[i] = rnd();
	COLDRUN(c, copy());
	row("256x224 recopie sans changer de taille, memcpy() par ligne", c);
	COLDRUN(c, SCALE(0, 0, 0, 224, 224));
	row("256x224 -> 320x224, plus proche", c);
	COLDRUN(c, SCALE(1, 0, 0, 224, 224));
	row("256x224 -> 320x224, lisse", c);
	COLDRUN(c, SCALE(0, 0, 0, 224, 240));
	row("256x224 -> 320x240, plus proche", c);
	COLDRUN(c, SCALE(1, 0, 0, 224, 240));
	row("256x224 -> 320x240, lisse", c);
	COLDRUN(c, SCALE(0, 0, 0, 240, 240));
	row("256x240 -> 320x240, plus proche", c);
	COLDRUN(c, SCALE(1, 0, 0, 240, 240));
	row("256x240 -> 320x240, lisse", c);
	COLDRUN(c, SCALE(0, 0, 0, 192, 240));
	row("256x192 -> 320x240, plus proche", c);
	COLDRUN(c, SCALE(1, 0, 0, 192, 240));
	row("256x192 -> 320x240, lisse", c);
	COLDRUN(c, SCALE(0, 1, 0, 224, 224));
	row("256x224 -> 320x224, plus proche, image a une adresse impaire", c);
	COLDRUN(c, SCALE(1, 1, 0, 224, 224));
	row("256x224 -> 320x224, lisse, image a une adresse impaire", c);
	COLDRUN(c, SCALE(0, 0, 4, 224, 224));
	row("256x224 -> 320x224, plus proche, ecran a 8 octets d'une ligne de cache", c);
	COLDRUN(c, SCALE(1, 0, 4, 224, 224));
	row("256x224 -> 320x224, lisse, ecran a 8 octets d'une ligne de cache", c);
	COLDRUN(c, SCALE(0, 0, 1, 224, 224));
	row("256x224 -> 320x224, plus proche, ecran au milieu d'un mot", c);
	COLDRUN(c, SCALE(1, 0, 1, 224, 224));
	row("256x224 -> 320x224, lisse, ecran au milieu d'un mot", c);
	COLDRUN(firmware, _lcd_set_frame());
	row("_lcd_set_frame() du mini-firmware, retire des durees de display_flip()", firmware);
	flip_cost("display_flip(), 256x224 sans etirement", SW, 224, 0);
	flip_cost("display_flip(), 256x224 DISPLAY_STRETCH", SW, 224, DISPLAY_STRETCH);
	flip_cost("display_flip(), 256x224 DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR", SW, 224, DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR);
	flip_cost("display_flip(), 256x240 sans etirement", SW, 240, 0);
	flip_cost("display_flip(), 256x240 DISPLAY_STRETCH", SW, 240, DISPLAY_STRETCH);
	flip_cost("display_flip(), 256x240 DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR", SW, 240, DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR);
	flip_cost("display_flip(), 256x192 sans etirement", SW, 192, 0);
	flip_cost("display_flip(), 256x192 DISPLAY_STRETCH", SW, 192, DISPLAY_STRETCH);
	flip_cost("display_flip(), 256x192 DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR", SW, 192, DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR);
	flip_cost("display_flip(), 256x224 DISPLAY_STRETCH | DISPLAY_VFLIP", SW, 224, DISPLAY_STRETCH | DISPLAY_VFLIP);
	flip_cost("display_flip(), 256x224 DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR | DISPLAY_VFLIP (filtre d'avant)", SW, 224,
	          DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR | DISPLAY_VFLIP);
	flip_cost("display_flip(), 256x448 DISPLAY_STRETCH", SW, 448, DISPLAY_STRETCH);
	flip_cost("display_flip(), 320x240", DW, DH, 0);
	return 0;
}
