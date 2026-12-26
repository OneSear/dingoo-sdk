/* Outils des essais de la bibliothèque 3D : une image et sa profondeur, entourées de zones où rien ne doit être écrit. */
#ifndef FGL_ESSAI_H
#define FGL_ESSAI_H
#include "bench.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fgl/fgl.h>

#define GARDE 4096
#define FOND 0x1111
#define P(n) ((fgl_fix16_t)((n) * 65536.0)) /* pixels, en virgule fixe */

static u16 zone_[GARDE + 320 * 240 + GARDE], prof_[GARDE + 320 * 240 + GARDE];
static fgl_texture ecran = { 320, 240, 0, zone_ + GARDE, NULL };
static char texte_[400];

/* Donne à l'image une taille, l'efface et en fait l'image où l'on dessine */
static inline void efface(int l, int h, int profondeur) {
	int i;
	for(i = 0; i < GARDE + 320 * 240 + GARDE; i++) {
		zone_[i] = FOND;
		prof_[i] = profondeur;
	}
	ecran.width = l;
	ecran.height = h;
	fgl_draw_buffer_set(&ecran);
	fgl_depth_buffer_set(prof_ + GARDE);
}

static inline fgl_vertex_t sommet(fgl_fix16_t x, fgl_fix16_t y, fgl_color_t c, int u, int v) {
	fgl_vertex_t r;
	memset(&r, 0, sizeof(r));
	r.x = x;
	r.y = y;
	r.z = 100;
	r.u = u;
	r.v = v;
	r.c = c;
	return r;
}

static inline int pixel(int x, int y) {
	return zone_[GARDE + y * ecran.width + x];
}

/* Nombre de pixels écrits hors de l'image ou de la profondeur */
static inline int dehors(int profondeur) {
	int i, n = 0, taille = ecran.width * ecran.height;
	for(i = 0; i < GARDE + 320 * 240 + GARDE; i++)
		if(i < GARDE || i >= GARDE + taille)
			n += (zone_[i] != FOND) + (prof_[i] != (u16)profondeur);
	return n;
}

static inline void dit(const char* nom, bool juste, const char* detail) {
	out(2, nom);
	if(juste)
		out(2, " : ok\n");
	else {
		out(2, " : FAUX (");
		out(2, detail);
		out(2, ")\n");
	}
}

static inline void verifie(const char* nom, int obtenu, int attendu) {
	sprintf(texte_, "obtenu %d, attendu %d", obtenu, attendu);
	dit(nom, obtenu == attendu, texte_);
}

/* Contrôle l'image entière : la fonction dit quels pixels doivent être dessinés, et de quelle couleur (-1 : aucune) */
static void controle(const char* nom, int (*attendu)(int x, int y)) {
	int x, y, manque = 0, trop = 0, couleur = 0, hors = dehors(0xFFFF);
	for(y = 0; y < ecran.height; y++)
		for(x = 0; x < ecran.width; x++) {
			int a = attendu(x, y), p = pixel(x, y);
			if(a < 0)
				trop += (p != FOND);
			else if(p == FOND)
				manque++;
			else
				couleur += (p != a);
		}
	sprintf(texte_, "%d pixels en moins, %d en trop, %d d'une autre couleur, %d hors de l'image", manque, trop, couleur, hors);
	dit(nom, !(manque | trop | couleur | hors), texte_);
}
#endif
