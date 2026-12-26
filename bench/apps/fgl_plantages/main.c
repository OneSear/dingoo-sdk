/* 3D : deux dessins qui faisaient planter l'application. */
#include "fgl_essai.h"
#define ROUGE 0xF800

static int triangle_exact(int x, int y) { return (y >= 20 && y < 60 && x >= 11 && x < 61 ? ROUGE : -1); }

int main() {
	static u16 texels[16] = { 0 };
	static fgl_texture texture = { 4, 4, 0, texels, NULL };
	fgl_vertex_t a[6];
	int i, n;
	fgl_disable(FGL_TRANSFORM);
	efface(320, 240, 0xFFFF);

	/* Sprite de moins d'un pixel de haut : division par zéro */
	fgl_enable(FGL_TEXTURE_2D);
	fgl_texture_bind(&texture);
	a[0] = sommet(P(10), P(10), 0xFFFF, 0, 0);
	a[1] = sommet(P(50), P(10.25), 0xFFFF, 4, 4);
	fgl_draw_array(FGL_SPRITES, a, 2);
	for(i = n = 0; i < 320 * 240; i++)
		n += (zone_[GARDE + i] != FOND);
	verifie("sprite de moins d'un pixel de haut : rien a dessiner", n, 0);
	fgl_disable(FGL_TEXTURE_2D);

	/* Triangles d'une seule couleur, sans profondeur ni texture, dont un bord est sur une colonne impaire : accès non aligné */
	a[0] = sommet(P(11), P(20), ROUGE, 0, 0);
	a[1] = sommet(P(61), P(20), ROUGE, 0, 0);
	a[2] = sommet(P(11), P(60), ROUGE, 0, 0);
	a[3] = a[1];
	a[4] = sommet(P(61), P(60), ROUGE, 0, 0);
	a[5] = a[2];
	fgl_draw_array(FGL_TRIANGLES, a, 6);
	controle("rectangle fait de deux triangles, bord sur une colonne impaire", triangle_exact);
	return 0;
}
