/* 3D : calcul à virgule fixe, couleurs, réglages, et transformation des sommets (comparée au calcul fait pas à pas). */
#include "fgl_essai.h"

static int ecart_max;
static void angle(const char* nom, fgl_fix16_t obtenu, double attendu) {
	int e = abs(obtenu - (int)(attendu * 65536.0));
	sprintf(texte_, "obtenu %d/65536, attendu %d/65536", (int)obtenu, (int)(attendu * 65536.0));
	dit(nom, e <= 676, texte_); /* 0,0103 radian, l'erreur annoncée */
	if(e > ecart_max)
		ecart_max = e;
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
	}
	return 0;
}
