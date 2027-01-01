/* Le reste de SDL : SDL_INIT_EVERYTHING, taille de l'écran, flèche de la souris, restes du mode précédent, rectangles qui dépassent
 * de l'écran, zone de découpe vide, SDL_SoftStretch(), minuteries, touches en unicode, entiers de 64 bits, et SDL_strlcpy() dans un programme en C++. */
#include "bench.h"
#include <SDL.h>
#include <SDL_endian.h>
#include <string.h>
#include <dingoo/slcd.h>

static void check(const char* what, u32 got, u32 min, u32 max) {
	out(2, what);
	if(got >= min && got <= max) {
		out(2, " : ok\n");
		return;
	}
	out(2, " : FAUX (obtenu ");
	outu(2, got, 0);
	out(2, ", attendu ");
	outu(2, min, 0);
	if(min != max) {
		out(2, " a ");
		outu(2, max, 0);
	}
	out(2, ")\n");
}

/* ---- Images. Sans l'option -l de mipsim, SDL copie l'image dans lcd_get_frame(). */
#define BLUE 20
static SDL_Surface* blue_mode(int w, int h, int bits) {
	SDL_Surface* s = SDL_SetVideoMode(w, h, bits, 0);
	SDL_Color blue = {0, 0, 165, 0};
	SDL_SetColors(s, &blue, 1, 1);
	SDL_FillRect(s, NULL, bits == 8 ? 1 : SDL_MapRGB(s->format, 0, 0, 165));
	SDL_Flip(s);
	return s;
}
/* Nombre de points de l'écran, dans ce rectangle ou autour, qui n'ont pas cette couleur */
static u32 others(u16 color, int x0, int y0, int w, int h, bool around) {
	const u16* p = lcd_get_frame();
	u32 n = 0;
	int x, y;
	for(y = 0; y < 240; y++)
		for(x = 0; x < 320; x++, p++)
			if((x >= x0 && x < x0 + w && y >= y0 && y < y0 + h) != around)
				n += *p != color;
	return n;
}
static void test_screen(void) {
	const SDL_VideoInfo* info = SDL_GetVideoInfo();
	SDL_Cursor *arrow = SDL_GetCursor(), *other;
	Uint8 square[32] = {255, 255, 255, 255};
	check("SDL_GetVideoInfo() avant le premier mode, largeur", info->current_w, 320, 320);
	check("SDL_GetVideoInfo() avant le premier mode, hauteur", info->current_h, 240, 240);
	check("SDL_SetVideoMode(0, 0, ...)", SDL_SetVideoMode(0, 0, 16, 0) != NULL, 1, 1);

	blue_mode(320, 240, 8);
	check("points de la fleche non demandee,  8 bits", others(BLUE, 0, 0, 320, 240, false), 0, 0);
	blue_mode(320, 240, 16);
	check("points de la fleche non demandee, 16 bits", others(BLUE, 0, 0, 320, 240, false), 0, 0);
	blue_mode(320, 240, 32);
	check("points de la fleche non demandee, 32 bits", others(BLUE, 0, 0, 320, 240, false), 0, 0);
	blue_mode(160, 120, 16);
	check("points du mode precedent autour d'un mode plus petit", others(0, 80, 60, 160, 120, true), 0, 0);

	SDL_ShowCursor(SDL_DISABLE);
	blue_mode(320, 240, 16);
	SDL_WarpMouse(100, 50);
	SDL_ShowCursor(SDL_ENABLE);
	check("points de la fleche demandee, 16 bits", others(BLUE, 100, 50, 16, 16, false), 90, 100);
	SDL_ShowCursor(SDL_DISABLE);
	check("points de la fleche cachee, 16 bits", others(BLUE, 0, 0, 320, 240, false), 0, 0);
	SDL_ShowCursor(SDL_ENABLE);
	blue_mode(320, 240, 32);
	check("points de la fleche demandee, 32 bits", others(BLUE, 0, 0, 320, 240, false), 90, 100);
	SDL_ShowCursor(SDL_DISABLE);
	SDL_SetCursor(other = SDL_CreateCursor(square, square, 16, 16, 0, 0));
	check("points changes par un autre curseur, cache", others(BLUE, 0, 0, 320, 240, false), 0, 0);
	SDL_SetCursor(arrow);
	SDL_FreeCursor(other);
}
/* SDL_UpdateRects() avec des rectangles qui dépassent de l'écran : seule leur partie visible est montrée, et la mémoire voisine,
 * celle de malloc(), garde ses valeurs. */
static void test_outside(void) {
	static const SDL_Rect given[] = {{-20, -10, 50, 40}, {300, 220, 50, 40}, {400, 0, 10, 10}, {-50, 100, 20, 20}, {100, 100, 32, 32},
		{-5, 200, 400, 1}, {0, 239, 320, 60}, {10, 300, 5, 5}, {200, -300, 5, 300}, {-32768, -32768, 32768, 32768}};
	enum { COUNT = sizeof given / sizeof *given };
	static u8 model[240][320];
	SDL_Color white = {255, 255, 255, 0};
	u32 wrong = 0, changed = 0;
	int bits, i, x, y;
	memset(model, 0, sizeof model);
	for(i = 0; i < COUNT; i++)
		for(y = 0; y < 240; y++)
			for(x = 0; x < 320; x++)
				model[y][x] |= x >= given[i].x && x < given[i].x + given[i].w && y >= given[i].y && y < given[i].y + given[i].h;
	for(bits = 8; bits <= 32; bits *= 2) {
		SDL_Surface* s = blue_mode(320, 240, bits);
		SDL_Rect r[COUNT];
		const u16* p = lcd_get_frame();
		SDL_SetColors(s, &white, 2, 1);
		SDL_FillRect(s, NULL, bits == 8 ? 2 : SDL_MapRGB(s->format, 255, 255, 255));
		memcpy(r, given, sizeof r);
		SDL_UpdateRects(s, COUNT, r);
		changed += memcmp(r, given, sizeof r) != 0;
		for(y = 0; y < 240; y++)
			for(x = 0; x < 320; x++, p++)
				wrong += *p != (model[y][x] ? 0xFFFF : BLUE);
		SDL_UpdateRects(s, 1, r + 2); /* rien à montrer */
	}
	check("SDL_UpdateRects(), rectangles qui depassent, points faux", wrong, 0, 0);
	check("  rectangles de l'application, modifies", changed, 0, 0);
}
static void test_clip(void) {
	u32 written = 0;
	int bits, i;
	for(bits = 8; bits <= 32; bits *= 2) {
		SDL_Surface* s = SDL_CreateRGBSurface(SDL_SWSURFACE, 100, 20, bits, 0, 0, 0, 0);
		SDL_Rect outside = {101, 2, 10, 10};
		SDL_SetClipRect(s, &outside);
		SDL_FillRect(s, NULL, 0xFFFFFFFF);
		for(i = 0; i < s->pitch * s->h; i++)
			written += ((u8*)s->pixels)[i] != 0;
		SDL_FreeSurface(s);
	}
	check("SDL_FillRect() avec une zone de decoupe vide, octets modifies", written, 0, 0);
}
static u16 columns[320], lines[320];
static void map(u16* from, int source, int size) {
	int next = 0x10000, n = -1, i;
	for(i = 0; i < size; i++, next += (source << 16) / size)
		for(from[i] = n; next >= 0x10000; next -= 0x10000)
			from[i] = ++n;
}
/* Agrandit une image au hasard, ou une partie, et renvoie le nombre d'octets faux */
static u32 stretch(int w, int h, int bits, SDL_Rect from, SDL_Rect to, u32* cycles) {
	SDL_Surface* s = SDL_CreateRGBSurface(SDL_SWSURFACE, w, h, bits, 0, 0, 0, 0);
	SDL_Surface* d = SDL_CreateRGBSurface(SDL_SWSURFACE, 320, 240, bits, 0, 0, 0, 0);
	int size = bits / 8, x, y, i, j;
	u32 wrong = 0, c;
	for(i = 0; i < s->pitch * h; i++)
		((u8*)s->pixels)[i] = rnd();
	memset(d->pixels, 0x55, d->pitch * 240);
	COLDRUN(c, SDL_SoftStretch(s, &from, d, &to));
	if(cycles)
		*cycles = c;
	map(columns, from.w, to.w);
	map(lines, from.h, to.h);
	for(y = 0; y < 240; y++)
		for(x = 0; x < 320; x++) {
			const u8* p = (u8*)d->pixels + y * d->pitch + x * size;
			i = x - to.x;
			j = y - to.y;
			if(i < 0 || j < 0 || i >= to.w || j >= to.h) {
				for(i = 0; i < size; i++)
					wrong += p[i] != 0x55;
			} else
				wrong += memcmp(p, (u8*)s->pixels + (from.y + lines[j]) * s->pitch + (from.x + columns[i]) * size, size) != 0;
		}
	SDL_FreeSurface(s);
	SDL_FreeSurface(d);
	SDL_Delay(10); /* le mini-firmware arrête une application qui calcule trop longtemps sans attendre */
	return wrong;
}
static void test_stretch(void) {
	static const SDL_Rect sizes[4] = {{0, 0, 160, 120}, {0, 0, 256, 224}, {0, 0, 320, 200}, {0, 0, 240, 160}};
	static const char* const names[4] = {"SDL_SoftStretch(), 160 x 120 -> 320 x 240, 16 bits",
	    "SDL_SoftStretch(), 256 x 224 -> 320 x 240, 16 bits", "SDL_SoftStretch(), 320 x 200 -> 320 x 240, 16 bits",
	    "SDL_SoftStretch(), 240 x 160 -> 320 x 240, 16 bits"};
	SDL_Rect full = {0, 0, 320, 240}, from, to;
	u32 wrong = 0, cycles[4], i;
	for(i = 0; i < 16; i++)
		wrong += stretch(sizes[i % 4].w, sizes[i % 4].h, 8 + i / 4 * 8, sizes[i % 4], full, i / 4 == 1 ? &cycles[i % 4] : NULL);
	for(i = 0; i < 40; i++) {
		from.w = 1 + rnd() % 60;
		from.h = 1 + rnd() % 60;
		from.x = rnd() % 5;
		from.y = rnd() % 5;
		to.w = 1 + rnd() % 200;
		to.h = 1 + rnd() % 100;
		to.x = rnd() % 5;
		to.y = rnd() % 5;
		wrong += stretch(67, 65, 8 + i % 4 * 8, from, to, NULL);
	}
	check("SDL_SoftStretch(), points faux", wrong, 0, 0);
	for(i = 0; i < 4; i++)
		row(names[i], cycles[i]);
}

extern const char* test_cplusplus(void); /* cplusplus.cpp */

/* ---- Le mini-firmware appuie sur quelques touches entre une et trois secondes */
static void test_unicode(void) {
	u32 keys = 0, wrong = 0;
	SDL_Event e;
	SDL_EnableUNICODE(1);
	for(; SDL_GetTicks() < 3000; SDL_Delay(10))
		while(SDL_PollEvent(&e))
			if(e.type == SDL_KEYDOWN) {
				keys++;
				wrong += e.key.keysym.unicode != (e.key.keysym.sym < 128 ? e.key.keysym.sym : 0);
			}
	check("touches recues", keys, 5, 100);
	check("touches dont le code unicode est faux", wrong, 0, 0);
}
static void test_config(void) {
	static const u8 bytes[8] = {1, 2, 3, 4, 5, 6, 7, 8};
	SDL_RWops* rw = SDL_RWFromConstMem(bytes, 8);
	Uint64 v = SDL_ReadBE64(rw);
	u32 words[2];
	/* Ce que demande un fichier abîmé : l'adresse ne doit pas faire le tour de la mémoire */
	SDL_RWseek(rw, 3, RW_SEEK_SET);
	check("SDL_RWseek() de 2 Go en avant", SDL_RWseek(rw, 0x7fffffff, RW_SEEK_CUR), 8, 8);
	check("SDL_RWseek() de 2 Go en arriere", SDL_RWseek(rw, -0x7fffffff - 1, RW_SEEK_CUR), 0, 0);
	check("SDL_RWseek() de 2 octets avant la fin", SDL_RWseek(rw, -2, RW_SEEK_END), 6, 6);
	SDL_RWclose(rw);
	memcpy(words, &v, 8);
	check("SDL_ReadBE64(), mot bas", words[0], 0x05060708, 0x05060708);
	check("SDL_ReadBE64(), mot haut", words[1], 0x01020304, 0x01020304);
	out(2, "SDL_strlcpy() et SDL_strlcat() en C++ : ");
	out(2, test_cplusplus());
}

/* ---- Minuteries */
static volatile u32 fired[3];
static Uint32 SDLCALL alarm(Uint32 interval) {
	fired[0]++;
	return interval;
}
static Uint32 SDLCALL timer(Uint32 interval, void* n) {
	fired[(long)n]++;
	return interval;
}
static Uint32 SDLCALL once(Uint32 interval, void* n) {
	SDL_Event e;
	fired[(long)n]++;
	e.type = SDL_USEREVENT;
	SDL_PushEvent(&e);
	SDL_Delay(30);
	return 0;
}
static void test_timers(void) {
	SDL_TimerID first;
	SDL_Event e;
	u32 i, received = 0, first_cycle;
	check("SDL_SetTimer(), resultat", SDL_SetTimer(20, alarm) == 0, 1, 1);
	SDL_Delay(400);
	check("SDL_SetTimer(20, ...), appels en 400 ms avec SDL_Delay()", fired[0], 18, 21);
	fired[0] = 0;
	for(i = SDL_GetTicks() + 400; SDL_GetTicks() < i;)
		SDL_PollEvent(&e);
	check("SDL_SetTimer(20, ...), appels en 400 ms avec SDL_PollEvent()", fired[0], 18, 21);
	SDL_SetTimer(0, NULL);
	while(SDL_PollEvent(&e)) {
	}
	first_cycle = CYC();
	for(i = 0; i < 100; i++)
		SDL_PollEvent(&e);
	row("SDL_PollEvent(), rien ne se passe, moyenne de 100", (CYC() - first_cycle) / 100);
	fired[0] = 0;
	SDL_Delay(100);
	check("SDL_SetTimer(0, NULL), appels ensuite", fired[0], 0, 0);

	first = SDL_AddTimer(50, timer, (void*)0);
	SDL_AddTimer(100, timer, (void*)1);
	SDL_AddTimer(100, once, (void*)2);
	SDL_Delay(500);
	check("SDL_AddTimer(50, ...), appels en 500 ms", fired[0], 9, 11);
	check("SDL_AddTimer(100, ...), appels en 500 ms", fired[1], 4, 6);
	check("SDL_AddTimer() avec un resultat nul, appels", fired[2], 1, 1);
	while(SDL_PollEvent(&e))
		received += e.type == SDL_USEREVENT;
	check("SDL_PushEvent() dans une minuterie, evenements recus", received, 1, 1);
	fired[0] = fired[1] = 0;
	SDL_RemoveTimer(first);
	SDL_Delay(500);
	check("SDL_RemoveTimer(), appels ensuite", fired[0], 0, 0);
	check("  et de l'autre minuterie", fired[1], 4, 6);
}

int main(int argc, char** argv) {
	check("SDL_Init(SDL_INIT_EVERYTHING), resultat", -SDL_Init(SDL_INIT_EVERYTHING), 0, 0);
	SDL_Quit();
	check("SDL_SetTimer() sans SDL_INIT_TIMER, refus", SDL_SetTimer(20, alarm) == -1, 1, 1);
	SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER);
	test_screen();
	test_outside();
	test_clip();
	test_stretch();
	test_config();
	if(ALONE) /* sur la console, personne n'appuie */
		test_unicode();
	test_timers();
	SDL_Quit();
	return 0;
}
