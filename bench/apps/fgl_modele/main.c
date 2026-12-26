/* 3D : modèles MD2 (dessin, animation, mémoire, fichiers absents, coupés ou abîmés), et modèle construit par l'application. */
#include "fgl_essai.h"

/* Le modèle : une grille de 9 x 9 points, dans 3 images d'animation, avec les textures dans un autre ordre que les points */
#define N 9
#define TRIANGLES ((N - 1) * (N - 1) * 2)
static struct {
	u32 entete[17];
	u16 st[N * N][2];
	u16 tri[TRIANGLES][6];
	struct { float ech[3], pos[3]; char nom[16]; u8 p[N * N][4]; } im[3];
} m;
static u16 image1[320 * 240];

static void prepare(void) {
	int i, j, k, t = 0;
	memset(&m, 0, sizeof(m));
	m.entete[0] = 'I' | 'D' << 8 | 'P' << 16 | '2' << 24;
	m.entete[1] = 8;
	m.entete[2] = m.entete[3] = 64;
	m.entete[4] = sizeof(m.im[0]);
	m.entete[6] = m.entete[7] = N * N;
	m.entete[8] = TRIANGLES;
	m.entete[10] = 3;
	m.entete[12] = (u8*)m.st - (u8*)&m;
	m.entete[13] = (u8*)m.tri - (u8*)&m;
	m.entete[14] = (u8*)m.im - (u8*)&m;
	m.entete[16] = sizeof(m);
	for(j = 0; j < N; j++)
		for(i = 0; i < N; i++) {
			k = j * N + i;
			m.st[N * N - 1 - k][0] = i * 63 / (N - 1);
			m.st[N * N - 1 - k][1] = j * 63 / (N - 1);
			for(t = 0; t < 3; t++) {
				m.im[t].p[k][0] = i * 28 + t * 9 + (j & 1) * 5;
				m.im[t].p[k][1] = j * 25 + t * (i & 3) * 4;
				m.im[t].p[k][2] = i * j + t;
			}
		}
	for(t = 0; t < 3; t++)
		for(i = 0; i < 3; i++) {
			m.im[t].ech[i] = 0.75f + t * 0.0625f;
			m.im[t].pos[i] = 10.0f + t * 3.5f;
		}
	for(j = t = 0; j < N - 1; j++)
		for(i = 0; i < N - 1; i++) {
			static const u8 coin[6] = { 0, 1, N, N, 1, N + 1 };
			for(k = 0; k < 6; k++) {
				m.tri[t + k / 3][k % 3] = j * N + i + coin[k];
				m.tri[t + k / 3][3 + k % 3] = N * N - 1 - (j * N + i + coin[k]);
			}
			t += 2;
		}
}
static fgl_model* charge(const char* nom, int taille) {
	FILE* f = fopen(nom, "wb");
	fwrite(&m, 1, taille, f);
	fclose(f);
	return fgl_model_load_md2(nom);
}
static void refuse(const char* nom, int taille) {
	fgl_model* o = charge("abime.md2", taille);
	verifie(nom, o == NULL, 1);
	fgl_model_delete(o);
}

int main() {
	static u16 texels[64 * 64];
	static fgl_texture texture = { 64, 64, 0, texels, NULL };
	static fgl_vertex_t v[2 * TRIANGLES * 3];
	fgl_model *o, a;
	int i, k, im;
	u32 c;
	for(i = 0; i < 64 * 64; i++)
		texels[i] = i * 13 + 1;
	efface(320, 240, 0xFFFF);
	fgl_enable(FGL_TEXTURE_2D);
	fgl_enable(FGL_DEPTH_TEST);
	fgl_texture_bind(&texture);

	/* Une projection simple : x et y en pixels, z divisé par 256 */
	fgl_matrix_mode_set(FGL_MATRIX_PROJECTION);
	fgl_scale(fgl_fix16_one, fgl_fix16_one, fgl_fix16_one >> 8);

	prepare();
	o = charge("grille.md2", sizeof(m));
	verifie("modele MD2 : charge", o != NULL && o->frame_count == 3 && o->vert_count == TRIANGLES * 3, 1);

	/* Le même, construit par l'application à partir des images 1 et 2 */
	a.frame_count = 2;
	a.vert_count = TRIANGLES * 3;
	a.vert_data = v;
	for(im = i = 0; im < 2; im++)
		for(k = 0; k < TRIANGLES * 3; k++, i++) {
			const u8* p = m.im[im + 1].p[m.tri[k / 3][k % 3]];
			const u16* st = m.st[m.tri[k / 3][3 + k % 3]];
			fgl_fix16_t ech = fgl_fix16_from_float(m.im[im + 1].ech[0]), pos = fgl_fix16_from_float(m.im[im + 1].pos[0]);
			v[i] = sommet(p[0] * ech + pos, p[1] * ech + pos, 0xFFFF, st[0], st[1]);
			v[i].z = p[2] * ech + pos;
		}
	efface(320, 240, 0xFFFF);
	fgl_model_draw(&a, 0x5000); /* entre la première et la deuxième */
	memcpy(image1, zone_ + GARDE, sizeof(image1));
	for(i = k = 0; i < 320 * 240; i++)
		k += (image1[i] != FOND);
	verifie("modele construit par l'application : dessine", k > 20000, 1);
	if(o) {
		efface(320, 240, 0xFFFF);
		COLDRUN(c, fgl_model_draw(o, 0x15000));
		verifie("modele MD2 : meme dessin, entre les images 1 et 2", memcmp(image1, zone_ + GARDE, sizeof(image1)), 0);
		row("fgl : modele de 128 triangles", c);
		efface(320, 240, 0xFFFF);
		fgl_model_draw(o, 0x15000 + (3 << 16) * 5);
		verifie("cinq tours d'animation plus loin", memcmp(image1, zone_ + GARDE, sizeof(image1)), 0);
	}
	fgl_model_delete(o);

	/* Fichiers abîmés. Avant : lecture n'importe où dans la mémoire, ou boucle sans fin */
	verifie("fichier absent : refuse", fgl_model_load_md2("absent.md2") == NULL, 1);
	refuse("fichier de 40 octets : refuse", 40);
	refuse("fichier coupe dans les triangles : refuse", (u8*)m.tri - (u8*)&m + 100);
	refuse("fichier coupe dans la derniere image : refuse", sizeof(m) - 10);
	m.tri[5][1] = N * N;
	refuse("triangle dont un point n'existe pas : refuse", sizeof(m));
	prepare();
	m.tri[5][4] = 0xFFFF;
	refuse("triangle dont une texture n'existe pas : refuse", sizeof(m));
	prepare();
	m.entete[6] = 0x40000001;
	refuse("un milliard de points : refuse", sizeof(m));
	prepare();
	m.entete[10] = 0;
	refuse("aucune image : refuse", sizeof(m));
	return 0;
}
