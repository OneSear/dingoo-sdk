/* SDL_LoadWAV(), SDL_LoadBMP() et IMG_LoadBMP_RW() avec des fichiers tels que les écrivent d'autres logiciels, coupés ou abîmés, puis
 * SDL_SaveBMP().
 * Les fichiers sont fabriqués en mémoire. Compte aussi les lectures et les écritures : sur la console, chacune est lente. */
#include "bench.h"
#include <SDL.h>
#include <SDL_image.h>
#include <string.h>

static u8 file[60000];
static u32 size, calls;
static void put16(u32 v) {
	file[size++] = v;
	file[size++] = v >> 8;
}
static void put32(u32 v) {
	put16(v);
	put16(v >> 16);
}
static void put(const char* text) {
	while(*text)
		file[size++] = *text++;
}
static void result(const char* problem) {
	out(2, problem ? " : FAUX (" : " : ok");
	out(2, problem ? problem : "");
	out(2, problem ? ")\n" : "\n");
}
static void check(const char* what, u32 got, u32 max) {
	out(2, what);
	if(got <= max) {
		out(2, " : ok\n");
		return;
	}
	out(2, " : FAUX (obtenu ");
	outu(2, got, 0);
	out(2, ", attendu au plus ");
	outu(2, max, 0);
	out(2, ")\n");
}

/* ---- Lectures et écritures comptées */
static int(SDLCALL* real_read)(SDL_RWops*, void*, int, int);
static int(SDLCALL* real_write)(SDL_RWops*, const void*, int, int);
static int SDLCALL count_read(SDL_RWops* rw, void* p, int n, int count) {
	calls++;
	return real_read(rw, p, n, count);
}
static int SDLCALL count_write(SDL_RWops* rw, const void* p, int n, int count) {
	calls++;
	return real_write(rw, p, n, count);
}
static SDL_RWops* open(void) {
	SDL_RWops* rw = SDL_RWFromMem(file, size);
	real_read = rw->read;
	real_write = rw->write;
	rw->read = count_read;
	rw->write = count_write;
	calls = 0;
	return rw;
}

/* ---- Sons : 1000 valeurs de 16 bits */
enum { SIMPLE, LIST_ODD, LIST_FIRST, JUNK, BEXT, FMT18, EMPTY, CUT, PIPE, LIST_LAST, TWO, WAVES };
static const char* const waves[WAVES] = {"fichier simple", "bloc LIST impair avant les donnees", "bloc LIST impair au debut",
    "bloc JUNK au debut", "bloc bext au debut", "bloc fmt de 18 octets", "bloc vide avant les donnees", "fichier coupe",
    "tailles inconnues", "bloc LIST a la fin", "deux fichiers a la suite"};
static void chunk(const char* name, u32 length) {
	put(name);
	put32(length);
	memset(file + size, 'x', length);
	size += length;
	if(length & 1)
		file[size++] = 0;
}
static u32 make_wave(int kind) {
	u32 i, first = size;
	put("RIFF");
	put32(0);
	put("WAVE");
	if(kind == LIST_FIRST)
		chunk("LIST", 27);
	if(kind == JUNK)
		chunk("JUNK", 28);
	if(kind == BEXT)
		chunk("bext", 602);
	put("fmt ");
	put32(kind == FMT18 ? 18 : 16);
	put16(1);
	put16(1);
	put32(22050);
	put32(44100);
	put16(2);
	put16(16);
	if(kind == FMT18)
		put16(0);
	if(kind == LIST_ODD)
		chunk("LIST", 27);
	if(kind == EMPTY)
		chunk("fact", 0);
	put("data");
	put32(kind == PIPE ? 0xFFFFFFFF : 2000);
	for(i = 0; i < (kind == CUT ? 700 : 1000); i++)
		put16(i * 77);
	if(kind == LIST_LAST)
		chunk("LIST", 26);
	i = size;
	size = first + 4;
	put32(kind == PIPE ? 0xFFFFFFFF : i - first - 8 + (kind == CUT ? 600 : 0));
	return size = i;
}
static void test_waves(void) {
	int kind;
	for(kind = 0; kind < WAVES; kind++) {
		SDL_AudioSpec spec;
		Uint8* data = 0;
		Uint32 length = 0, i, end;
		const char* problem = 0;
		SDL_RWops* rw;
		size = 0;
		end = make_wave(kind);
		if(kind == TWO)
			make_wave(kind);
		rw = open();
		out(2, "SDL_LoadWAV(), ");
		out(2, waves[kind]);
		if(!SDL_LoadWAV_RW(rw, 0, &spec, &data, &length))
			problem = SDL_GetError();
		else if(spec.freq != 22050 || spec.format != AUDIO_S16 || spec.channels != 1 || length != (kind == CUT ? 1400 : 2000))
			problem = "format ou taille";
		else if(SDL_RWtell(rw) != end)
			problem = "position finale";
		for(i = 0; !problem && i < length / 2; i++)
			if(((u16*)data)[i] != (u16)(i * 77))
				problem = "donnees";
		result(problem);
		SDL_FreeWAV(data);
		SDL_RWclose(rw);
	}
}

/* ---- Sons compressés en ADPCM : blocs de 512 octets par voie, données au hasard */
static void make_adpcm(int ms, int channels, int blocks, int samples) {
	static const short coefficients[] = {256, 0, 512, -256, 0, 0, 192, 64, 240, 0, 460, -208, 392, -232};
	int i, k, header = (ms ? 7 : 4) * channels, align = 512 * channels;
	size = 0;
	put("RIFF");
	put32(60000);
	put("WAVEfmt ");
	put32(ms ? 50 : 20);
	put16(ms ? 2 : 0x11);
	put16(channels);
	put32(22050);
	put32(11000);
	put16(align);
	put16(4);
	put16(ms ? 32 : 2);
	put16(samples);
	if(ms) {
		put16(7);
		for(i = 0; i < 14; i++)
			put16(coefficients[i]);
	}
	put("data");
	put32(blocks * align);
	for(i = 0; i < blocks; i++) {
		for(k = 0; k < align; k++)
			file[size + k] = k < header ? 0 : rnd() >> 8 & 0x9b; /* petites variations */
		for(k = 0; k < channels; k++)
			if(ms) {
				file[size + k] = rnd() % 7;
				file[size + channels + 2 * k] = 16 + rnd() % 200;
			} else
				file[size + 4 * k + 2] = rnd() % 60;
		size += align;
	}
}
static void test_adpcm(void) {
	static const char* const names[4] = {"IMA ADPCM, mono", "IMA ADPCM, stereo", "MS ADPCM, mono", "MS ADPCM, stereo"};
	static const u32 sums[4] = {0x3b0632dc, 0xdee31f82, 0x19cbed8a, 0x3e22a348};
	int i;
	u32 c, k, sum;
	for(i = 0; i < 6; i++) {
		int ms = i >> 1 & 1, channels = 1 + (i & 1), samples = ms ? 1012 : 1017;
		SDL_AudioSpec spec, *result_of;
		Uint8* data = 0;
		Uint32 length = 0;
		make_adpcm(ms, channels, 22, i == 4 ? samples + 8 : samples);
		if(i == 5)
			file[size - 1024 + 2] = 200; /* numéro de pas trop grand, dernier bloc */
		SDL_RWops* rw = open();
		COLDRUN(c, result_of = SDL_LoadWAV_RW(rw, 1, &spec, &data, &length));
		for(k = sum = 0; k < length / 2 && data; k++)
			sum = sum * 31 + ((u16*)data)[k];
		out(2, "SDL_LoadWAV(), ");
		if(i < 4) {
			out(2, names[i]);
			result(!result_of ? SDL_GetError() : length != 44 * samples * channels ? "taille" : sum != sums[i] ? "donnees" : 0);
			row("  chargement, pour 22 000 echantillons", c / channels);
		} else {
			out(2, i == 4 ? "ADPCM, plus d'echantillons que n'en contient un bloc : refus" : "ADPCM, bloc abime");
			result(!result_of == (i == 4) ? 0 : i == 4 ? "accepte" : SDL_GetError());
		}
		SDL_FreeWAV(data);
	}
}

/* ---- Images à palette de w x h points. header est la taille de l'en-tête : 12 (OS/2), 40, 108 (V4) ou 124 (V5). */
static u8 number(int x, int y, int bits) { return (x * 7 ^ y * 11) & ((1 << bits) - 1); }
static void make_bmp(int w, int h, int bits, int header, int colors) {
	int i, x, y, listed = colors > 256 ? 256 : colors;
	size = 0;
	put("BM");
	put32(0);
	put32(0);
	put32(14 + header + listed * (header == 12 ? 3 : 4));
	put32(header);
	if(header == 12) {
		put16(w);
		put16(h);
	} else {
		put32(w);
		put32(h);
	}
	put16(1);
	put16(bits);
	if(header > 12) {
		for(i = 0; i < 4; i++)
			put32(0);
		put32(colors);
	}
	while(size < 14 + header)
		file[size++] = size * 37;
	for(i = 0; i < listed; i++) {
		file[size++] = i * 3; /* bleu, vert, rouge */
		file[size++] = i * 5;
		file[size++] = i * 7;
		if(header > 12)
			file[size++] = 0;
	}
	for(y = h - 1; y >= 0; y--) {
		for(x = 0, i = 0; x < w; x++) {
			i = i << bits | number(x, y, bits);
			if((x + 1) * bits % 8 == 0 || x == w - 1)
				file[size++] = i << (7 - (x * bits + bits - 1) % 8);
		}
		for(x = (w * bits + 7) / 8; x & 3; x++)
			file[size++] = 0;
	}
}
/* La même image, compressée : des suites d'un point et des blocs de 3 à 40 points */
static void make_rle(int w, int h, int bits) {
	int x, y, n, i;
	make_bmp(w, h, bits, 40, 1 << bits);
	size = 30;
	put32(bits == 8 ? 1 : 2);
	size = 54 + (4 << bits);
	for(y = h - 1; y >= 0; y--) {
		for(x = 0; x < w; x += n) {
			n = w - x < 40 ? w - x : 40;
			if(n < 3 || x % 3 == 0)
				n = 1;
			file[size++] = n == 1;
			if(n > 1)
				file[size++] = n;
			for(i = 0; i < n; i += 8 / bits)
				file[size++] = bits == 8 ? number(x + i, y, 8) : number(x + i, y, 4) << 4 | (i + 1 < n ? number(x + i + 1, y, 4) : 0);
			if(n > 1 && ((n * bits + 7) / 8 & 1))
				file[size++] = 0;
		}
		put16(0);
	}
	put16(0x100);
}
static const char* wrong_bmp(SDL_Surface* s, int bits) {
	int x, y;
	if(!s)
		return SDL_GetError();
	for(y = 0; y < s->h; y++)
		for(x = 0; x < s->w; x++) {
			u8 n = number(x, y, bits), r, g, b;
			SDL_GetRGB(((u8*)s->pixels)[y * s->pitch + x], s->format, &r, &g, &b);
			if(b != (u8)(n * 3) || g != (u8)(n * 5) || r != (u8)(n * 7))
				return "couleurs";
		}
	return 0;
}
static void test_bmps(void) {
	static const struct {
		const char* name;
		int bits, header, colors;
	} bmp[] = {{"SDL_LoadBMP(), 8 bits", 8, 40, 256}, {"SDL_LoadBMP(), 8 bits, en-tete V4", 8, 108, 256},
	    {"SDL_LoadBMP(), 8 bits, en-tete V5", 8, 124, 256}, {"SDL_LoadBMP(), 8 bits, en-tete OS/2", 8, 12, 256},
	    {"SDL_LoadBMP(), 4 bits", 4, 40, 16}, {"SDL_LoadBMP(), 4 bits, en-tete V5", 4, 124, 16}, {"SDL_LoadBMP(), 1 bit", 1, 40, 2}};
	SDL_Surface* s = 0;
	u32 i, c;
	for(i = 0; i < sizeof bmp / sizeof *bmp; i++) {
		make_bmp(101, 80, bmp[i].bits, bmp[i].header, bmp[i].colors);
		SDL_FreeSurface(s);
		s = SDL_LoadBMP_RW(open(), 1);
		out(2, bmp[i].name);
		result(wrong_bmp(s, bmp[i].bits));
		check("  lectures", calls, 200);
	}
	make_bmp(320, 240, 4, 40, 16);
	COLDRUN(c, s = SDL_LoadBMP_RW(open(), 1));
	row("SDL_LoadBMP(), 320 x 240, 4 bits", c);
	SDL_FreeSurface(s);
	make_bmp(320, 240, 1, 40, 2);
	COLDRUN(c, s = SDL_LoadBMP_RW(open(), 1));
	row("SDL_LoadBMP(), 320 x 240, 1 bit", c);
	SDL_FreeSurface(s);

	/* Les deux chargeurs, avec toutes les fins de ligne possibles */
	for(i = 0; i < 4; i++) {
		static const char* const names[] = {"SDL_LoadBMP(), 1 bit, largeurs de 1 a 70", "SDL_LoadBMP(), 4 bits, largeurs de 1 a 70",
		    "IMG_LoadBMP_RW(), 1 bit, largeurs de 1 a 70", "IMG_LoadBMP_RW(), 4 bits, largeurs de 1 a 70"};
		const char* problem = 0;
		int w, bits = i & 1 ? 4 : 1;
		for(w = 1; w <= 70 && !problem; w++) {
			make_bmp(w, 5, bits, 40, 1 << bits);
			s = i < 2 ? SDL_LoadBMP_RW(open(), 1) : IMG_LoadBMP_RW(open());
			problem = wrong_bmp(s, bits);
			SDL_FreeSurface(s);
		}
		out(2, names[i]);
		result(problem);
	}
	for(i = 0; i < 4; i++) {
		static const char* const names[] = {"IMG_LoadBMP_RW(), 320 x 240, 1 bit", "IMG_LoadBMP_RW(), 320 x 240, 4 bits",
		    "IMG_LoadBMP_RW(), 200 x 150, 4 bits, compresse", "IMG_LoadBMP_RW(), 200 x 150, 8 bits, compresse"};
		static const u8 depths[] = {1, 4, 4, 8};
		if(i < 2)
			make_bmp(320, 240, depths[i], 40, 1 << depths[i]);
		else
			make_rle(200, 150, depths[i]);
		COLDRUN(c, s = IMG_LoadBMP_RW(open()));
		out(2, names[i]);
		result(wrong_bmp(s, depths[i]));
		check("  lectures", calls, 400);
		row(names[i], c);
		SDL_FreeSurface(s);
	}

	make_bmp(101, 80, 8, 40, 256);
	s = SDL_LoadBMP_RW(open(), 1);
	memset(file, 0, sizeof file);
	size = sizeof file;
	COLDRUN(c, SDL_SaveBMP_RW(s, open(), 1));
	SDL_FreeSurface(s);
	i = calls;
	s = SDL_LoadBMP_RW(open(), 1);
	out(2, "SDL_SaveBMP(), 8 bits, puis SDL_LoadBMP()");
	result(wrong_bmp(s, 8));
	check("  ecritures", i, 200);
	row("SDL_SaveBMP(), 101 x 80, 8 bits", c);
	SDL_FreeSurface(s);

	/* En dernier : si SDL écrit après la palette, le mini-firmware le signale à la fin */
	make_bmp(101, 80, 8, 40, 1000);
	s = SDL_LoadBMP_RW(open(), 1);
	out(2, "SDL_LoadBMP(), 1000 couleurs annoncees");
	result(wrong_bmp(s, 8));
	SDL_FreeSurface(s);
}
/* ---- Images abîmées ou peu courantes */
static SDL_Surface* load_bmp(int i) { return i ? IMG_LoadBMP_RW(open()) : SDL_LoadBMP_RW(open(), 1); }
static const char* const loaders[2] = {"SDL_LoadBMP(), ", "IMG_LoadBMP_RW(), "};
static const char* accepted(int at, int value) {
	SDL_Surface* s;
	int i;
	const char* got = 0;
	file[at] = value;
	file[at + 1] = file[at + 2] = file[at + 3] = value >> 8;
	for(i = 0; i < 2; i++)
		if((s = load_bmp(i)) != 0) {
			got = i ? "accepte par IMG_LoadBMP_RW()" : "accepte par SDL_LoadBMP()";
			SDL_FreeSurface(s);
		}
	return got;
}
static void test_odd_bmps(void) {
	static const u32 dark[4] = {0x3FFFFFFF, 0x3FF00000, 512 << 20 | 512 << 10 | 512, 3}, converted[4] = {0xFFFF, 0xF800, 0x8410, 0};
	static const u8 rgb[4][3] = {{255, 255, 255}, {255, 0, 0}, {128, 128, 128}, {0, 0, 0}};
	static const struct {
		u32 pixel, bits, red, green, blue, alpha;
		u8 r, g, b, a;
	} known[] = {{0xFFFF, 16, 0x7C00, 0x3E0, 0x1F, 0x8000, 255, 255, 255, 255}, {0x7FFF, 16, 0x7C00, 0x3E0, 0x1F, 0x8000, 255, 255, 255, 0},
	    {0xBFFFFFFF, 32, 0x3FF00000, 0xFFC00, 0x3FF, 0xC0000000, 255, 255, 255, 170}, {0x29, 8, 0xE0, 0x1C, 3, 0, 36, 73, 85, 255},
	    {0x8421, 16, 0xF000, 0xF00, 0xF0, 0xF, 136, 68, 34, 17}};
	SDL_Surface *s, *screen = SDL_CreateRGBSurface(0, 40, 40, 16, 0xF800, 0x7E0, 0x1F, 0);
	u8 r, g, b, a;
	int i, x, y;
	u32 k;
	make_bmp(16, 16, 8, 40, 256);
	out(2, "BMP de 2 bits par point : refuse"), result(accepted(28, 2));
	make_bmp(16, 16, 8, 40, 256);
	out(2, "BMP de 12 bits par point : refuse"), result(accepted(28, 12));
	make_bmp(16, 16, 8, 40, 256);
	out(2, "BMP de largeur negative : refuse"), result(accepted(18, -16));
	/* IMG_LoadBMP_RW() lit toujours 16 couleurs, car des fichiers en annoncent moins qu'ils n'en ont */
	make_bmp(40, 40, 4, 40, 4);
	out(2, "SDL_LoadBMP(), points au dela de la derniere couleur : noirs");
	if((s = load_bmp(0)) != 0) {
		const char* problem = 0;
		SDL_FillRect(screen, 0, 0x1234);
		SDL_BlitSurface(s, 0, screen, 0);
		for(y = 0; y < 40; y++)
			for(x = 0; x < 40; x++) {
				int n = number(x, y, 4), color = n < 4 ? n * 7 >> 3 << 11 | n * 5 >> 2 << 5 | n * 3 >> 3 : 0;
				if(((Uint16*)((u8*)screen->pixels + y * screen->pitch))[x] != color)
					problem = "couleurs";
			}
		SDL_FreeSurface(s);
		result(problem);
	} else
		result("chargement");
	for(i = 0; i < 2; i++) {
		const char* problem = "chargement";
		make_bmp(4, 1, 32, 40, 0);
		size = 30, put32(3); /* les masques suivent l'en-tête */
		size = 54, put32(0x3FF00000), put32(0xFFC00), put32(0x3FF);
		file[10] = 66;
		for(x = 0; x < 4; x++)
			put32(dark[x]);
		if((s = load_bmp(i)) != 0) {
			problem = 0;
			SDL_BlitSurface(s, 0, screen, 0);
			for(x = 0; x < 4; x++) {
				SDL_GetRGB(((Uint32*)s->pixels)[x], s->format, &r, &g, &b);
				if(r != rgb[x][0] || g != rgb[x][1] || b != rgb[x][2])
					problem = "SDL_GetRGB()";
				else if(((Uint16*)screen->pixels)[x] != converted[x])
					problem = "copie";
			}
			SDL_FreeSurface(s);
		}
		out(2, loaders[i]), out(2, "couleurs de 10 bits"), result(problem);
	}
	out(2, "SDL_GetRGBA(), couleurs de 1, 2, 3, 4 et 10 bits");
	for(k = 0, i = 0; k < sizeof known / sizeof *known; k++) {
		s = SDL_CreateRGBSurface(0, 1, 1, known[k].bits, known[k].red, known[k].green, known[k].blue, known[k].alpha);
		SDL_GetRGBA(known[k].pixel, s->format, &r, &g, &b, &a);
		i |= r != known[k].r || g != known[k].g || b != known[k].b || a != known[k].a;
		SDL_FreeSurface(s);
	}
	result(i ? "valeurs" : 0);
	out(2, "SDL_CreateRGBSurface() d'une taille negative : refuse"), result(SDL_CreateRGBSurface(0, -5, 5, 16, 0, 0, 0, 0) ? "accepte" : 0);
	SDL_FreeSurface(screen);
}
int main(int argc, char** argv) {
	SDL_Init(0);
	test_waves();
	test_adpcm();
	test_odd_bmps();
	test_bmps();
	SDL_Quit();
	return 0;
}
