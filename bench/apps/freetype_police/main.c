/* Une petite police TrueType, fabriquée en mémoire, dessinée à plusieurs tailles et de toutes les façons : les images doivent rester
 * celles de la version d'avant le retrait des parties inutiles de FreeType (polices PostScript, polices variables). */
#include "bench.h"
#include <ft2build.h>
#include <stdlib.h>
#include <string.h>
#include FT_FREETYPE_H
#include FT_MODULE_H
#include FT_MULTIPLE_MASTERS_H

static u8 font[4000], *w;
static void w16(int v) {
	*w++ = v >> 8;
	*w++ = v;
}
static void w32(u32 v) {
	w16(v >> 16);
	w16(v);
}
/* Un contour : points donnés par (x, y, sur la courbe ou non) */
typedef struct {
	short x, y, on;
} point_t;
static point_t points[40];
static int count, ends[4], contours;
static void add(int x, int y, int on) {
	points[count].x = x;
	points[count].y = y;
	points[count++].on = on;
}
static void end_contour(void) { ends[contours++] = count - 1; }
static void box(int x0, int y0, int x1, int y1, int reversed) {
	add(x0, y0, 1);
	reversed ? add(x1, y0, 1) : add(x0, y1, 1);
	add(x1, y1, 1);
	reversed ? add(x0, y1, 1) : add(x1, y0, 1);
	end_contour();
}
/* Ovale : huit arcs */
static void oval(int cx, int cy, int rx, int ry, int reversed) {
	static const short c[17] = { 1000, 1000, 707, 414, 0, -414, -707, -1000, -1000, -1000, -707, -414, 0, 414, 707, 1000, 1000 };
	int i, k;
	for(i = 0; i < 16; i++) {
		k = reversed ? 15 - i : i;
		add(cx + c[k] * rx / 1000, cy + c[(k + 12) % 16] * ry / 1000, k % 2 == 0);
	}
	end_contour();
}
static void write_glyph(void) {
	int i, x0 = 9999, y0 = 9999, x1 = -9999, y1 = -9999, last;
	for(i = 0; i < count; i++) {
		if(points[i].x < x0)
			x0 = points[i].x;
		if(points[i].x > x1)
			x1 = points[i].x;
		if(points[i].y < y0)
			y0 = points[i].y;
		if(points[i].y > y1)
			y1 = points[i].y;
	}
	w16(contours), w16(x0), w16(y0), w16(x1), w16(y1);
	for(i = 0; i < contours; i++)
		w16(ends[i]);
	w16(0);
	for(i = 0; i < count; i++)
		*w++ = points[i].on;
	for(i = last = 0; i < count; last = points[i++].x)
		w16(points[i].x - last);
	for(i = last = 0; i < count; last = points[i++].y)
		w16(points[i].y - last);
	if((w - font) & 1)
		*w++ = 0;
	count = contours = 0;
}
#define GLYPHS 7
static const u16 advances[GLYPHS] = { 600, 720, 780, 560, 900, 300, 560 };
static const char letters[] = " %CEHOQSTZceinorsxz";
static const u8 glyph_of[] = { 5, 4, 2, 1, 1, 2, 2, 2, 1, 1, 6, 6, 3, 3, 6, 3, 6, 3, 3 };

/* Range la table name, commencée à start, dans le répertoire */
static u8* directory;
static void table(const char* name, u8* start) {
	u32 size = w - start;
	u8* here;
	while((w - font) & 3)
		*w++ = 0;
	here = w;
	w = directory;
	memcpy(w, name, 4);
	w += 4;
	w32(0), w32(start - font), w32(size);
	directory = w;
	w = here;
}
static u32 make_font(int variable) {
	int tables = variable ? 11 : 9, n = strlen(letters), i;
	u32 offsets[GLYPHS + 1];
	u8* s;
	memset(font, 0, sizeof font);
	w = font;
	w32(0x10000), w16(tables), w16(128), w16(3), w16(tables * 16 - 128);
	directory = w;
	w += 16 * tables;
	/* Dans l'ordre alphabétique */
	s = w;
	w16(0), w16(1), w16(3), w16(1), w32(12);
	w16(4), w16(16 + 8 * (n + 1)), w16(0), w16(2 * (n + 1)), w16(32), w16(4), w16(2 * (n + 1) - 32);
	for(i = 0; i < n; i++)
		w16(letters[i]);
	w16(0xFFFF), w16(0);
	for(i = 0; i < n; i++)
		w16(letters[i]);
	w16(0xFFFF);
	for(i = 0; i < n; i++)
		w16(glyph_of[i] - letters[i]);
	w16(1);
	for(i = 0; i <= n; i++)
		w16(0);
	table("cmap", s);
	if(variable) {
		s = w;
		w32(0x10000), w16(16), w16(2), w16(1), w16(20), w16(1), w16(8);
		memcpy(w, "wght", 4);
		w += 4;
		w32(100 << 16), w32(400 << 16), w32(900 << 16), w16(0), w16(256);
		w16(257), w16(0), w32(700 << 16);
		table("fvar", s);
	}
	s = w;
	for(i = 0; i < GLYPHS; i++) {
		offsets[i] = w - s;
		switch(i) {
		case 0: box(50, 0, 550, 700, 0), box(110, 60, 490, 640, 1); break;
		case 1: box(80, 0, 170, 700, 0), box(550, 0, 640, 700, 0), box(170, 320, 550, 400, 0); break;
		case 2: oval(390, 350, 340, 365, 1), oval(390, 350, 245, 280, 0); break;
		case 3:
			add(70, 0, 1), add(70, 500, 1), add(155, 500, 1), add(155, 430, 1), add(215, 512, 0), add(320, 512, 1), add(490, 512, 0);
			add(490, 310, 1), add(490, 0, 1), add(400, 0, 1), add(400, 300, 1), add(400, 435, 0), add(300, 435, 1), add(160, 435, 0);
			add(160, 270, 1), add(160, 0, 1), end_contour();
			break;
		case 6: oval(280, 250, 235, 262, 1), oval(280, 250, 150, 190, 0); break;
		}
		if(count)
			write_glyph();
		if(i == 4) { /* Deux petits ovales et une barre : glyphe composé */
			w16(-1), w16(20), w16(-10), w16(880), w16(710);
			w16(0x2B), w16(2), w16(0), w16(360), w16(0x2000);
			w16(0x2B), w16(6), w16(480), w16(0), w16(0x2C00);
			w16(0x0B), w16(1), w16(300), w16(150), w16(0x1800);
		}
	}
	offsets[i] = w - s;
	table("glyf", s);
	if(variable) {
		s = w;
		w32(0x10000), w16(1), w16(0), w32(20 + 2 * (GLYPHS + 1)), w16(GLYPHS), w16(0), w32(20 + 2 * (GLYPHS + 1));
		for(i = 0; i <= GLYPHS; i++)
			w16(0);
		table("gvar", s);
	}
	s = w;
	w32(0x10000), w32(0x10000), w32(0), w32(0x5F0F3CF5), w16(0), w16(1000), w32(0), w32(0), w32(0), w32(0);
	w16(0), w16(-20), w16(900), w16(720), w16(0), w16(8), w16(2), w16(0), w16(0);
	table("head", s);
	s = w;
	w32(0x10000), w16(800), w16(-200), w16(100), w16(900), w16(0), w16(0), w16(900), w16(1), w16(0), w16(0);
	w16(0), w16(0), w16(0), w16(0), w16(0), w16(GLYPHS);
	table("hhea", s);
	s = w;
	for(i = 0; i < GLYPHS; i++)
		w16(advances[i]), w16(i == 5 ? 0 : 50);
	table("hmtx", s);
	s = w;
	for(i = 0; i <= GLYPHS; i++)
		w16(offsets[i] / 2);
	table("loca", s);
	s = w;
	w32(0x10000), w16(GLYPHS), w16(40), w16(4), w16(48), w16(4), w16(2), w16(0), w16(0), w16(0), w16(0), w16(0), w16(0), w16(3), w16(1);
	table("maxp", s);
	s = w;
	w16(0), w16(0), w16(6);
	table("name", s);
	return w - font;
}

static void result(const char* name, u32 got, u32 want, int hex) {
	out(2, name);
	if(got == want) {
		out(2, "  ok\n");
		return;
	}
	out(2, "  FAUX (obtenu "), hex ? outx(2, got) : outu(2, got, 0);
	out(2, ", attendu "), hex ? outx(2, want) : outu(2, want, 0), out(2, ")\n");
}
/* Somme de contrôle de toutes les lettres : contours, avances et images */
static u32 draw_all(FT_Face f, int flags, FT_Render_Mode mode, int* errors) {
	static const u8 sizes[4] = { 8, 13, 16, 29 };
	u32 h = 0, i, k, y;
	for(i = 0; i < 4; i++) {
		*errors += FT_Set_Pixel_Sizes(f, 0, sizes[i]) != 0;
		for(k = 0; k < sizeof glyph_of; k++) {
			FT_GlyphSlot s = f->glyph;
			if(FT_Load_Char(f, letters[k], flags)) {
				++*errors;
				continue;
			}
			h = h * 31 + crc(s->outline.points, s->outline.n_points * sizeof(FT_Vector)) + s->advance.x;
			if(FT_Render_Glyph(s, mode)) {
				++*errors;
				continue;
			}
			h = h * 31 + s->bitmap_left * 97 + s->bitmap_top;
			for(y = 0; y < s->bitmap.rows; y++)
				h = h * 31 + crc(s->bitmap.buffer + y * s->bitmap.pitch, mode == FT_RENDER_MODE_MONO ? (s->bitmap.width + 7) / 8 : s->bitmap.width);
		}
	}
	return h;
}

/* Les calculs de FreeType contre les mêmes sur 64 bits */
typedef unsigned long long u64;
static int number(void) {
	int v = rnd() >> 1;
	v >>= rnd() % 31;
	return rnd() & 1 ? -v : v;
}
static int quotient(u64 a, u32 b, int negative) {
	u64 q = (a + b / 2) / b;
	u32 r = q >> 32 ? 0x7FFFFFFF : q;
	return negative ? -r : r;
}
static u32 wrong_results(void) {
	u32 i, m, wrong = 0;
	for(i = 0; i < 3000; i++) {
		int a = number(), b = number(), c = number() | 1, d = c % 0x20000;
		u64 p = (u64)abs(a) * abs(b);
		m = (p + 0x8000) >> 16;
		wrong += FT_MulFix(a, b) != ((a ^ b) < 0 ? -m : m);
		wrong += FT_MulDiv(a, b, c) != (b == c ? a : quotient(p, abs(c), (a ^ b ^ c) < 0));
		wrong += FT_DivFix(a, d) != quotient((u64)abs(a) << 16, abs(d), (a ^ d) < 0);
	}
	return wrong;
}

int main(void) {
	static const struct {
		const char* name;
		int flags;
		FT_Render_Mode mode;
		u32 crc;
	} ways[6] = {
		{ "Dessin normal", FT_LOAD_DEFAULT, FT_RENDER_MODE_NORMAL, 0x5b4beee1 },
		{ "Dessin sans ajustement", FT_LOAD_NO_HINTING, FT_RENDER_MODE_NORMAL, 0x861af175 },
		{ "Dessin avec l'ajustement automatique", FT_LOAD_FORCE_AUTOHINT, FT_RENDER_MODE_NORMAL, 0x5b4beee1 },
		{ "Dessin avec l'ajustement leger", FT_LOAD_TARGET_LIGHT, FT_RENDER_MODE_LIGHT, 0xebef4abe },
		{ "Dessin en noir et blanc", FT_LOAD_TARGET_MONO, FT_RENDER_MODE_MONO, 0x5d5d5745 },
		{ "Dessin pour ecran LCD", FT_LOAD_TARGET_LCD, FT_RENDER_MODE_LCD, 0x6f64c819 },
	};
	static const char* const kept[6] = { "autofitter", "truetype", "psnames", "sfnt", "raster1", "smooth" };
	extern char _end[];
	FT_Library lib;
	FT_Face f;
	FT_MM_Var* mm;
	FT_Fixed bold = 0x10000;
	u32 size, i, k, t, errors = 0, memory = _end - (char*)0x80A00000;
	result("FT_MulFix(), FT_MulDiv() et FT_DivFix() : resultats faux", wrong_results(), 0, 0);
	COLDRUN(t, errors += FT_Init_FreeType(&lib) != 0);
	row("FreeType : FT_Init_FreeType()", t);
	for(k = 0; k < 2; k++) {
		size = make_font(k);
		COLDRUN(t, i = FT_New_Memory_Face(lib, font, size, 0, &f));
		if(i) {
			result(k ? "Ouverture d'une police variable" : "Ouverture d'une police", i, 0, 0);
			continue;
		}
		if(!k)
			row("FreeType : FT_New_Memory_Face()", t);
		out(2, k ? "Police variable (style par defaut)\n" : "Police simple\n");
		for(i = 0; i < 6; i++) {
			u32 h;
			COLDRUN(t, h = draw_all(f, ways[i].flags, ways[i].mode, &errors));
			result(ways[i].name, h, ways[i].crc, 1);
			if(!k) {
				char name[80] = "FreeType, 76 lettres : ";
				row(strcat(name, ways[i].name), t);
			}
		}
		result("Erreurs", errors, 0, 0);
		if(k)
			result("Le reglage des polices variables rend une erreur", FT_HAS_MULTIPLE_MASTERS(f) || !FT_Get_MM_Var(f, &mm) ||
			    !FT_Set_Var_Design_Coordinates(f, 1, &bold) || !FT_Set_Var_Blend_Coordinates(f, 1, &bold), 0, 0);
		FT_Done_Face(f);
	}
	for(i = k = 0; i < 6; i++)
		k += FT_Get_Module(lib, kept[i]) != NULL;
	result("Modules utiles", k, 6, 0);
	result("Modules des polices PostScript", (FT_Get_Module(lib, "psaux") != NULL) + (FT_Get_Module(lib, "pshinter") != NULL), 0, 0);
	/* Limite entre l'ancienne taille et la nouvelle */
	out(2, "Memoire du programme : ");
	if(!ALONE || memory <= 213000)
		out(2, "assez petite  ok\n");
	else
		out(2, "FAUX (obtenu "), outu(2, memory, 0), out(2, " octets, attendu 213000 au plus)\n");
	FT_Done_FreeType(lib);
	return 0;
}
