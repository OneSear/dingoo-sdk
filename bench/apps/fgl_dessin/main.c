/* 3D : triangles et sprites au bord de l'image, triangles très minces, image plus petite que l'écran. Chaque image est comparée,
 * pixel par pixel, à ce que donne un calcul simple et exact. */
#include "fgl_essai.h"
#define ROUGE 0xF800

/* Triangle dont les sommets sont rangés du plus haut au plus bas : les pixels entre ses deux bords, à chaque ligne */
static fgl_fix16_t tx[3], ty[3];
static int bord(int i, int j, int y) {
	int h = (ty[j] >> 16) - (ty[i] >> 16);
	return (int)((tx[i] + (long long)(tx[j] - tx[i]) * (y - (ty[i] >> 16)) / h) >> 16);
}
static int triangle_exact(int x, int y) {
	static int ligne = -1, gauche, droite;
	if(x == 0 || y != ligne) {
		ligne = y;
		gauche = droite = 0;
		if(y >= ty[0] >> 16 && y < ty[2] >> 16) {
			int a = bord(0, 2, y), b = (y < ty[1] >> 16 ? bord(0, 1, y) : bord(1, 2, y));
			gauche = (a < b ? a : b);
			droite = (a < b ? b : a);
		}
	}
	return (x >= gauche && x < droite ? ROUGE : -1);
}
static void triangle(const char* nom, double x0, double y0, double x1, double y1, double x2, double y2) {
	fgl_vertex_t a[3];
	efface(ecran.width, ecran.height, 0xFFFF);
	a[0] = sommet(tx[0] = P(x0), ty[0] = P(y0), ROUGE, 0, 0);
	a[1] = sommet(tx[1] = P(x1), ty[1] = P(y1), ROUGE, 0, 0);
	a[2] = sommet(tx[2] = P(x2), ty[2] = P(y2), ROUGE, 0, 0);
	fgl_draw_array(FGL_TRIANGLES, a, 3);
	controle(nom, triangle_exact);
}

/* Sprite aussi grand que sa texture : la couleur de chaque pixel dit d'où il vient */
static u16 texels[320 * 240];
static fgl_texture texture = { 64, 48, 0, texels, NULL };
static int sx, sy, retourne;
static int sprite_exact(int x, int y) {
	int u = x - sx, v = y - sy;
	if(u < 0 || u >= texture.width || v < 0 || v >= texture.height)
		return -1;
	return texels[v * texture.width + (retourne ? texture.width - 1 - u : u)];
}
static void sprite(const char* nom, int x, int y) {
	fgl_vertex_t a[2];
	int l = texture.width, h = texture.height;
	sx = x;
	sy = y;
	efface(ecran.width, ecran.height, 0xFFFF);
	a[0] = sommet(P(x), P(y), 0xFFFF, retourne ? l - 1 : 0, 0);
	a[1] = sommet(P(x + l), P(y + h), 0xFFFF, retourne ? -1 : l, h);
	fgl_draw_array(FGL_SPRITES, a, 2);
	controle(nom, sprite_exact);
}

int main() {
	fgl_vertex_t a[3];
	int i, x, y, n;
	for(i = 0; i < 320 * 240; i++)
		texels[i] = 0x2000 + i % 0xD000;
	fgl_disable(FGL_TRANSFORM);
	efface(320, 240, 0xFFFF);

	/* Le cas « sans profondeur, bord sur une colonne impaire » plantait : il a son propre essai, fgl_plantages. */
	fgl_enable(FGL_DEPTH_TEST);
	triangle("triangle dans l'image", 10, 20, 40.3, 20, 10, 60);
	triangle("triangle qui depasse a gauche d'un demi-pixel", -0.5, 20, 40.3, 20, -0.5, 60);
	triangle("triangle qui depasse a gauche, en haut de l'image", -20.5, 0, 40.3, 0, -20.5, 60);
	triangle("triangle qui depasse a droite", 300, 20, 340.3, 20, 300, 60);
	triangle("triangle qui depasse en haut et en bas", 100, -5, 100, 245, 140.3, 245);
	triangle("triangle tres mince", 0, 0, 10.3, 200, 0, 200);
	triangle("triangle plat en haut et tres penche", 100, 20, 102.3, 20, 160.7, 30);
	triangle("triangle bien plus grand que l'image", -1000, -1000, 2000, -1000, -1000, 2000);

	/* Sommets dans le désordre, sans le tri de FGL_CLIP */
	fgl_disable(FGL_CLIP);
	efface(320, 240, 0xFFFF);
	tx[0] = P(140.3); ty[0] = P(20); tx[1] = P(60); ty[1] = P(60); tx[2] = P(100.1); ty[2] = P(100);
	for(i = 0; i < 3; i++)
		a[i] = sommet(tx[2 - i], ty[2 - i], ROUGE, 0, 0);
	fgl_draw_array(FGL_TRIANGLES, a, 3);
	controle("triangle sans FGL_CLIP, sommets dans le desordre", triangle_exact);
	fgl_enable(FGL_CLIP);

	/* La profondeur déjà dessinée est 0x4000 : rien de ce triangle, qui est plus loin, ne doit se voir */
	efface(320, 240, 0x4000);
	for(i = 0; i < 3; i++) {
		a[i] = sommet(P(i == 1 ? 200 : 20), P(i == 2 ? 200 : 20), ROUGE, 0, 0);
		a[i].z = (i == 1 ? 0x18000 : 0x8000);
	}
	fgl_draw_array(FGL_TRIANGLES, a, 3);
	for(y = n = 0; y < 240; y++)
		for(x = 0; x < 320; x++)
			n += (pixel(x, y) != FOND);
	verifie("triangle cache par un autre, avec un sommet plus loin que tout", n, 0);

	/* Très grand triangle dont la couleur et la profondeur finissent à 0 : elles passaient au-dessous, donc au maximum */
	efface(320, 240, 0xFFFF);
	a[0] = sommet(P(100), P(-430), 0, 0, 0);
	a[1] = sommet(P(2100), P(-99), 0x0821, 0, 0);
	a[2] = sommet(P(100), P(200), 0, 0, 0);
	a[0].z = a[2].z = 0;
	a[1].z = 1;
	fgl_draw_array(FGL_TRIANGLES, a, 3);
	for(y = n = x = 0; y < 240; y++)
		for(i = 0; i < 320; i++)
			if(pixel(i, y) != FOND) {
				n += ((pixel(i, y) & 0xF7DE) != 0);
				x += (prof_[GARDE + y * 320 + i] > 1);
			}
	verifie("degrade qui finit au noir : pixels trop clairs", n, 0);
	verifie("profondeur qui finit a 0 : pixels trop loin", x, 0);

	/* Sprites */
	fgl_enable(FGL_TEXTURE_2D);
	fgl_texture_bind(&texture);
	sprite("sprite dans l'image", 100, 100);
	sprite("sprite qui depasse a gauche", -20, 100);
	sprite("sprite qui depasse a droite", 300, 100);
	sprite("sprite qui depasse en haut", 100, -20);
	sprite("sprite qui depasse en bas", 100, 220);
	retourne = 1;
	sprite("sprite retourne qui depasse a gauche", -20, 100);
	sprite("sprite retourne qui depasse a droite", 300, 100);
	retourne = 0;
	texture.width = 320;
	texture.height = 240;
	sprite("sprite de la taille de l'image", 0, 0);

	/* Image plus petite que l'écran */
	efface(64, 48, 0xFFFF);
	sprite("sprite plus grand que l'image, de 64x48", 0, 0);
	fgl_disable(FGL_TEXTURE_2D);
	triangle("triangle plus grand que l'image, de 64x48", -1000, -1000, 2000, -1000, -1000, 2000);
	return 0;
}
