/* Images de 256 points de large, comme celles de beaucoup d'émulateurs, sur les 320 points de l'écran : scale_256_nearest() et
 * scale_256_linear() comparées, point par point, à un modèle écrit simplement, pour des images au hasard à toutes les adresses.
 * Puis la durée d'une image de 256x224, caches vides, comme dans un émulateur qui vient de la dessiner. */
#include "bench.h"
#include <string.h>
#include <sml/scale.h>
#define SW 256
#define DW 320
#define LINES 450 /* hauteur de la plus grande image essayée */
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

/* ---- Durées, caches vides ---- */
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
	return 0;
}
