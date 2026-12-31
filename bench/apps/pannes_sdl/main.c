/* Mémoire, sémaphore, tâche ou fichier refusé, un à la fois : écrans, surfaces, images et textes de SDL. */
#include "pannes.h"
#include <SDL/SDL.h>
#include <SDL/SDL_image.h>
#include <SDL/SDL_ttf.h>

static int un_ecran(int l, int h, int bits, u32 options) {
	SDL_Surface* s = SDL_SetVideoMode(l, h, bits, options);
	return s && !SDL_FillRect(s, NULL, 5) && !SDL_Flip(s);
}
static int ecrans(void) {
	int bon = !SDL_Init(SDL_INIT_VIDEO);
	if(bon) {
		bon = un_ecran(320, 240, 16, SDL_DOUBLEBUF) & un_ecran(320, 240, 32, 0) & un_ecran(256, 200, 8, SDL_HWPALETTE);
		bon &= !SDL_SetGamma(1.5f, 1.5f, 1.5f) & un_ecran(320, 240, 8, SDL_HWPALETTE);
	}
	SDL_Quit();
	return bon;
}

static int ouvre(void) {
	return !SDL_Init(SDL_INIT_VIDEO) && SDL_SetVideoMode(320, 240, 16, 0);
}
static SDL_Surface* carre(int bits) {
	SDL_Surface* s = SDL_CreateRGBSurface(SDL_SWSURFACE, 40, 30, bits, bits > 8 ? 0xFF0000 : 0, bits > 8 ? 0xFF00 : 0, bits > 8 ? 0xFF : 0, 0);
	SDL_Rect r = {5, 5, 20, 12};
	if(s)
		SDL_FillRect(s, &r, 7);
	return s;
}
static int surfaces(void) {
	SDL_Surface *a = NULL, *b = NULL, *c = NULL, *e = NULL;
	int bon = ouvre();
	if(bon) {
		SDL_Surface* ecran = SDL_GetVideoSurface();
		a = carre(8);
		b = carre(24);
		bon = a && b && !SDL_SetColorKey(a, SDL_SRCCOLORKEY | SDL_RLEACCEL, 0) && !SDL_SetAlpha(b, SDL_SRCALPHA | SDL_RLEACCEL, 100);
		if(a)
			bon &= !SDL_BlitSurface(a, NULL, ecran, NULL) && !SDL_BlitSurface(a, NULL, ecran, NULL) && (c = SDL_DisplayFormat(a));
		if(b)
			bon &= !SDL_BlitSurface(b, NULL, ecran, NULL) && (e = SDL_DisplayFormatAlpha(b));
		if(c)
			bon &= !SDL_LockSurface(c) && (SDL_UnlockSurface(c), 1);
	}
	SDL_FreeSurface(a);
	SDL_FreeSurface(b);
	SDL_FreeSurface(c);
	SDL_FreeSurface(e);
	SDL_Quit();
	return bon;
}
static int images(void) {
	static const char* const noms[] = {"petit.png", "sprite0.tga", "muet.bmp"};
	SDL_Surface *s = carre(24), *t;
	int i, bon = s && !SDL_SaveBMP(s, "muet.bmp");
	SDL_FreeSurface(s);
	for(i = 0; i < 3; i++) {
		t = IMG_Load(noms[i]);
		bon &= t && t->w;
		if(t)
			charge(t->pixels, t->h * t->pitch);
		if(t && t->format->palette)
			charge(t->format->palette->colors, t->format->palette->ncolors * sizeof(SDL_Color));
		SDL_FreeSurface(t);
	}
	remove("muet.bmp");
	return bon;
}
static int textes(void) {
	static const SDL_Color blanc = {255, 255, 255}, noir = {0, 0, 0};
	TTF_Font* f = NULL;
	SDL_Surface* s[4] = {NULL};
	int i, bon = !TTF_Init();
	if(bon) {
		bon = (f = TTF_OpenFont("Share-TechMono.ttf", 14)) != NULL;
		if(f) {
			s[0] = TTF_RenderText_Solid(f, "Jeu 1", blanc);
			s[1] = TTF_RenderText_Shaded(f, "Aide", blanc, noir);
			TTF_SetFontStyle(f, TTF_STYLE_BOLD | TTF_STYLE_UNDERLINE);
			s[2] = TTF_RenderUTF8_Blended(f, "Œuf", blanc);
			TTF_SetFontStyle(f, TTF_STYLE_ITALIC);
			s[3] = TTF_RenderText_Blended(f, "12", blanc);
			bon = s[0] && s[1] && s[2] && s[3];
			TTF_CloseFont(f);
		}
		TTF_Quit();
	}
	for(i = 0; i < 4; i++) {
		if(s[i])
			charge(s[i]->pixels, s[i]->h * s[i]->pitch);
		SDL_FreeSurface(s[i]);
	}
	return bon;
}

int main(int argc, char** argv) {
	pannes("ecrans", ecrans, 1);
	pannes("surfaces", surfaces, 1);
	pannes("images", images, 1);
	pannes_sans = 2; /* FreeType dessine un peu autrement les lettres quand une table facultative ou la mémoire lui manque */
	pannes("textes", textes, 3);
	return 0;
}
