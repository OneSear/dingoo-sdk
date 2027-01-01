/* Programme qui laisse de côté l'une des deux façons qu'a FreeType d'aligner les lettres sur les points (options de SDL_ttf.h) :
 * - ttf_sans_bytecode, sans l'interpréteur des instructions de la police : mêmes images que dans un programme qui a tout ;
 * - ttf_sans_autohint (même code), sans l'ajustement automatique : il n'est pas dans le programme, et les instructions de la police
 *   donnent d'autres images, toujours les mêmes ; sans ses instructions, la police est dessinée sans ajustement. */
#ifndef TTF_WITHOUT_AUTOHINT
#define TTF_WITHOUT_BYTECODE
#define EXPECTED 0x5937a86a /* la somme d'un programme qui a tout */
#else
#define EXPECTED 0xf7d14be0
#endif
#include "bench.h"
#include "memoire.h"
#include <SDL.h>
#include <SDL_ttf.h>
#include <string.h>

extern const char af_latin_script_class[] __attribute__((weak));
static const SDL_Color fg = {255, 200, 100}, bg = {0, 0, 60};
static u8 file[70000];
static u32 sum;

static void check(const char* what, int ok) {
	out(2, what), out(2, ok ? " : ok\n" : " : FAUX\n");
}
static int add(SDL_Surface* s) {
	int y, w = s ? s->w * s->format->BytesPerPixel : 0, used = 0, x;
	if(!s) return 0;
	for(y = 0; y < s->h; y++) {
		const u8* row = (const u8*)s->pixels + y * s->pitch;
		sum = sum * 31 + crc(row, w);
		for(x = 0; x < w; x++) used |= row[x];
	}
	SDL_FreeSurface(s);
	return used;
}
static int draw(TTF_Font* font) {
	static const char text[] = "Fin – 10 € : Œuvre";
	return font && add(TTF_RenderUTF8_Solid(font, text, fg)) && add(TTF_RenderUTF8_Shaded(font, text, fg, bg)) &&
		add(TTF_RenderUTF8_Blended(font, text, fg));
}
int main(int argc, char** argv) {
	static const int sizes[] = {8, 11, 16, 24};
	SDL_RWops* rw;
	TTF_Font* font;
	u32 before, time;
	int i, n, ok = 1;
#ifdef TTF_WITHOUT_AUTOHINT
	check("ajustement automatique : pas dans le programme", !af_latin_script_class);
#endif
	SDL_Init(SDL_INIT_VIDEO);
	before = memory();
	check("TTF_Init()", TTF_Init() == 0);
	for(i = 0; i < 4; i++) {
		font = TTF_OpenFont("Share-TechMono.ttf", sizes[i]);
		ok &= draw(font);
		TTF_CloseFont(font);
	}
	check("quatre tailles, trois dessins", ok);
	check("  images attendues", sum == EXPECTED);
	if(sum != EXPECTED) out(2, "  somme : "), outx(2, sum), out(2, "\n");

	/* La même police sans ses instructions : les noms de leurs trois tables sont changés */
	rw = SDL_RWFromFile("Share-TechMono.ttf", "rb");
	n = SDL_RWread(rw, file, 1, sizeof file);
	SDL_RWclose(rw);
	for(i = 12; i < 12 + 16 * file[5]; i += 16)
		if(!memcmp(file + i, "fpgm", 4) || !memcmp(file + i, "prep", 4) || !memcmp(file + i, "cvt ", 4)) file[i] = 'x';
	font = TTF_OpenFontRW(SDL_RWFromMem(file, n), 1, 16);
	check("police sans instructions : dessinee", draw(font));
	TTF_CloseFont(font);

	font = TTF_OpenFont("Share-TechMono.ttf", 12);
	time = CYC();
	SDL_FreeSurface(TTF_RenderText_Shaded(font, "abcdefghijklmnopqrstuvwxyz", fg, bg));
	row("26 lettres, premier affichage", CYC() - time);
	TTF_CloseFont(font);
	TTF_Quit();
	check("memoire rendue", memory() == before);
	SDL_Quit();
	return 0;
}
