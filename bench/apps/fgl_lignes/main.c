/* 3D : lignes, lignes brisées, contours et points : pixels exacts, couleur, profondeur, et découpe de ce qui sort de l'image. */
#include "fgl_essai.h"
#define ROUGE 0xF800

/* Ligne exacte : un pixel par colonne, ou par ligne de l'image si elle est plus haute que large */
static int lx0, ly0, lx1, ly1;
static int bas(int a, int b) { return (a >= 0 ? a / b : -((b - 1 - a) / b)); }
static int ligne_exacte(int x, int y) {
	int l = abs(lx1 - lx0), h = abs(ly1 - ly0);
	if(l == 0 && h == 0)
		return (x == lx0 && y == ly0 ? ROUGE : -1);
	if(h > l) {
		if(y < (ly0 < ly1 ? ly0 : ly1) || y > (ly0 < ly1 ? ly1 : ly0))
			return -1;
		return (x == bas(lx0 * h + (lx1 - lx0) * abs(y - ly0), h) ? ROUGE : -1);
	}
	if(x < (lx0 < lx1 ? lx0 : lx1) || x > (lx0 < lx1 ? lx1 : lx0))
		return -1;
	return (y == bas(ly0 * l + (ly1 - ly0) * abs(x - lx0), l) ? ROUGE : -1);
}
static void ligne(const char* nom, int x0, int y0, int x1, int y1) {
	fgl_vertex_t a[2];
	lx0 = x0; ly0 = y0; lx1 = x1; ly1 = y1;
	efface(ecran.width, ecran.height, 0xFFFF);
	a[0] = sommet(P(x0), P(y0), ROUGE, 0, 0);
	a[1] = sommet(P(x1), P(y1), ROUGE, 0, 0);
	fgl_draw_array(FGL_LINES, a, 2);
	controle(nom, ligne_exacte);
}
static int compte(void) {
	int x, y, n = 0;
	for(y = 0; y < ecran.height; y++)
		for(x = 0; x < ecran.width; x++)
			n += (pixel(x, y) != FOND);
	return n;
}

int main() {
	fgl_vertex_t a[4];
	int i;
	fgl_disable(FGL_TRANSFORM);
	efface(320, 240, 0xFFFF);
	ligne("ligne horizontale", 10, 20, 40, 20);
	ligne("ligne verticale", 10, 20, 10, 60);
	ligne("ligne peu penchee", 10, 20, 41, 27);
	ligne("ligne tres penchee", 10, 20, 17, 61);
	ligne("la meme, a l'envers", 17, 61, 10, 20);
	ligne("ligne qui descend vers la gauche", 41, 20, 10, 27);
	ligne("ligne d'un seul pixel", 10, 10, 10, 10);

	/* Lignes brisées : 4 sommets */
	a[0] = sommet(P(10), P(10), ROUGE, 0, 0);
	a[1] = sommet(P(50), P(10), ROUGE, 0, 0);
	a[2] = sommet(P(50), P(50), ROUGE, 0, 0);
	a[3] = sommet(P(10), P(90), ROUGE, 0, 0);
	efface(320, 240, 0xFFFF);
	fgl_draw_array(FGL_LINE_STRIP, a, 4);
	verifie("ligne brisee : nombre de pixels", compte(), 41 + 40 + 40);
	verifie("ligne brisee : dernier segment", pixel(30, 70), ROUGE);
	efface(320, 240, 0xFFFF);
	fgl_draw_array(FGL_LINE_LOOP, a, 4);
	verifie("contour : nombre de pixels", compte(), 41 + 40 + 40 + 79);

	/* Points */
	efface(320, 240, 0xFFFF);
	fgl_draw_array(FGL_POINTS, a, 4);
	verifie("points : nombre de pixels", compte(), 4);
	verifie("points : leur place", (pixel(10, 10) == ROUGE) + (pixel(50, 10) == ROUGE) + (pixel(50, 50) == ROUGE) + (pixel(10, 90) == ROUGE), 4);

	/* Couleur : celle des sommets, multipliée par la couleur courante */
	efface(320, 240, 0xFFFF);
	a[1] = sommet(P(72), P(10), 0x001F, 0, 0);
	fgl_draw_array(FGL_LINES, a, 2);
	verifie("degrade du rouge au bleu : debut", pixel(10, 10), 0xF800);
	verifie("degrade du rouge au bleu : milieu", pixel(40, 10), (16 << 11) | 15);
	verifie("degrade du rouge au bleu : fin", pixel(72, 10), 0x001F);
	a[0].c = a[1].c = 0xFFFF;
	fgl_color_set(0x07E0);
	fgl_draw_array(FGL_LINES, a, 2);
	verifie("sommets blancs, couleur courante verte", pixel(30, 10), 0x07E0);
	fgl_color_set(FGL_COLOR_WHITE);

	/* Profondeur : la moitié de la ligne est derrière ce qui est déjà dessiné */
	fgl_enable(FGL_DEPTH_TEST);
	efface(320, 240, 0x8000);
	a[0].z = 0;
	a[1].z = 0xFFFF;
	fgl_draw_array(FGL_LINES, a, 2);
	verifie("ligne a moitie cachee", compte(), 32);
	fgl_disable(FGL_DEPTH_TEST);

	/* Lignes et points qui sortent de l'image : avant, la console se figeait */
	ligne("ligne qui sort a gauche", -8, 20, 30, 20);
	ligne("ligne qui sort a droite", 300, 20, 340, 20);
	ligne("ligne qui sort en haut", 10, -8, 10, 20);
	ligne("ligne qui sort en bas", 10, 230, 10, 248);
	ligne("ligne a gauche de l'image", -4, 30, -2, 60);
	ligne("diagonale bien plus longue que l'image", -1000, -1000, 2000, 2000);
	a[0] = sommet(P(-1), P(10), ROUGE, 0, 0);
	a[1] = sommet(P(320), P(10), ROUGE, 0, 0);
	a[2] = sommet(P(10), P(-1), ROUGE, 0, 0);
	a[3] = sommet(P(10), P(240), ROUGE, 0, 0);
	efface(320, 240, 0xFFFF);
	fgl_draw_array(FGL_POINTS, a, 4);
	verifie("points hors de l'image", compte() + dehors(0xFFFF), 0);

	/* 500 lignes au hasard, qui commencent et finissent n'importe où */
	efface(320, 240, 0xFFFF);
	for(i = 0; i < 500; i++) {
		a[0] = sommet((int)rnd() >> 5, (int)rnd() >> 5, rnd(), 0, 0);
		a[1] = sommet((int)rnd() >> 5, (int)rnd() >> 5, rnd(), 0, 0);
		a[0].z = rnd() & 0x1FFFF;
		a[1].z = rnd() & 0x1FFFF;
		fgl_draw_array(FGL_LINES, a, 2);
	}
	verifie("500 lignes au hasard : pixels hors de l'image", dehors(0xFFFF), 0);
	return 0;
}
