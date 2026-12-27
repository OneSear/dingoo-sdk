/* SDL_ttf avec la police Share-TechMono.ttf : soulignement des petits caractères dans l'image, mêmes images qu'avant (avec ou sans
 * crénage), aucune écriture avant l'image, et caractères gardés en mémoire (la police n'est relue ni après TTF_SetFontStyle(), ni pour
 * les caractères après 255 comme « œ » ou « € »). Puis les mesures de la police et des textes, comparées aux images. */
#include "bench.h"
#include <SDL.h>
#include <SDL_ttf.h>
#include <stdio.h>
#include <string.h>

#define LINES 10
static const char* const menu[LINES] = {"Nouvelle partie", "Continuer", "Options graphiques", "Volume de la musique", "Volume des effets",
	"Configurer les touches", "Meilleurs scores", "Credits et remerciements", "Aide du jeu (page 1/3)", "Quitter le jeu"};
static const char* const late[LINES] = {"Œuvre n° 1 – 5 €…", "L’œuf", "« L’œil »", "“Œdipe” – 10 €", "Cœur…", "€ € €", "Šœ ‰ ™", "Ÿ † Ž",
	"L’essai…", "Fin – œ"};
static const SDL_Color fg = {255, 200, 100}, bg = {0, 0, 60};

/* Fichier de la police : lectures comptées */
static SDL_RWops* font_file;
static int reads;
static int SDLCALL f_seek(SDL_RWops* rw, int offset, int whence) { return SDL_RWseek(font_file, offset, whence); }
static int SDLCALL f_read(SDL_RWops* rw, void* p, int length, int n) {
	reads++;
	return SDL_RWread(font_file, p, length, n);
}
static int SDLCALL f_close(SDL_RWops* rw) {
	SDL_FreeRW(rw);
	return SDL_RWclose(font_file);
}
static TTF_Font* open_font(int points) {
	SDL_RWops* rw = SDL_AllocRW();
	font_file = SDL_RWFromFile("Share-TechMono.ttf", "rb");
	rw->seek = f_seek;
	rw->read = f_read;
	rw->write = NULL;
	rw->close = f_close;
	return TTF_OpenFontRW(rw, 1, points);
}

/* La même police avec un crénage : une paire de glyphes sur sept, dans une table « kern » ajoutée à la fin. Elle remplace la table
 * « GPOS », que FreeType ne lit pas. Les écarts vont de -unit à 3 unit. ascender est la hauteur d'une ligne au-dessus de sa base (885
 * dans le fichier). */
static u8 kerned[70000], *w;
static void w16(int v) {
	*w++ = v >> 8;
	*w++ = v;
}
static TTF_Font* open_kerned_font(int points, int unit, int ascender) {
	SDL_RWops* rw = SDL_RWFromFile("Share-TechMono.ttf", "rb");
	int size = SDL_RWread(rw, kerned, 1, 60000), pairs = 0, i, j;
	u8* pair;
	SDL_RWclose(rw);
	pair = w = kerned + size + 18;
	for(i = 0; i < 98; i++)
		for(j = i % 7; j < 98; j += 7, pairs++)
			w16(i), w16(j), w16((i * 37 + j) % 5 * unit - unit);
	size = w - kerned;
	w = pair - 18;
	w16(0), w16(1), w16(0), w16(14 + 6 * pairs), w16(1), w16(pairs), w16(6 << 10), w16(10), w16(6 * pairs - (6 << 10));
	for(w = kerned + 12; memcmp(w, "GPOS", 4); w += 16)
		;
	memcpy(w, "kern", 4);
	w += 8;
	w16((pair - 18 - kerned) >> 16), w16(pair - 18 - kerned), w16(0), w16(18 + 6 * pairs);
	for(w = kerned + 12; memcmp(w, "hhea", 4); w += 16)
		;
	w = kerned + (w[9] << 16 | w[10] << 8 | w[11]) + 4;
	w16(ascender);
	return TTF_OpenFontRW(SDL_RWFromConstMem(kerned, size), 1, points);
}

static void check(const char* what, int got, int min, int max) {
	char t[200];
	if(got >= min && got <= max)
		sprintf(t, "%s : ok\n", what);
	else if(min == max)
		sprintf(t, "%s : FAUX (obtenu %d, attendu %d)\n", what, got, min);
	else
		sprintf(t, "%s : FAUX (obtenu %d, attendu %d a %d)\n", what, got, min, max);
	out(2, t);
}

static void check_sum(const char* what, u32 got, u32 expected) {
	char t[200];
	if(got == expected)
		sprintf(t, "%s : ok\n", what);
	else
		sprintf(t, "%s : FAUX (obtenu %08x, attendu %08x)\n", what, got, expected);
	out(2, t);
}

static SDL_Surface* render(TTF_Font* font, int mode, const char* s) {
	return mode == 0 ? TTF_RenderUTF8_Solid(font, s, fg) : mode == 1 ? TTF_RenderUTF8_Shaded(font, s, fg, bg) : TTF_RenderUTF8_Blended(font, s, fg);
}

/* Dix lignes : somme de contrôle des images, et durée */
static u32 cycles;
static u32 ten_lines(TTF_Font* font, int mode, const char* const* s, int set_style) {
	u32 sum = 0, t;
	int i, y;
	for(cycles = i = 0; i < LINES; i++) {
		SDL_Surface* image;
		t = CYC();
		if(set_style)
			TTF_SetFontStyle(font, i == 3 ? TTF_STYLE_UNDERLINE : TTF_STYLE_NORMAL);
		image = render(font, mode, s[i]);
		cycles += CYC() - t;
		for(y = 0; image && y < image->h; y++)
			sum = (sum ^ crc((u8*)image->pixels + y * image->pitch, image->w * image->format->BytesPerPixel)) * 16777619u;
		SDL_FreeSurface(image);
	}
	SDL_Delay(10);
	return sum;
}

/* Une ligne de l'image est entièrement de la couleur du texte */
static int underlined(const SDL_Surface* s, int mode) {
	static const u32 color[3] = {1, 255, 0xffffc864}; /* numéro de couleur, ou couleur */
	int x, y, n;
	for(y = 0; y < s->h; y++) {
		const u8* p = (const u8*)s->pixels + y * s->pitch;
		for(x = n = 0; x < s->w; x++)
			n += (mode == 2 ? ((const u32*)p)[x] : p[x]) == color[mode];
		if(n == s->w)
			return 1;
	}
	return 0;
}

/* Mesures de la police, d'une lettre et d'un texte. La police est à chasse fixe : toutes les lettres avancent de la même largeur. */
static void sizes(TTF_Font* font) {
	static const Uint16 unicode[] = {0xFEFF, 'A', 0xE9, 0x20AC, 0}, swapped[] = {0xFFFE, 'A' << 8, 0xE900, 0xAC20, 0};
	int minx, maxx, miny, maxy, advance, other, w, h, k;
	SDL_Surface *a, *b;
	check("TTF_WasInit()", TTF_WasInit(), 1, 1);
	check("TTF_FontHeight(), TTF_FontAscent(), TTF_FontDescent()", TTF_FontHeight(font) - TTF_FontAscent(font) + TTF_FontDescent(font), 0, 1);
	check("TTF_FontLineSkip()", TTF_FontLineSkip(font) - TTF_FontHeight(font), 0, 4);
	check("TTF_FontFaces()", TTF_FontFaces(font), 1, 1);
	check("TTF_FontFaceIsFixedWidth()", TTF_FontFaceIsFixedWidth(font) != 0, 1, 1);
	out(2, "TTF_FontFaceFamilyName(), TTF_FontFaceStyleName() : "), out(2, TTF_FontFaceFamilyName(font)), out(2, ", "), out(2, TTF_FontFaceStyleName(font)), out(2, "\n");
	check("TTF_GlyphMetrics('A')", TTF_GlyphMetrics(font, 'A', &minx, &maxx, &miny, &maxy, &advance), 0, 0);
	TTF_GlyphMetrics(font, '.', NULL, NULL, NULL, NULL, &other);
	check("  meme avance que le point", other, advance, advance);
	a = TTF_RenderGlyph_Solid(font, 'A', fg);
	check("  largeur de l'image", a->w, maxx - minx, maxx - minx);
	SDL_FreeSurface(a);
	check("  dans la hauteur de la ligne", miny >= TTF_FontDescent(font) && maxy <= TTF_FontAscent(font) && maxy > miny, 1, 1);
	check("TTF_SizeText(\"\")", TTF_SizeText(font, "", &w, &h) * 1000 + w, 0, 0);
	TTF_SizeText(font, "abc", &w, &h);
	check("TTF_SizeText(\"abc\")", w * 1000 + h, 3 * advance * 1000 + TTF_FontHeight(font), 3 * advance * 1000 + TTF_FontHeight(font));
	TTF_SizeUTF8(font, "a\xC3\xA9\xE2\x82\xAC", &w, NULL);
	check("TTF_SizeUTF8(), 3 lettres de 1, 2 et 3 octets", w, 3 * advance, 3 * advance + 2);
	TTF_SizeUNICODE(font, unicode, &w, NULL);
	TTF_SizeUNICODE(font, swapped, &h, NULL);
	check("TTF_SizeUNICODE(), dans les deux ordres", w == h && w >= 3 * advance, 1, 1);
	for(k = 0; k < 3; k++) {
		a = k == 0 ? TTF_RenderText_Solid(font, "\xE9t\xE9", fg) : k == 1 ? TTF_RenderText_Shaded(font, "\xE9t\xE9", fg, bg) : TTF_RenderText_Blended(font, "\xE9t\xE9", fg);
		b = render(font, k, "\xC3\xA9t\xC3\xA9");
		check("texte Latin-1 et le meme en UTF-8 : images egales", a->w == b->w && a->h == b->h && !memcmp(a->pixels, b->pixels, a->pitch * a->h), 1, 1);
		SDL_FreeSurface(a);
		SDL_FreeSurface(b);
	}
	TTF_SetFontStyle(font, TTF_STYLE_BOLD | TTF_STYLE_UNDERLINE);
	check("TTF_GetFontStyle()", TTF_GetFontStyle(font), TTF_STYLE_BOLD | TTF_STYLE_UNDERLINE, TTF_STYLE_BOLD | TTF_STYLE_UNDERLINE);
	TTF_GlyphMetrics(font, 'A', NULL, NULL, NULL, NULL, &other);
	check("  lettre grasse : avance", other > advance, 1, 1);
	TTF_SetFontStyle(font, TTF_STYLE_NORMAL);
	/* Un caractère coupé à la fin : ni lui, ni ce qui suit le texte en mémoire */
	TTF_SizeUTF8(font, "abc\xE2\0\xAC\x80\x80", &w, NULL);
	check("TTF_SizeUTF8(), dernier caractere coupe apres 1 octet", w, 3 * advance, 3 * advance);
	TTF_SizeUTF8(font, "abc\xE2\x82\0\xAC\x80\x80", &w, NULL);
	check("  apres 2 octets", w, 3 * advance, 3 * advance);
	check("TTF_OpenFont(), fichier absent", TTF_OpenFont("absent.ttf", 12) == NULL, 1, 1);
	check("TTF_OpenFontIndex(), police 5", TTF_OpenFontIndex("Share-TechMono.ttf", 12, 5) == NULL, 1, 1);
}

int main(int argc, char** argv) {
	static const char* const modes[3] = {"Solid", "Shaded", "Blended"};
	static const int styles[4] = {TTF_STYLE_NORMAL, TTF_STYLE_BOLD, TTF_STYLE_ITALIC, TTF_STYLE_UNDERLINE};
	/* Sommes obtenues avant l'ajout du cache */
	static const u32 expected[3] = {0x73057008, 0xac0ab02e, 0xa5c762d0};
	char t[100];
	TTF_Font* font;
	int i, j, k, n;
	u32 sum;

	SDL_Init(SDL_INIT_VIDEO);
	TTF_Init();

	/* Mêmes images */
	for(k = 0; k < 3; k++) {
		sum = 0;
		for(i = 0; i < 4; i++) {
			font = open_font(16);
			TTF_SetFontStyle(font, styles[i]);
			for(j = 0; j < 2; j++) {
				sum = sum * 31 + ten_lines(font, k, menu, 0);
				sum = sum * 31 + ten_lines(font, k, late, 0);
			}
			TTF_CloseFont(font);
		}
		sprintf(t, "TTF_RenderUTF8_%s(), quatre styles : images", modes[k]);
		check_sum(t, sum, expected[k]);
	}

	/* Un texte en UTF-8 ne dépend pas de l'ordre des octets choisi pour les textes en UNICODE */
	font = open_font(16);
	for(k = n = 0; k < 3; k++) {
		sum = ten_lines(font, k, menu, 0);
		TTF_ByteSwappedUNICODE(1);
		n += ten_lines(font, k, menu, 0) == sum;
		TTF_ByteSwappedUNICODE(0);
	}
	check("trois modes avec et sans TTF_ByteSwappedUNICODE(1) : images egales", n, 3, 3);
	TTF_CloseFont(font);

	/* Lectures de la police */
	font = open_font(16);
	reads = 0;
	ten_lines(font, 0, menu, 0);
	check("dix lignes, premier affichage : lectures de la police", reads, 1, 250);
	row("dix lignes, premier affichage", cycles);
	reads = 0;
	ten_lines(font, 0, menu, 0);
	check("dix lignes, affichage suivant : lectures", reads, 0, 0);
	row("dix lignes, affichage suivant", cycles);
	ten_lines(font, 0, menu, 1);
	check("dix lignes avec TTF_SetFontStyle() : lectures", reads, 0, 0);
	row("dix lignes avec TTF_SetFontStyle()", cycles);
	ten_lines(font, 0, late, 0);
	reads = 0;
	ten_lines(font, 0, late, 0);
	check("dix lignes avec des caracteres apres 255 : lectures", reads, 0, 0);
	row("dix lignes avec des caracteres apres 255", cycles);
	TTF_CloseFont(font);

	/* Crénage : le cache de SDL_ttf est plus petit que le nombre de paires de ces textes */
	font = open_kerned_font(16, 100, 885);
	for(k = sum = 0; k < 9; k++)
		sum = sum * 31 + ten_lines(font, k % 3, k / 3 % 2 ? late : menu, 0);
	check_sum("trois modes avec un crenage : images", sum, 0x4f3c4c65);
	row("dix lignes avec un crenage, affichage suivant", cycles);
	TTF_CloseFont(font);

	/* Crénage qui place des lettres à gauche de l'image, dès sa première ligne : les octets qui la précèdent restent à zéro. Les
	 * images font plus de 252 octets : malloc() les demande au firmware, qui met des zéros avant. */
	font = open_kerned_font(32, 1000, 400);
	for(k = n = 0; k < 3; k++)
		for(i = 'A'; i <= 'Z'; i++)
			for(j = 'A'; j <= 'Z'; j++) {
				char pair[3] = {i, j, 0};
				SDL_Surface* image = render(font, k, pair);
				const u32* before = (u32*)image->pixels - 6;
				n += (before[0] | before[1] | before[2] | before[3] | before[4] | before[5]) != 0;
				SDL_FreeSurface(image);
			}
	check("lettres placees avant l'image : ecritures avant elle", n, 0, 0);
	TTF_CloseFont(font);

	/* Une ligne de 20 lettres déjà vues : limites entre l'ancienne durée et la nouvelle */
	font = open_font(16);
	for(k = 0; k < 3; k++) {
		static const u32 limits[3] = {48000, 55000, 111000};
		WARMRUN(cycles, render(font, k, "Meilleurs scores : 5"));
		sprintf(t, "une ligne de 20 lettres, %s", modes[k]);
		row(t, cycles);
		strcat(t, " : assez rapide");
		check(t, cycles, 1, limits[k]);
	}
	TTF_CloseFont(font);

	/* Soulignement des caractères bas : l'image n'a qu'une ou deux lignes */
	for(k = 0; k < 3; k++) {
		for(i = 8, n = 0; i <= 13; i++) {
			font = open_font(i);
			TTF_SetFontStyle(font, TTF_STYLE_UNDERLINE);
			for(j = 0; j < 4; j++) {
				SDL_Surface* s = k == 0 ? TTF_RenderGlyph_Solid(font, "-._a"[j], fg) :
				                 k == 1 ? TTF_RenderGlyph_Shaded(font, "-._a"[j], fg, bg) :
				                          TTF_RenderGlyph_Blended(font, "-._a"[j], fg);
				if(!underlined(s, k))
					n++;
				SDL_FreeSurface(s);
			}
			TTF_CloseFont(font);
		}
		sprintf(t, "TTF_RenderGlyph_%s() souligne, tailles 8 a 13 : images sans soulignement", modes[k]);
		check(t, n, 0, 0);
	}
	font = open_font(14);
	sizes(font);
	TTF_CloseFont(font);
	TTF_Quit();
	check("TTF_WasInit() apres TTF_Quit()", TTF_WasInit(), 0, 0);
	SDL_Quit();
	return 0;
}
