/* 3D : calcul à virgule fixe, couleurs, réglages, et transformation des sommets (comparée au calcul fait pas à pas). */
#include "fgl_essai.h"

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
	return 0;
}
