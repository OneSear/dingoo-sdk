/* 3D : 100 dessins au hasard de chaque sorte, dans l'image et bien au-delà. Rien ne doit être écrit hors de l'image, et le résultat
 * ne doit pas changer d'une version à l'autre. Donne aussi les durées. */
#include "fgl_essai.h"
#define N 100

static u16 texels[64 * 48];
static fgl_texture texture = { 64, 48, 0, texels, NULL };
static const char* const noms[6] = { "points", "lignes", "triangles d'une couleur", "triangles en degrade", "sprites", "bande de triangles" };
static const u8 sortes[6] = { FGL_POINTS, FGL_LINES, FGL_TRIANGLES, FGL_TRIANGLES, FGL_SPRITES, FGL_TRIANGLE_STRIP };
static const u8 combien[6] = { 1, 2, 3, 3, 2, 1 };

int main() {
	static fgl_vertex_t v[N * 3];
	int i, j, sorte, prof, tex, etendue, hors = 0;
	u32 c, somme, total;
	for(i = 0; i < 64 * 48; i++)
		texels[i] = rnd();
	fgl_texture_bind(&texture);
	fgl_disable(FGL_TRANSFORM);
	for(sorte = 0; sorte < 6; sorte++) {
		somme = total = 0;
		for(etendue = 0; etendue < 3; etendue++)
			for(prof = 0; prof < 2; prof++)
				for(tex = 0; tex < 2; tex++) {
					efface(200, 151, 0xFFFF);
					(prof ? fgl_enable : fgl_disable)(FGL_DEPTH_TEST);
					(tex ? fgl_enable : fgl_disable)(FGL_TEXTURE_2D);
					(etendue ? fgl_enable : fgl_disable)(FGL_CLIP);
					fgl_color_set(tex ? rnd() : 0xFFFF);
					for(i = 0; i < N * combien[sorte]; i++) {
						static const u8 decale[3] = { 8, 7, 0 }; /* 0 à 255 pixels, -256 à 255, -32768 à 32767 */
						v[i].x = (etendue ? (int)rnd() >> decale[etendue] : (int)(rnd() >> decale[0]));
						v[i].y = (etendue ? (int)rnd() >> decale[etendue] : (int)(rnd() >> decale[0]));
						v[i].z = (etendue == 2 ? (int)rnd() : (int)(rnd() & 0x1FFFF) - 0x4000);
						v[i].u = rnd() & 63;
						v[i].v = rnd() % 48;
						v[i].c = (sorte == 2 && i % 3 ? v[i - 1].c : (rnd() & 7) ? rnd() : 0xFFFF);
					}
					c = CYC();
					fgl_draw_array(sortes[sorte], v, N * combien[sorte]);
					total += CYC() - c;
					hors += dehors(0xFFFF);
					somme = somme * 31 + crc(zone_, sizeof(zone_));
					somme = somme * 31 + crc(prof_, sizeof(prof_));
				}
		out(2, noms[sorte]);
		out(2, " : ");
		outx(2, somme);
		out(2, "\n");
		sprintf(texte_, "fgl : %s", noms[sorte]);
		row(texte_, total);
	}
	verifie("pixels hors de l'image", hors, 0);
	(void)j;
	return 0;
}
