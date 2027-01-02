/* Texte avec les polices de la console (sml/sysfont.h). Celles du petit firmware sont inventées, et calculées par src/polices.h :
 * l'essai connaît donc chaque point. Des textes au hasard, dans chaque page et chaque taille, sont comparés point par point à un
 * modèle écrit autrement, aux quatre bords de l'image et avec des codes qui n'existent pas. Puis les caractères gardés en mémoire,
 * la page choisie d'après la langue, les polices absentes, abîmées ou rangées ailleurs, une autre tâche, et la durée d'une lettre.
 * L'application est liée avec APP_LD_sml_police, qui fait passer les lectures par les fonctions __wrap_ ci-dessous. */
#include "memoire.h"
#include "polices.h"
#include <stdlib.h>
#include <string.h>
#include <dingoo/entry.h>
#include <dingoo/fsys.h>
#include <dingoo/ucos2.h>
#include <sml/graphics.h>
#include <sml/sysfont.h>
#include <SDL.h>
#define W     128 /* l'image, avec ce qui l'entoure */
#define H     96
#define LEFT  24 /* l'image où dessiner, plus petite */
#define TOP   20
#define IW    80
#define IH    56
#define COLOR 0x1234
static u16 got[W * H], want[W * H];
static const int pages[] = {1250, 1251, 1252, 1253, 1254, 1256, 932, 936, 949, 950};
#define PAGES (sizeof pages / sizeof *pages)
static int wrong;

static void result(const char* what, int good) {
	wrong += !good;
	out(2, what);
	out(2, good ? " : ok\n" : " : FAUX\n");
}

/* ---- Lecteurs et lectures ---- */
static enum { NORMAL, ON_CARD, NOWHERE, NO_ASCII, NO_PAGE, NO_MEMORY, BAD_HEADER, CUT, WIDE } fonts;
static int opens, reads, page_word;
extern FSYS_FILE* __real_fsys_fopen(const char* name, const char* mode);
FSYS_FILE* __wrap_fsys_fopen(const char* name, const char* mode) {
	char other[64];
	int ascii = strstr(name, "ASC_") != NULL;
	opens++;
	if(fonts == NOWHERE || (fonts == NO_ASCII && ascii) || (fonts == NO_PAGE && !ascii))
		return NULL;
	if(fonts == NO_MEMORY)
		return (FSYS_FILE*)-1;
	if(fonts == ON_CARD) { /* rien dans z: ; celles de z: sont montrées dans a: */
		if(name[0] == 'z')
			return NULL;
		strcpy(other, name);
		other[0] = 'z';
		name = other;
	} else if(name[0] == 'a')
		return NULL;
	return __real_fsys_fopen(name, mode);
}
extern int __real_fsys_fread(void* p, size_t size, size_t n, FSYS_FILE* f);
int __wrap_fsys_fread(void* p, size_t size, size_t n, FSYS_FILE* f) {
	int i, done = __real_fsys_fread(p, size, n, f);
	reads++;
	for(i = 0; fonts == WIDE && done == 128 * 34 && i < 128; i++) /* cp1252_16.bmf : des caractères de 255 points de large */
		((u8*)p)[i * 34] = 255;
	if(fonts == BAD_HEADER && done == 2)
		((u8*)p)[1] = 'M'; /* une image .bmp */
	return fonts == CUT && done > 2 ? done - 1 : done;
}
extern wchar_t* __real___to_unicode_le(char* s);
wchar_t* __wrap___to_unicode_le(char* s) {
	static u16 word[2];
	word[0] = page_word;
	return page_word ? (wchar_t*)word : __real___to_unicode_le(s);
}

/* ---- Modèle ---- */
/* Rang de chaque caractère de deux octets, en comptant ceux qui existent dans l'ordre de leurs codes ; 0 : il n'existe pas */
static u16 rank[256][256];
static void make_ranks(int page) {
	int a, b, n = 0;
	memset(rank, 0, sizeof rank);
	for(a = 0x81; a < 0xFF; a++) {
		if((page == 950 && (a < 0xA1 || a > 0xF9)) || (page == 932 && ((a >= 0xA0 && a < 0xE0) || a > 0xFC)))
			continue;
		for(b = 0x40; b < 0x100; b++) {
			if((page == 936 && (b == 0x7F || b == 0xFF)) || (page == 950 && ((b > 0x7E && b < 0xA1) || b == 0xFF)))
				continue;
			n++;
			if(b != 0xFF) /* il a sa place dans le fichier, mais ce n'est pas un code */
				rank[a][b] = n;
		}
	}
}
/* En japonais, les 63 petits katakanas sont vides dans les fichiers de la console : les grands, du même nom, les remplacent */
static const u8 wide[] = "\201\102\201\165\201\166\201\101\201\105\203\222\203\100\203\102\203\104\203\106\203\110\203\203\203\205"
	"\203\207\203\142\201\133\203\101\203\103\203\105\203\107\203\111\203\112\203\114\203\116\203\120\203\122\203\124\203\126\203\130"
	"\203\132\203\134\203\136\203\140\203\143\203\145\203\147\203\151\203\152\203\153\203\154\203\155\203\156\203\161\203\164\203\167"
	"\203\172\203\175\203\176\203\200\203\201\203\202\203\204\203\206\203\210\203\211\203\212\203\213\203\214\203\215\203\217\203\223"
	"\201\112\201\113";
static const police_t* find(int page, int height) {
	const police_t* p = polices;
	while(p->page != page || p->height != height)
		p++;
	return p;
}
static void model_glyph(const police_t* p, u32 n, int width, int x, int y) {
	u32 from = 64 + n * police_glyph(p) + (p->width ? 0 : 2);
	int u, v;
	for(v = 0; v < p->height; v++)
		for(u = 0; u < width; u++)
			if((police_byte(p, from + v * p->pitch + u / 8) >> (7 - u % 8) & 1) && x + u >= 0 && x + u < IW && y + v >= 0 && y + v < IH)
				want[(TOP + y + v) * W + LEFT + x + u] = COLOR;
}
/* Dessine dans want[], rend où la dernière ligne finit, et donne la largeur de la plus longue. Ce qui n'est pas dans l'image n'est
 * pas compté par sysfont_draw() : la fin est alors celle de l'image, ou inconnue (-1) si toute cette ligne est dehors. */
static int model(int page, int height, const char* text, int x0, int y, u32* width) {
	const police_t *ascii = find(0, height), *other = find(page, height);
	const u8* s = (const u8*)text;
	int x = x0, c, n, w;
	*width = 0;
	while((c = *s++) != 0) {
		if(c == '\n' || c == '\r') {
			y += c == '\n' ? height : 0;
			x = x0;
			continue;
		}
		n = -1;
		w = height / 2; /* un code qui n'existe pas laisse un blanc */
		if(c == '\t')
			w = height * 2;
		else if(c < 127)
			model_glyph(ascii, c, w = ascii->width, x, y);
		else if(c > 127 && page >= 1000)
			n = c - 128;
		else if(c > 127 && page == 932 && c > 0xA0 && c < 0xE0)
			n = rank[wide[(c - 0xA1) * 2]][wide[(c - 0xA1) * 2 + 1]] - 1;
		else if(c > 127 && (n = rank[c][*s] - 1) >= 0)
			s++;
		if(n >= 0) {
			w = other->width ? other->width : police_byte(other, 64 + n * police_glyph(other));
			model_glyph(other, n, w, x, y);
		}
		x += w;
		if(x - x0 > *width)
			*width = x - x0;
	}
	return y <= -height || y >= IH ? -1 : x < IW ? x : IW;
}

/* ---- Textes au hasard ---- */
static void make_text(char* text, int page) {
	int i, n = 1 + rnd() % 24;
	for(i = 0; i < n; i++) {
		int kind = rnd() % 16;
		if(kind == 0)
			text[i] = "\n\r\t\177"[rnd() % 4];
		else if(kind == 1)
			text[i] = 1 + rnd() % 255; /* souvent le début d'un code faux, ou d'un code coupé par la fin du texte */
		else if(kind < 6)
			text[i] = 1 + rnd() % 126;
		else if(page >= 1000)
			text[i] = 128 + rnd() % 128;
		else {
			text[i++] = 0x81 + rnd() % 126;
			text[i] = rnd() % 8 ? 0x40 + rnd() % 192 : 1 + rnd() % 255;
		}
	}
	text[i] = 0;
}
static void texts(void) {
	static char text[32];
	u32 k, i, width, known;
	int height, x, y, end, bad = 0, n = 0, points = 0;
	gfx_texture image = {got, W, H};
	for(k = 0; k < PAGES; k++)
		for(height = 16; height <= 20; height += 4) {
			sysfont* f = sysfont_open(pages[k], height);
			if(!f || sysfont_page(f) != pages[k] || sysfont_height(f) != height) {
				bad++;
				continue;
			}
			make_ranks(pages[k]);
			for(i = 0; i < 60; i++, n++) {
				make_text(text, pages[k]);
				memset(got, 0, sizeof got);
				memset(want, 0, sizeof want);
				x = (int)(rnd() % (IW + 140)) - 120;
				y = (int)(rnd() % (IH + 40)) - 30;
				end = model(pages[k], height, text, x, y, &known);
				width = sysfont_width(f, text);
				bad += width != known;
				x = sysfont_draw(got + TOP * W + LEFT, W * 2, IW, IH, x, y, f, text, COLOR);
				bad += end != -1 && (x < IW ? x : IW) != end;
				bad += memcmp(got, want, sizeof got) != 0;
				for(x = 0; x < W * H; x++)
					points += want[x] != 0;
			}
			sysfont_close(f);
			OSTimeDly(1); /* le petit firmware arrête une application qui calcule sans jamais attendre */
		}
	out(2, "  "), outu(2, n, 0), out(2, " textes, "), outu(2, points, 0), out(2, " points, "), outu(2, bad, 0), out(2, " faux\n");
	result("textes au hasard, dix pages et deux tailles", !bad && points > 100000);

	/* sysfont_print() dessine de même dans l'image de SML */
	{
		sysfont* f = sysfont_open(1252, 16);
		memset(got, 0, sizeof got);
		memset(want, 0, sizeof want);
		gfx_render_target_set(&image);
		end = sysfont_print(-3, 70, f, "ab\n\351t\351", COLOR);
		x = sysfont_draw(want, W * 2, W, H, -3, 70, f, "ab\n\351t\351", COLOR);
		gfx_render_target_set(NULL);
		for(i = points = 0; i < W * H; i++)
			points += want[i] == COLOR;
		result("sysfont_print()", end == x && end == (int)sysfont_width(f, "\351t\351") - 3 && memcmp(got, want, sizeof got) == 0 && points);
		sysfont_close(f);
	}
}

/* ---- Caractères gardés en mémoire ---- */
/* Le modèle : les 255 derniers lus, du plus ancien au plus récent. Rend 1 s'il faut lire celui-ci. */
static int kept[255], oldest;
static int must_read(int code) {
	int i;
	for(i = 0; i < 255; i++)
		if(kept[i] == code)
			return 0;
	kept[oldest] = code;
	oldest = (oldest + 1) % 255;
	return 1;
}
static int same(sysfont* f, int page, const char* text) {
	u32 width;
	memset(got, 0, sizeof got);
	memset(want, 0, sizeof want);
	model(page, 16, text, 0, 0, &width);
	sysfont_draw(got + TOP * W + LEFT, W * 2, IW, IH, 0, 0, f, text, COLOR);
	return memcmp(got, want, sizeof got) == 0;
}
static void cache(void) {
	static const int asian[] = {932, 936, 949, 950};
	static const char* const more[] = {"\210\237", "\260\241", "\260\241", "\260\241"};
	static char text[2 * 255 + 1];
	static u16 line[16 * 255], some[400];
	int k, i, a, b, n, bad = 0, first, again, next;
	char three[7] = "";
	for(k = 0; k < 4; k++) {
		sysfont* f = sysfont_open(asian[k], 16);
		make_ranks(asian[k]);
		/* 255 caractères : lus une fois chacun, puis plus jamais */
		for(n = 0, a = 0xE0; n < 255; a++)
			for(b = 0xFE; b > 0x3F && n < 255; b--)
				if(rank[a][b])
					text[n * 2] = a, text[n * 2 + 1] = b, n++;
		text[2 * 255] = 0;
		reads = 0;
		sysfont_draw(line, 0, 16 * 255, 16, 0, 0, f, text, COLOR); /* toutes les lignes au même endroit : seules comptent les lectures */
		first = reads;
		sysfont_draw(line, 0, 16 * 255, 16, 0, 0, f, text, COLOR);
		again = reads - first;
		/* Un de plus prend la place du plus ancien, et de lui seul */
		reads = 0;
		sysfont_draw(line, 0, 16 * 255, 16, 0, 0, f, more[k], COLOR);
		sysfont_draw(line, 0, 16 * 255, 16, 0, 0, f, text + 2, COLOR);
		next = reads;
		sysfont_draw(line, 0, 16 * 255, 16, 0, 0, f, text, COLOR);
		out(2, "  page "), outu(2, asian[k], 0), out(2, " : "), outu(2, first, 0), out(2, " lectures pour 255 caracteres, puis ");
		outu(2, again, 0), out(2, " ; un de plus, "), outu(2, next, 0), out(2, ", et le plus ancien, "), outu(2, reads - next, 0);
		out(2, "\n");
		bad += first != 255 || again != 0 || next != 1 || reads == next;
		sysfont_close(f);
		/* Mille textes de trois caractères, pris parmi 400 : tous justes, et pas une lecture de trop */
		for(i = 0; i < 400; i++)
			do
				some[i] = 0x8140 + rnd() % 0x7E00;
			while(!rank[some[i] >> 8][some[i] & 255]);
		memset(kept, 0, sizeof kept);
		f = sysfont_open(asian[k], 16);
		for(i = reads = first = 0; i < 1000; i++) {
			for(n = 0; n < 3; n++) {
				int code = some[rnd() % 400];
				three[n * 2] = code >> 8;
				three[n * 2 + 1] = code;
				first += must_read(code);
			}
			bad += !same(f, asian[k], three);
			if(i % 100 == 0)
				OSTimeDly(1);
		}
		bad += reads != first || first < 300 || first > 2900;
		out(2, "    3000 caracteres pris parmi 400 : "), outu(2, reads, 0), out(2, " lectures\n");
		/* Cent lectures refusées, qui prennent la place de caractères gardés, puis tout redevient lisible */
		sysfont_draw(line, 0, 16 * 255, 16, 0, 0, f, text, COLOR);
		fonts = CUT;
		for(i = 0; i < 100; i++) {
			char one[3] = {some[i] >> 8, some[i]};
			sysfont_draw(line, 0, 16 * 255, 16, 0, 0, f, one, COLOR);
		}
		fonts = NORMAL;
		sysfont_draw(line, 0, 16 * 255, 16, 0, 0, f, text, COLOR);
		for(i = 0; i < 255 * 2; i += 6) {
			memcpy(three, text + i, 6);
			bad += !same(f, asian[k], three);
		}
		sysfont_close(f);
	}
	result("caracteres gardes en memoire", !bad);
}

/* ---- Langue, polices absentes ou abîmées ---- */
static int page_of(int word) {
	sysfont* f;
	int page;
	page_word = word;
	f = sysfont_open(0, 20);
	page_word = 0;
	page = sysfont_page(f);
	sysfont_close(f);
	return page;
}
static int opened(int page) {
	sysfont* f = sysfont_open(page, 16);
	int good = f && sysfont_width(f, "ab") == 16;
	sysfont_close(f);
	return good;
}
static void missing(void) {
	static const int words[] = {0xFF90, 932, 0x5C0F, 936, 0x9B3C, 949, 0x82E4, 950, 0x0110, 1250, 0x0420, 1251, 0x00D0, 1252, 0x2568, 1252};
	static const char* const names[] = {"", "polices sur la carte", "aucune police", "sans la police des codes ASCII",
		"sans celle de la page", "fsys_fopen() sans memoire", "fichiers qui ne sont pas des polices", "fichiers trop courts"};
	u32 i, before;
	int bad = 0;
	for(i = 0; i < 16; i += 2)
		bad += page_of(words[i]) != words[i + 1];
	result("page d'apres la langue de la console", !bad && page_of(0) == 1252);
	before = memory();
	for(fonts = ON_CARD; fonts <= CUT; fonts++) {
		int one = opened(1252), two = opened(936), both;
		both = fonts == ON_CARD ? one && two : fonts == CUT ? !one && !two : !one && !two;
		result(names[fonts], both && memory() == before);
	}
	fonts = NORMAL;
	opens = 0;
	bad = sysfont_open(874, 16) || sysfont_open(437, 16) || sysfont_open(1255, 16) || sysfont_open(1, 16) || sysfont_open(1252, 0) ||
	      sysfont_open(1252, 15) || sysfont_open(936, 24) || opens;
	result("pages et tailles inconnues", !bad && memory() == before);
	sysfont_close(NULL);
	result("sans police ni texte", sysfont_width(NULL, "a") == 0 && sysfont_page(NULL) == 0 && sysfont_height(NULL) == 0 &&
		sysfont_draw(got, 2, 1, 1, 7, 0, NULL, "a", 1) == 7 && opened(1252) && memory() == before);
	{ /* une largeur fausse ne dépasse pas celle des lignes du fichier */
		sysfont* f;
		fonts = WIDE;
		f = sysfont_open(1252, 16);
		fonts = NORMAL;
		result("largeur fausse dans le fichier", sysfont_width(f, "\351a") == 24 && sysfont_draw(got, W * 2, W, H, 5, 0, f, "\351", COLOR) == 21);
		sysfont_close(f);
	}
	{ /* une lecture refusée laisse un blanc, et le caractère est relu la fois d'après */
		sysfont* f = sysfont_open(936, 16);
		int end, empty;
		fonts = CUT;
		memset(got, 0, sizeof got);
		end = sysfont_draw(got, W * 2, W, H, 0, 0, f, "\260\241", COLOR);
		for(empty = 0; empty < W * H && !got[empty]; empty++) {
		}
		fonts = NORMAL;
		result("caractere illisible", end == 8 && empty == W * H && sysfont_draw(got, W * 2, W, H, 0, 0, f, "\260\241", COLOR) == 16 &&
			sysfont_width(f, "\260\241") == 16);
		sysfont_close(f);
	}
}

/* ---- Une autre tâche ---- Le firmware n'y convertit que deux caractères : assez pour connaître la page */
static volatile int done;
static void worker(void* data) {
	sysfont* f = sysfont_open(0, 16);
	done = f && sysfont_page(f) == 1252 && sysfont_draw(got, W * 2, W, H, 0, 0, f, "\351", COLOR) > 0 ? 1 : 2;
	sysfont_close(f);
	OSTaskDel(10);
}
static void other_task(void) {
	static OS_STK stack[1024];
	done = 0;
	OSTaskCreate(worker, NULL, OS_STK_TOP(stack, 1024), 10);
	while(!done)
		OSTimeDly(1);
	result("dans une autre tache", done == 1);
}

/* SML dessine dans l'écran de SDL et sysfont_draw() dans une image quelconque, comme le montre dingoo_coding.htm : ils doivent
 * donner les mêmes points que dans une image de SML */
static void in_sdl(void) {
	static u16 image[320 * 240], small[100 * 50];
	const char* name = "\311l\350ve 3.nes";
	sysfont* font = sysfont_open(0, 16);
	gfx_texture ours = {image, 320, 240};
	SDL_Surface *screen, *part;
	int i, good = 1;
	SDL_Init(SDL_INIT_VIDEO);
	screen = SDL_SetVideoMode(320, 240, 16, SDL_SWSURFACE);
	part = SDL_CreateRGBSurface(SDL_SWSURFACE, 100, 50, 16, 0xF800, 0x07E0, 0x001F, 0);
	gfx_texture target = {screen->pixels, screen->w, screen->h};
	for(i = 0; i < 2; i++) {
		good &= gfx_render_target_set(i ? &target : &ours);
		gfx_circle_draw(160, 120, 50, COLOR_RED);
		sysfont_print(4, 20, font, name, COLOR_WHITE);
	}
	result("SML dans l'ecran de SDL", good && screen->pitch == 640 && !memcmp(image, screen->pixels, sizeof image));
	SDL_Flip(screen);
	sysfont_draw(small, 200, 100, 50, 30, 40, font, name, COLOR);
	sysfont_draw(part->pixels, part->pitch, part->w, part->h, 30, 40, font, name, COLOR);
	for(i = 0, good = 1; i < 50; i++)
		good &= !memcmp(small + i * 100, (u8*)part->pixels + i * part->pitch, 200);
	result("sysfont_draw() dans une image de SDL", good);
	gfx_render_target_set(NULL);
	sysfont_close(font);
	SDL_FreeSurface(part);
	SDL_Quit();
}

static void speed(void) {
	static const char latin[] = "The quick brown fox jumps over";
	static const char asian[] = "\260\241\260\242\260\243\260\244\260\245\260\246\260\247\260\250";
	static u16 line[320 * 20];
	int height;
	u32 a, b;
	for(height = 16; height <= 20; height += 4) {
		sysfont* f = sysfont_open(936, height);
		WARMRUN(a, sysfont_draw(line, 640, 320, 20, 0, 0, f, latin, COLOR));
		WARMRUN(b, sysfont_draw(line, 640, 320, 20, 0, 0, f, asian, COLOR));
		sysfont_close(f);
		out(2, "  "), outu(2, height, 0), out(2, " points : "), outu(2, a / (sizeof latin - 1), 0), out(2, " cycles par lettre, ");
		outu(2, b / (sizeof asian / 2), 0), out(2, " par caractere chinois deja lu\n");
	}
}

int main(void) {
	texts();
	cache();
	missing();
	other_task();
	in_sdl();
	speed();
	out(2, wrong ? "ERREURS\n" : "tout est juste\n");
	return 0;
}
