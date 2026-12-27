/* Pilote vidéo de SDL : l'écran doit toujours montrer ce que l'application a demandé d'afficher (partie 6.1).
 * Le pilote et l'exemple sdl_hello_world sont ceux du SDK. Le contrôleur DMA et l'écran sont simulés. */
#include "bench.h"
#include <stdlib.h>
#include <dingoo/jz4740.h>

/* ---- Matériel. Un transfert n'a lieu qu'au moment où le pilote attend sa fin : c'est le cas le plus défavorable,
 * car l'application a eu le temps de modifier l'image en cours d'envoi. */
static volatile u32 dccsr[6] = {DMAC_DCCSR_TT}, dsar[6], dtar[6], dtcr[6], unused, lcd_cfg;
static u32 frame[160 * 240] __attribute__((aligned(32))); /* mémoire d'écran du firmware */
static u32 panel[160 * 240];                              /* ce que montre l'écran */
static bool tv;
static void shown(void);
static void copy(u32* to, const u32* from, u32 words) {
	while(words--)
		*to++ = *from++;
}
static volatile u32* channel(int n) {
	if((dccsr[n] & (DMAC_DCCSR_EN | DMAC_DCCSR_TT)) == DMAC_DCCSR_EN) {
		dccsr[n] |= DMAC_DCCSR_TT;
		if(n) /* copie en mémoire, par blocs de 32 octets */
			copy((u32*)dtar[n], (u32*)dsar[n], dtcr[n] * 8);
		else { /* envoi à l'écran, par blocs de 16 octets */
			copy(panel, (u32*)dsar[n], dtcr[n] * 4);
			shown();
		}
	}
	return &dccsr[n];
}
#undef REG_DMAC_DCCSR
#undef REG_DMAC_DSAR
#undef REG_DMAC_DTAR
#undef REG_DMAC_DTCR
#undef REG_DMAC_DRSR
#undef REG_DMAC_DCMD
#undef REG_SLCD_CTRL
#undef REG_LCD_CFG
#define REG_DMAC_DCCSR(n) (*channel(n))
#define REG_DMAC_DSAR(n) dsar[n]
#define REG_DMAC_DTAR(n) dtar[n]
#define REG_DMAC_DTCR(n) dtcr[n]
#define REG_DMAC_DRSR(n) unused
#define REG_DMAC_DCMD(n) unused
#define REG_SLCD_CTRL unused
#define REG_LCD_CFG lcd_cfg

/* ---- Firmware */
extern u32 ticks, n_badfree;
extern bool _memsys_init(void);
static bool quit;
void* lcd_get_frame() { return frame; }
void lcd_set_frame() {
	copy(panel, frame, 160 * 240);
	if(tv)
		shown();
}
int _sys_judge_event(void* e) {
	(void)e;
	return quit ? -1 : 0;
}
int sys_judge_event(void* e) { return _sys_judge_event(e); } /* SDK d'origine */
void _kbd_get_status(u32* keys) { keys[0] = keys[1] = keys[2] = 0; }
#ifdef ORIGINAL /* dans ctype.h ensuite */
int isdigit(int c) { return c >= '0' && c <= '9'; }
#endif

/* ---- Le pilote, puis l'exemple. Le type de surface qu'il demande devient réglable. */
#include "SDL_slcd_video.c"
extern int _sprintf(char*, const char*, ...);
static Uint32 flags;
#undef SDL_SWSURFACE
#define SDL_SWSURFACE flags
#define sprintf _sprintf
#define main sample
#include "SFont.c"
#include "main.c"
#undef main

#define P(s) out(1, s)
#define N(v) outu(1, v, 0)
static u32 want[2][160 * 240]; /* ce que l'écran doit montrer après chacune des deux dernières mises à jour */
static u32 updates, images, wrong, back, text[2];
static bool in_sample;
static void shown(void) {
	u32 i, *w = want[images++ & 1];
	if(in_sample) { /* le texte est en haut à gauche, sur 100 x 12 pixels */
		u32 h = 0, y;
		for(y = 0; y < 12; y++)
			for(i = 0; i < 50; i++)
				h = h * 31 + panel[y * 160 + i];
		back += h == text[1] && h != text[0]; /* l'image d'avant revient : l'écran scintille */
		text[1] = text[0];
		text[0] = h;
		ticks++; /* une image toutes les 10 ms */
		quit = images >= 420;
	} else {
		for(i = 0; i < 160 * 240 && panel[i] == w[i]; i++)
			;
		wrong += i < 160 * 240;
	}
}
static void run_sample(const char* name, Uint32 f) {
	char* args[] = {"hello", 0};
	flags = f;
	images = back = text[0] = text[1] = 0;
	quit = false;
	in_sample = true;
	sample(1, args);
	in_sample = false;
	P(name);
	N(images);
	P(" images, ");
	N(back);
	P(" scintillements\n");
}

/* ---- Dessins et mises à jour au hasard, comparés à un modèle */
static SDL_Surface* s;
static u16 color[256];
static u8 mine[320 * 240]; /* ce que l'application a dessiné, en numéros de couleurs */
static void fill(SDL_Rect r) {
	u32 c = rnd() & 255, x, y;
	for(y = r.y; y < (u32)r.y + r.h; y++)
		for(x = r.x; x < (u32)r.x + r.w; x++)
			mine[y * 320 + x] = c;
	SDL_FillRect(s, &r, s->format->BitsPerPixel == 8 ? c : color[c]);
}
static void update(SDL_Rect* r, int n, bool late) {
	int i;
	u32 x, y;
	u16* w = (u16*)want[updates & 1];
	copy((u32*)w, want[~updates++ & 1], 160 * 240);
	for(i = 0; i < (n ? n : 1); i++)
		for(y = n ? r[i].y : 0; y < (n ? (u32)r[i].y + r[i].h : 240); y++)
			for(x = n ? r[i].x : 0; x < (n ? (u32)r[i].x + r[i].w : 320); x++)
				w[y * 320 + x] = color[mine[y * 320 + x]];
	if(n)
		SDL_UpdateRects(s, n, r);
	else
		SDL_Flip(s);
	if(!late)
		channel(0);
}
static SDL_Rect any(void) {
	SDL_Rect r;
	r.w = rnd() & 3 ? 1 + rnd() % 320 : 320; /* souvent des lignes entières */
	r.h = 1 + rnd() % 240;
	r.x = rnd() % (321 - r.w);
	r.y = rnd() % (241 - r.h);
	return r;
}
static void mode(int bits, Uint32 f) {
	static SDL_Color c[256];
	int i;
	for(i = 0; i < 256; i++) {
		c[i].r = rnd();
		c[i].g = rnd();
		c[i].b = rnd();
	}
	s = SDL_SetVideoMode(320, 240, bits, f);
	SDL_SetColors(s, c, 0, 256); /* affiche une image, en 8 bits */
	channel(0);
	for(i = 0; i < 256; i++)
		color[i] = (c[i].r >> 3) << 11 | (c[i].g >> 2) << 5 | c[i].b >> 3;
}
static void fuzz(const char* name, int bits, Uint32 f) {
	const SDL_Rect all = {0, 0, 320, 240};
	bool flip = f & SDL_DOUBLEBUF, late, kept = true;
	void* pixels;
	u32 i, n;
	mode(bits, f);
	updates = images = wrong = 0;
	for(late = false;; late = true) {
		pixels = s->pixels;
		fill(all);
		update(0, 0, late);
		for(i = 0; i < 60; i++) {
			SDL_Rect r[3] = {any(), any(), any()};
			n = rnd() & 3;
			if(!n && flip) /* avec SDL_DOUBLEBUF, il faut redessiner toute l'image */
				fill(all);
			fill(r[0]);
			if(!flip && (rnd() & 1))
				fill(r[1]); /* dessiné, mais pas toujours affiché tout de suite */
			update(r, flip && n ? 1 : n, late);
		}
		if(!flip) {
			kept &= pixels == s->pixels;
			for(i = 0; i < 320 * 240; i++)
				kept &= bits == 8 ? ((u8*)s->pixels)[i] == mine[i] : ((u16*)s->pixels)[i] == color[mine[i]];
		}
		if(late)
			break;
	}
	channel(0);
	P(name);
	N(images);
	P(" images, ");
	N(wrong);
	P(" fausses");
	P(flip ? "\n" : kept ? ", dessin conserve\n" : ", DESSIN PERDU\n");
}
static void cost(const char* name, int bits, Uint32 f, SDL_Rect* r) {
	u32 c;
	int i;
	mode(bits, f);
	for(i = 0; i < 2; i++) { /* la seconde mesure suffit */
		channel(0); /* transfert précédent terminé */
		SDL_FillRect(s, r, i);
		c = CYC();
		if(r)
			SDL_UpdateRects(s, 1, r);
		else
			SDL_Flip(s);
		c = CYC() - c;
	}
	out(2, name);
	outu(2, c, 8);
	out(2, " cycles\n");
}
int main(void) {
	SDL_Rect part = {50, 50, 100, 100};
	_memsys_init();
	lcd_cfg = LCD_CFG_LCDPIN_SLCD;
	run_sample("sdl_hello_world, tel quel           : ", 0);
	run_sample("sdl_hello_world avec SDL_DOUBLEBUF  : ", SDL_DOUBLEBUF);
	SDL_Init(SDL_INIT_VIDEO);
	SDL_ShowCursor(SDL_DISABLE);
	fuzz("dessin au hasard, 16 bits           : ", 16, 0);
	fuzz("dessin au hasard, SDL_DOUBLEBUF     : ", 16, SDL_DOUBLEBUF);
	fuzz("dessin au hasard, 8 bits            : ", 8, 0);
	cost("SDL_Flip, 16 bits                   ", 16, 0, 0);
	cost("SDL_Flip, SDL_DOUBLEBUF             ", 16, SDL_DOUBLEBUF, 0);
	cost("SDL_UpdateRects, 100 x 100, 16 bits ", 16, 0, &part);
	SDL_Flip(SDL_SetVideoMode(320, 240, 16, SDL_DOUBLEBUF)); /* finit sur un nombre impair d'échanges */
	P("SDL_SetVideoMode avant SDL_Quit     : ");
	SDL_Quit();
	N(n_badfree);
	P(" adresses liberees a tort\n");
	/* Sortie TV : le pilote laisse le firmware afficher sa propre mémoire d'écran */
	lcd_cfg = 0;
	tv = true;
	SDL_Init(SDL_INIT_VIDEO);
	fuzz("dessin au hasard, sortie TV         : ", 16, 0);
	SDL_Quit();
	return 0;
}
