/* 3D : calcul à virgule fixe, couleurs, réglages, et transformation des sommets (comparée au calcul fait pas à pas). */
#include "fgl_essai.h"
#include <SDL/SDL.h>
#include <math.h>

/* Projection droite, celle des images en deux dimensions : les bords donnés doivent arriver aux bords de l'image */
static fgl_vertex_t place(double x, double y, double z) {
	static fgl_fix16_t m[16];
	fgl_vertex_t v = sommet(P(x), P(y), 0, 0, 0);
	v.z = P(z);
	fgl_matrix_get(m);
	return fgl_transform_vertex(v, m);
}
static void pres_de(const char* nom, fgl_vertex_t v, double x, double y, double z) {
	sprintf(texte_, "obtenu %d %d %d, attendu %d %d %d, en 1/65536", (int)v.x, (int)v.y, (int)v.z, (int)P(x), (int)P(y), (int)P(z));
	dit(nom, abs(v.x - P(x)) <= 64 && abs(v.y - P(y)) <= 64 && abs(v.z - P(z)) <= 64, texte_);
}
static void projection(void) {
	fgl_vertex_t v[2];
	int x, y, faux = 0;
	fgl_matrix_mode_set(FGL_MATRIX_PROJECTION);
	fgl_matrix_identity();
	fgl_ortho(P(-4), P(4), P(3), P(-3), P(1), P(10));
	verifie("fgl_matrix_mode_get()", fgl_matrix_mode_get(), FGL_MATRIX_PROJECTION);
	pres_de("fgl_ortho(), coin du plan proche", place(-4, 3, 1), -1, -1, -1);
	pres_de("fgl_ortho(), coin du plan eloigne", place(4, -3, 10), 1, 1, 1);
	pres_de("fgl_ortho(), milieu", place(0, 0, 5.5), 0, 0, 0);

	/* Des points posés sur chaque pixel d'une image, avec toutes les étapes */
	fgl_matrix_identity();
	fgl_ortho_2d(0, P(320), 0, P(240));
	fgl_matrix_mode_set(FGL_MATRIX_MODEL);
	fgl_matrix_identity();
	fgl_matrix_mode_set(FGL_MATRIX_VIEW);
	fgl_matrix_identity();
	fgl_matrix_mode_set(FGL_MATRIX_VIEWPORT);
	fgl_matrix_identity();
	fgl_viewport(0, 0, P(320), P(240));
	fgl_enable(FGL_TRANSFORM);
	efface(320, 240, 0xFFFF);
	for(x = 0; x < 320; x++) {
		v[0] = sommet(P(x), P(x * 239 / 319), 0, 0, 0);
		v[1] = sommet(P(x + 1), P(x * 239 / 319 + 1), 0, 0, 0);
		v[0].z = v[1].z = 0;
		fgl_color_set(0x7777);
		fgl_draw_array(FGL_SPRITES, v, 2);
	}
	for(y = 0; y < 240; y++)
		for(x = 0; x < 320; x++)
			faux += pixel(x, y) != (y == x * 239 / 319 ? 0x7777 : FOND);
	verifie("fgl_ortho_2d(0, 320, 0, 240), 320 points sur une diagonale : pixels faux", faux, 0);
	fgl_color_set(FGL_COLOR_WHITE);
}

static int ecart_max;
static void angle(const char* nom, fgl_fix16_t obtenu, double attendu) {
	int e = abs(obtenu - (int)(attendu * 65536.0));
	sprintf(texte_, "obtenu %d/65536, attendu %d/65536", (int)obtenu, (int)(attendu * 65536.0));
	dit(nom, e <= 676, texte_); /* 0,0103 radian, l'erreur annoncée */
	if(e > ecart_max)
		ecart_max = e;
}

static void couleurs(void) {
	static const u16 essais[] = {0, 0xFFFF, 0x1234, 0xF81F, 0x07E0, 0x8410};
	unsigned i, n = 0;
	uint8_t r, g, b;
	uint16_t rr, gg, bb;
	fgl_color_t c;
	for(i = 0; i < sizeof essais / sizeof *essais; i++) {
		fgl_color_set(essais[i]);
		fgl_color_get_3ub(&r, &g, &b);
		fgl_color_get_3uh(&rr, &gg, &bb);
		n += r != (rr >> 8) || g != (gg >> 8) || b != (bb >> 8) || r != ((essais[i] >> 11) * 255 + 15) / 31;
		fgl_color_set_3ub(r, g, b);
		fgl_color_get(&c);
		n += c != essais[i];
		fgl_color_set(0);
		fgl_color_set_3uh(rr, gg, bb);
		fgl_color_get(&c);
		n += c != essais[i];
	}
	verifie("fgl_color_set/get_3ub(), _3uh()", n, 0);
	verifie("fgl_color_halfblend()", fgl_color_halfblend(0xF81F, 0x07E0), 0x7BEF & 0x7BEF);
	fgl_color_set(FGL_COLOR_WHITE);
	fgl_depth_buffer_set(prof_);
	verifie("fgl_depth_buffer_get()", fgl_depth_buffer_get() == prof_, 1);
	efface(320, 240, 1);
	fgl_clear_depth(0x1234);
	fgl_clear(FGL_DEPTH_BUFFER_BIT);
	verifie("fgl_clear_depth()", prof_[GARDE] + prof_[GARDE + 320 * 240 - 1] + pixel(5, 5), 2 * 0x1234 + FOND);
	fgl_clear_depth(0xFFFF);
}

/* Découpe des lignes et des images aux bords : le morceau gardé doit être celui d'un calcul en nombres à virgule. */
static int ecarte(fgl_fix16_t obtenu, double attendu, double marge) {
	double e = obtenu - attendu;
	return e > marge || e < -marge;
}
static double entre(double a, double b, double t) { return a + (b - a) * t; }
/* Un nombre à la place "t" entre a et b, si cette place est connue à "pas" près */
static int mal_place(fgl_fix16_t obtenu, double a, double b, double t, double pas) {
	return ecarte(obtenu, entre(a, b, t), 3 + fabs(b - a) * pas);
}
static fgl_vertex_t au_hasard(void) {
	fgl_vertex_t v;
	v.x = (int)(rnd() % (960 << 16)) - (320 << 16);
	v.y = (int)(rnd() % (720 << 16)) - (240 << 16);
	v.z = (int)(rnd() % (3 << 16)) - (1 << 16);
	v.u = rnd() & 0xFFFFFF;
	v.v = rnd() & 0xFFFFFF;
	v.c = rnd();
	return v;
}
static void decoupe(void) {
	static const int limite[3] = {320 << 16, 240 << 16, 1 << 16};
	int i, k, f, faux[6] = {0}, gardes[3] = {0};
	fgl_vertex_t v[3], o[3];
	efface(320, 240, 0x8000);
	for(i = 0; i < 4000; i++) {
		double t[2] = {0, 1};
		fgl_fix16_t *a = &v[0].x, *b = &v[1].x;
		v[0] = au_hasard();
		v[1] = au_hasard();
		if(i % 5 == 0) v[1].x = v[0].x;
		if(i % 7 == 0) v[1].y = v[0].y;
		/* Ligne : entre 0 et la limite moins 1/65536 dans les trois directions */
		for(k = 0; k < 3; k++) {
			double d = (double)b[k] - a[k], t0, t1;
			if(d == 0) {
				if(a[k] < 0 || a[k] >= limite[k]) t[0] = 2;
				continue;
			}
			t0 = (0. - a[k]) / d;
			t1 = (limite[k] - 1. - a[k]) / d;
			if(t0 > t1) { double x = t0; t0 = t1; t1 = x; }
			if(t0 > t[0]) t[0] = t0;
			if(t1 < t[1]) t[1] = t1;
		}
		memset(o, 0, sizeof(o));
		k = fgl_clip_line(&v[0], &v[1], o);
		if(t[0] > t[1] + 1e-4 || t[1] > t[0] + 1e-4) /* sinon la ligne ne fait que toucher un coin */
			faux[0] += k != (t[0] < t[1] ? 2 : 0);
		if(k && t[0] < t[1]) {
			double pas = 0; /* place d'un bord : à 1/65536 près dans la direction où la ligne avance le moins */
			gardes[0]++;
			for(k = 0; k < 3; k++)
				if(a[k] != b[k] && 3 / fabs((double)b[k] - a[k]) > pas) pas = 3 / fabs((double)b[k] - a[k]);
			for(k = 0; k < 2; k++) {
				f = mal_place(o[k].x, v[0].x, v[1].x, t[k], pas) || mal_place(o[k].y, v[0].y, v[1].y, t[k], pas) || mal_place(o[k].z, v[0].z, v[1].z, t[k], pas)
					|| mal_place(o[k].u, v[0].u, v[1].u, t[k], pas) || mal_place(o[k].v, v[0].v, v[1].v, t[k], pas);
				f |= o[k].x < 0 || o[k].x >= limite[0] || o[k].y < 0 || o[k].y >= limite[1] || o[k].z < 0 || o[k].z >= limite[2];
				f |= ecarte(fgl_color_red(o[k].c), entre(fgl_color_red(v[0].c), fgl_color_red(v[1].c), t[k]), 3)
					|| ecarte(fgl_color_green(o[k].c), entre(fgl_color_green(v[0].c), fgl_color_green(v[1].c), t[k]), 3)
					|| ecarte(fgl_color_blue(o[k].c), entre(fgl_color_blue(v[0].c), fgl_color_blue(v[1].c), t[k]), 3);
				faux[1] += f;
			}
		}
		/* Une seule direction à la fois */
		fgl_clip_line_x(&v[0], &v[1], o);
		if(!(v[0].x < 0 && v[1].x < 0) && !(v[0].x >= limite[0] && v[1].x >= limite[0]))
			faux[2] += o[0].x < 0 || o[1].x < 0 || o[0].x >= limite[0] || o[1].x >= limite[0];
		fgl_clip_line_y(&v[0], &v[1], o);
		if(!(v[0].y < 0 && v[1].y < 0) && !(v[0].y >= limite[1] && v[1].y >= limite[1]))
			faux[2] += o[0].y < 0 || o[1].y < 0 || o[0].y >= limite[1] || o[1].y >= limite[1];
		fgl_clip_line_z(&v[0], &v[1], o);
		if(!(v[0].z < 0 && v[1].z < 0) && !(v[0].z >= limite[2] && v[1].z >= limite[2]))
			faux[2] += o[0].z < 0 || o[1].z < 0 || o[0].z >= limite[2] || o[1].z >= limite[2];
		/* Point */
		f = v[0].x >= 0 && v[0].x < limite[0] && v[0].y >= 0 && v[0].y < limite[1] && v[0].z >= 0 && v[0].z < limite[2];
		faux[3] += fgl_clip_point(&v[0], o) != f || (f && memcmp(&v[0], o, sizeof(o[0])));
		/* Image : le rectangle commun avec l'écran, et la partie de la texture qui va avec */
		k = fgl_clip_sprite(v, o);
		{
			double z = ((double)v[0].z + v[1].z) / 2, x0, x1, y0, y1;
			int h = v[0].y > v[1].y;
			x0 = v[h].x < 0 ? 0 : v[h].x > limite[0] ? limite[0] : v[h].x;
			x1 = v[!h].x < 0 ? 0 : v[!h].x > limite[0] ? limite[0] : v[!h].x;
			y0 = v[h].y < 0 ? 0 : v[h].y;
			y1 = v[!h].y > limite[1] ? limite[1] : v[!h].y;
			f = z >= 0 && z < limite[2] && x0 != x1 && y0 < y1;
			if(k != (f ? 2 : 0)) faux[4]++;
			else if(f) {
				gardes[1]++;
				faux[4] += o[0].x != x0 || o[1].x != x1 || o[0].y != y0 || o[1].y != y1 || o[0].z != o[1].z || ecarte(o[0].z, z, 1);
				faux[4] += ecarte(o[0].u, entre(v[h].u, v[!h].u, (x0 - v[h].x) / ((double)v[!h].x - v[h].x)), 2) || ecarte(o[1].v, entre(v[h].v, v[!h].v, (y1 - v[h].y) / ((double)v[!h].y - v[h].y)), 2);
			}
		}
		/* Triangle : rangé de haut en bas, sauf s'il est tout entier d'un côté */
		v[2] = au_hasard();
		k = fgl_clip_triangle(v, o);
		for(f = 0; f < 3; f++) {
			a = &v[0].x + f;
			if((a[0] < 0 && a[6] < 0 && a[12] < 0) || (a[0] >= limite[f] && a[6] >= limite[f] && a[12] >= limite[f])) break;
		}
		if(f < 3) faux[5] += k != 0;
		else if(k) {
			gardes[2]++;
			faux[5] += k != 3 || o[0].y > o[1].y || o[1].y > o[2].y || (o[0].c ^ o[1].c ^ o[2].c) != (v[0].c ^ v[1].c ^ v[2].c) || o[0].u + o[1].u + o[2].u != v[0].u + v[1].u + v[2].u;
		}
		if(i % 200 == 0) SDL_Delay(1);
	}
	sprintf(texte_, "Decoupe : %d lignes, %d images et %d triangles gardes sur 4000\n", gardes[0], gardes[1], gardes[2]);
	out(2, texte_);
	verifie("fgl_clip_line() : garder ou non", faux[0], 0);
	verifie("fgl_clip_line() : ou", faux[1], 0);
	verifie("fgl_clip_line_x(), _y(), _z()", faux[2], 0);
	verifie("fgl_clip_point()", faux[3], 0);
	verifie("fgl_clip_sprite()", faux[4], 0);
	verifie("fgl_clip_triangle()", faux[5], 0);
}

int main() {
	int i, j, n;
	fgl_fix16_t r, g, b;
	fgl_color_t c;

	angle("asin(0.5)", fgl_fix16_asin(0x8000), 0.523599);
	angle("acos(0.5)", fgl_fix16_acos(0x8000), 1.047198);
	angle("atan(1)", fgl_fix16_atan(0x10000), 0.785398);
	angle("atan2(1, -1)", fgl_fix16_atan2(0x10000, -0x10000), 2.356194);
	verifie("racine de 2", fgl_fix16_sqrt(0x20000), 92681);
	verifie("racine d'un nombre negatif", fgl_fix16_sqrt(-0x10000), 0);
	verifie("fgl_uint32_log2(1000)", fgl_uint32_log2(1000), 9);

	fgl_color_set_3f(0x8000, 0x4000, 0);
	fgl_color_get(&c);
	verifie("fgl_color_set_3f(0.5, 0.25, 0)", c, fgl_color_rgb(16, 16, 0));
	fgl_color_set_3f(0x18000, -1, 0x10000);
	fgl_color_get(&c);
	verifie("fgl_color_set_3f(1.5, -0.1, 1)", c, 0xF81F);
	fgl_color_set(0x001F);
	fgl_color_get_3f(&r, &g, &b);
	verifie("fgl_color_get_3f(), bleu", r + g * 2 + b, 0x10000);
	fgl_color_set(0x07E0);
	fgl_color_get_3f(&r, &g, &b);
	verifie("fgl_color_get_3f(), vert", r + g + b * 2, 0x10000);

	/* La profondeur reste testée si l'on demande seulement de ne plus l'écrire, ce que la bibliothèque ne sait pas faire */
	efface(320, 240, 0x8000);
	fgl_disable(FGL_TRANSFORM);
	verifie("fgl_enable(FGL_DEPTH_TEST)", fgl_enable(FGL_DEPTH_TEST), 1);
	verifie("fgl_disable(FGL_DEPTH_WRITE) : refuse", fgl_disable(FGL_DEPTH_WRITE), 0);
	{
		fgl_vertex_t a[2] = { sommet(P(10), P(10), 0, 0, 0), sommet(P(20), P(20), 0, 0, 0) };
		a[0].z = a[1].z = 0xC000;
		fgl_draw_array(FGL_SPRITES, a, 2);
		verifie("la profondeur reste testee", pixel(15, 15), FOND);
	}
	fgl_depth_buffer_set(NULL);
	verifie("fgl_enable(FGL_DEPTH_TEST) sans profondeur : refuse", fgl_enable(FGL_DEPTH_TEST), 0);
	fgl_clear(FGL_COLOR_BUFFER_BIT | FGL_DEPTH_BUFFER_BIT);
	verifie("fgl_clear() sans profondeur", pixel(0, 0) + pixel(319, 239), 0);
	fgl_enable(FGL_TRANSFORM);

	/* Matrices */
	{
		static fgl_fix16_t m[3][16], attendu[16];
		fgl_vertex_t v, o;
		fgl_matrix_mode_set(FGL_MATRIX_VIEWPORT);
		fgl_matrix_identity();
		fgl_viewport(P(10), P(20), P(200), P(100));
		fgl_matrix_get(m[0]);
		v = sommet(0, 0, 0, 0, 0);
		v.z = 0;
		o = fgl_transform_vertex(v, m[0]);
		verifie("fgl_viewport(10, 20, 200, 100) : le centre", (o.x >> 16) * 1000 + (o.y >> 16), 110 * 1000 + 70);

		n = 0;
		for(i = 0; i < 2000; i++) {
			int k;
			for(j = 0; j < 16; j++) {
				m[0][j] = (int)rnd() >> (12 + (rnd() & 7));
				m[1][j] = (int)rnd() >> (12 + (rnd() & 7));
			}
			fgl_matrix_multiply(m[2], m[0], m[1]);
			for(j = 0; j < 16; j++)
				for(k = attendu[j] = 0; k < 4; k++)
					attendu[j] += fgl_fix16_mul(m[0][(k << 2) + (j & 3)], m[1][(j & ~3) + k]);
			n += (memcmp(attendu, m[2], sizeof(attendu)) != 0);

			v = sommet((int)rnd() >> 10, (int)rnd() >> 10, rnd(), rnd() & 1023, rnd() & 1023);
			v.z = (int)rnd() >> 10;
			if(i < 100)
				m[2][12] = m[2][13] = m[2][14] = 0, m[2][15] = i - 50; /* diviseurs proches de zéro */
			o = fgl_transform_vertex(v, m[2]);
			for(j = 0; j < 4; j++)
				attendu[j] = fgl_fix16_mul(v.x, m[2][j * 4]) + fgl_fix16_mul(v.y, m[2][j * 4 + 1]) + fgl_fix16_mul(v.z, m[2][j * 4 + 2]) + m[2][j * 4 + 3];
			r = fgl_fix16_sdiv(fgl_fix16_one, attendu[3]);
			n += (o.x != fgl_fix16_mul(attendu[0], r) || o.y != fgl_fix16_mul(attendu[1], r) || o.z != fgl_fix16_mul(attendu[2], r) || o.u != v.u || o.v != v.v || o.c != v.c);
		}
		verifie("2000 matrices et sommets au hasard : differences", n, 0);

		fgl_matrix_transpose(m[1], m[0]);
		for(i = n = 0; i < 16; i++)
			n += m[1][i] != m[0][((i & 3) << 2) + (i >> 2)];
		fgl_matrix_transpose(m[1], m[1]);
		verifie("fgl_matrix_transpose()", n + (memcmp(m[0], m[1], sizeof(m[0])) != 0), 0);
		fgl_matrix_set(m[0]);
		fgl_matrix_get(m[2]);
		verifie("fgl_matrix_set()", memcmp(m[0], m[2], sizeof(m[0])), 0);
	}
	projection();
	couleurs();
	decoupe();
	return 0;
}
