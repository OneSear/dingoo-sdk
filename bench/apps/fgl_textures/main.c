/* 3D : texture retirée ou supprimée pendant qu'elle sert, textures réduites, fichiers TGA (entiers, coupés, carte pleine). */
#include "fgl_essai.h"

static void ecrit(const char* nom, const void* donnees, int taille) {
	FILE* f = fopen(nom, "wb");
	fwrite(donnees, 1, taille, f);
	fclose(f);
}

static int dessine(void) {
	fgl_vertex_t a[2];
	efface(320, 240, 0xFFFF);
	a[0] = sommet(P(100), P(100), 0xFFFF, 0, 0);
	a[1] = sommet(P(140), P(140), 0xFFFF, 40, 40);
	fgl_draw_array(FGL_SPRITES, a, 2);
	return pixel(139, 139);
}

int main() {
	fgl_texture *t, *l;
	int i, x, y, n;
	fgl_disable(FGL_TRANSFORM);
	efface(320, 240, 0xFFFF);

	/* Une image non carrée, 40 pixels de large, dont chaque pixel est différent */
	t = fgl_texture_create(41, 57);
	for(i = 0; i < 41 * 57; i++)
		t->data[i] = i * 27;
	verifie("fgl_texture_save_tga()", fgl_texture_save_tga("essai.tga", t), 1);
	l = fgl_texture_load_tga("essai.tga");
	verifie("fgl_texture_load_tga() : l'image relue est la meme", l && l->width == 41 && l->height == 57 && !memcmp(l->data, t->data, 41 * 57 * 2), 1);

	/* Le même fichier avec un texte d'identification, de bas en haut, puis coupé au milieu */
	{
		static u8 b[18 + 5 + 41 * 57 * 3];
		FILE* f = fopen("essai.tga", "rb");
		fread(b, 1, 18, f);
		fread(b + 23, 1, 41 * 57 * 3, f);
		fclose(f);
		b[0] = 5;
		b[17] = 0;
		ecrit("bas.tga", b, sizeof(b));
		ecrit("coupe.tga", b, 23 + 41 * 3 * 10);
		fgl_texture_delete(l);
		l = fgl_texture_load_tga("bas.tga");
		n = 0;
		if(l)
			for(y = 0; y < 57; y++)
				for(x = 0; x < 41; x++)
					n += (fgl_texture_texel(l, x, y) == fgl_texture_texel(t, x, 56 - y));
		verifie("TGA de bas en haut, avec un texte d'identification", n, 41 * 57);
		fgl_texture_delete(l);
		l = fgl_texture_load_tga("coupe.tga");
		n = 0;
		if(l)
			for(y = 0; y < 47; y++)
				for(x = 0; x < 41; x++)
					n += (fgl_texture_texel(l, x, y) == 0);
		verifie("TGA coupe : ce qui manque est noir", n, 41 * 47);
		fgl_texture_delete(l);
		ecrit("vide.tga", b, 7);
		verifie("TGA de 7 octets : refuse", fgl_texture_load_tga("vide.tga") == NULL, 1);
		verifie("TGA absent : refuse", fgl_texture_load_tga("absent.tga") == NULL, 1);
		verifie("texture de 4 Go : refusee", fgl_texture_create(65535, 32769) == NULL, 1);
	}

	/* Plus de place : le mini-firmware n'accepte pas plus de 1 Mo par fichier */
	l = fgl_texture_create(1024, 512);
	fgl_texture_clear(l);
	if(ALONE) /* sur la console, il reste de la place */
		verifie("fgl_texture_save_tga() quand la carte est pleine", fgl_texture_save_tga("grand.tga", l), 0);
	fgl_texture_delete(l);

	/* Textures réduites : 41x57, puis 20x28, 10x14, 5x7, 2x3, 1x1 */
	for(i = 0; i < 41 * 57; i++)
		t->data[i] = ((i % 41) & 2 ? 0xFFFF : 0x0000);
	verifie("fgl_texture_mipmap()", fgl_texture_mipmap(t), 1);
	{
		static const u8 taille[5][2] = { { 20, 28 }, { 10, 14 }, { 5, 7 }, { 2, 3 }, { 1, 1 } };
		n = 0;
		for(i = 0, l = (fgl_texture*)t->mipmap; l; l = (fgl_texture*)l->mipmap, i++)
			n += (i < 5 && l->width == taille[i][0] && l->height == taille[i][1]);
		verifie("tailles des textures reduites", n * 10 + i, 55);
		l = (fgl_texture*)t->mipmap;
		verifie("premiere texture reduite", fgl_texture_texel(l, 0, 0) == 0 && fgl_texture_texel(l, 1, 0) == 0xFFFF && fgl_texture_texel(l, 18, 27) == 0, 1);
		l = (fgl_texture*)l->mipmap;
		verifie("deuxieme texture reduite", l ? fgl_texture_texel(l, 3, 5) : -1, 0x8410);
	}

	/* Texture supprimée pendant qu'elle sert, puis absence de texture : on dessine sans texture, en blanc */
	fgl_enable(FGL_TEXTURE_2D);
	for(i = 0; i < 41 * 57; i++)
		t->data[i] = 0xF800;
	fgl_texture_bind(t);
	verifie("texture rouge", dessine(), 0xF800);
	fgl_texture_delete(t);
	verifie("texture supprimee pendant qu'elle sert", dessine(), 0xFFFF);
	fgl_texture_bind(NULL);
	verifie("fgl_texture_bind(NULL)", dessine(), 0xFFFF);
	return 0;
}
