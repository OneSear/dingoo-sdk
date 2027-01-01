/* Programme qui se passe de MikMod, de Tremor, de libpng et des images RLE de SDL par les quatre définitions ci-dessous : les
 * bibliothèques ne sont pas dans le programme, les fichiers qui en ont besoin sont refusés et refermés, et le reste marche toujours. */
#define SDL_WITHOUT_RLE
#define MIX_WITHOUT_MOD
#define MIX_WITHOUT_OGG
#define IMG_WITHOUT_PNG
#include "bench.h"
#include "memoire.h"
#include <SDL.h>
#include <SDL_image.h>
#include <SDL_mixer.h>
#include <string.h>

/* Une fonction de chaque bibliothèque : son adresse est nulle si elle n'est pas dans le programme */
extern int MikMod_Init(char*) __attribute__((weak));
extern int ov_open_callbacks(void) __attribute__((weak));
extern int png_read_info(void) __attribute__((weak));
extern int inflate(void) __attribute__((weak));

#define FRAMES 2205 /* 0,1 s */
static u8 file[44 + 2 * FRAMES];
static int closed;
static volatile int peak;

static void check(const char* what, int ok) {
	out(2, what);
	out(2, ok ? " : ok\n" : " : FAUX\n");
}
static void check_error(const char* what, int ok, const char* got, const char* expected) {
	ok = ok && strcmp(got, expected) == 0;
	check(what, ok);
	if(!ok)
		out(2, "  "), out(2, got), out(2, "\n");
}

static int SDLCALL count_close(SDL_RWops* rw) {
	closed++;
	SDL_FreeRW(rw);
	return 0;
}
static SDL_RWops* source(const void* data, int size) {
	SDL_RWops* rw = SDL_RWFromConstMem(data, size);
	rw->close = count_close;
	closed = 0;
	return rw;
}
static void le(u8* p, u32 v, int n) {
	for(; n--; v >>= 8)
		*p++ = v;
}
static void after_mix(void* data, Uint8* stream, int len) {
	const short* p = (const short*)stream;
	int i;
	for(i = 0; i < len / 2; i++)
		if(p[i] > peak)
			peak = p[i];
}

static void sounds(void) {
	static const u8 ogg[64] = "OggS", other[64] = "ceci n'est pas une musique";
	Mix_Music* m;
	Mix_Chunk* c;
	SDL_RWops* rw;
	int i, n;

	SDL_SetError("");
	n = Mix_Init(MIX_INIT_MOD | MIX_INIT_OGG);
	check_error("Mix_Init() dit que MOD et OGG manquent", n == 0, Mix_GetError(), "Mixer not built with support for this format");
	check("Mix_OpenAudio()", Mix_OpenAudio(22050, AUDIO_S16SYS, 2, 1024) == 0);
	check("un seul genre de musique, WAVE", Mix_GetNumMusicDecoders() == 1 && strcmp(Mix_GetMusicDecoder(0), "WAVE") == 0);
	for(i = n = 0; i < Mix_GetNumChunkDecoders(); i++)
		n += strcmp(Mix_GetChunkDecoder(i), "OGG") == 0;
	check("pas de sons OGG", Mix_GetNumChunkDecoders() > 0 && n == 0);
	SDL_SetError("");
	rw = source(ogg, sizeof ogg);
	m = Mix_LoadMUS_RW(rw);
	check_error("musique OGG refusee", m == NULL && closed == 0, Mix_GetError(), "Unrecognized music format");
	SDL_RWclose(rw);
	SDL_SetError("");
	m = Mix_LoadMUSType_RW(source(other, sizeof other), MUS_NONE, 1);
	check_error("musique MOD refusee", m == NULL && closed == 1, Mix_GetError(), "Unrecognized music format");
	SDL_SetError("");
	c = Mix_LoadWAV_RW(source(ogg, sizeof ogg), 1);
	check_error("son OGG refuse", c == NULL && closed == 1, Mix_GetError(), "Unrecognized sound file type");

	memcpy(file, "RIFF....WAVEfmt ", 16);
	le(file + 4, 36 + 2 * FRAMES, 4);
	le(file + 16, 16, 4), le(file + 20, 1, 2), le(file + 22, 1, 2), le(file + 24, 22050, 4);
	le(file + 28, 2 * 22050, 4), le(file + 32, 2, 2), le(file + 34, 16, 2);
	memcpy(file + 36, "data", 4), le(file + 40, 2 * FRAMES, 4);
	for(i = 0; i < FRAMES; i++)
		le(file + 44 + 2 * i, 10000, 2);
	Mix_SetPostMix(after_mix, NULL);
	m = Mix_LoadMUSType_RW(source(file, sizeof file), MUS_NONE, 1);
	check("musique WAV chargee", m && Mix_GetMusicType(m) == MUS_WAV && closed == 0);
	check("  jouee", Mix_PlayMusic(m, 0) == 0);
	SDL_Delay(500);
	check("  entendue, puis finie", peak == 10000 && !Mix_PlayingMusic());
	check("  un WAV ne sait pas changer de place", Mix_FadeInMusicPos(m, 0, 0, 1.0) < 0 && !Mix_PlayingMusic());
	Mix_FreeMusic(m);
	check("  refermee", closed == 1);
	c = Mix_LoadWAV_RW(source(file, sizeof file), 1);
	check("son WAV charge", c && c->alen == 4 * FRAMES && closed == 1);
	Mix_FreeChunk(c);
	Mix_CloseAudio();
}

static void images(void) {
	static const u8 png[64] = "\x89PNG\r\n\x1a\n", tga[18 + 6] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 1, 0, 24, 0, 1, 2, 3, 4, 5, 6};
	SDL_Surface* s;
	check("IMG_Init() dit que PNG manque", IMG_Init(IMG_INIT_PNG) == 0);
	SDL_SetError("");
	s = IMG_Load_RW(source(png, sizeof png), 1);
	check_error("image PNG refusee", s == NULL && closed == 1, IMG_GetError(), "Unsupported image format");
	s = IMG_LoadTyped_RW(source(tga, sizeof tga), 1, "TGA");
	check("image TGA chargee", s && s->w == 2 && s->h == 1 && ((u8*)s->pixels)[4] == 5 && closed == 1);
	SDL_FreeSurface(s);
}

/* SDL_RLEACCEL demandé : l'image n'est pas mise par suites, et est bien dessinée */
static void sprites(void) {
	static const u32 argb[4] = {0xffff0000, 0x00ffffff, 0x8000ff00, 0xff0000ff};
	SDL_Surface *s = SDL_CreateRGBSurface(0, 4, 1, 16, 0xf800, 0x7e0, 0x1f, 0), *d = SDL_CreateRGBSurface(0, 4, 1, 16, 0xf800, 0x7e0, 0x1f, 0);
	SDL_Surface *t = SDL_CreateRGBSurface(0, 4, 1, 32, 0xff0000, 0xff00, 0xff, 0xff000000);
	u16 *p = s->pixels, *q = d->pixels;
	int i;
	for(i = 0; i < 4; i++) p[i] = i * 0x111, q[i] = 0x1234;
	check("SDL_SetColorKey() avec SDL_RLEACCEL", SDL_SetColorKey(s, SDL_SRCCOLORKEY | SDL_RLEACCEL, 0x111) == 0);
	check("  dessinee", SDL_BlitSurface(s, NULL, d, NULL) == 0 && q[0] == 0 && q[1] == 0x1234 && q[2] == 0x222 && q[3] == 0x333);
	check("  reste une image ordinaire", !(s->flags & SDL_RLEACCEL) && s->pixels == p);
	memcpy(t->pixels, argb, sizeof argb);
	for(i = 0; i < 4; i++) q[i] = 0;
	check("SDL_SetAlpha() avec SDL_RLEACCEL", SDL_SetAlpha(t, SDL_SRCALPHA | SDL_RLEACCEL, 0) == 0);
	check("  dessinee", SDL_BlitSurface(t, NULL, d, NULL) == 0 && q[0] == 0xf800 && q[1] == 0 && q[2] > 0x3c0 && q[2] < 0x440 && q[3] == 0x1f);
	check("  reste une image ordinaire", !(t->flags & SDL_RLEACCEL) && !memcmp(t->pixels, argb, sizeof argb));
	SDL_FreeSurface(s), SDL_FreeSurface(d), SDL_FreeSurface(t);
}

int main(int argc, char** argv) {
	u32 before;
	check("MikMod n'est pas dans le programme", !MikMod_Init);
	check("Tremor n'est pas dans le programme", !ov_open_callbacks);
	check("libpng n'est pas dans le programme", !png_read_info);
	check("zlib n'est pas dans le programme", !inflate);
	SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
	SDL_Quit();
	before = memory();
	SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
	sounds();
	images();
	sprites();
	SDL_Quit();
	check("memoire rendue", memory() == before);
	return 0;
}
