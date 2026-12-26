/* Fichiers WAV et AIFF de SDL_mixer, fabriqués en mémoire : coupés, sans données, avec des blocs en plus ; un fichier inconnu est refermé.
 * court.wav (une musique de 9 ms) et coupe.wav (ses 10 premiers octets) sont chargés 30 fois : ils doivent être refermés à chaque fois. */
#include "bench.h"
#include <SDL.h>
#include <SDL_mixer.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAMES 2205 /* 0,1 s */
enum { LIST = 1, JUNK = 2, NO_DATA = 4, CUT = 8, STREAM = 16, THREE = 32 /* voies */ };

static u8 file[2 * FRAMES * 2 + 200];
static int size, pos;
static int loading, reads, closed;
static jmp_buf escape;
static volatile int peak;

/* Lecture du fichier en mémoire. Une bibliothèque qui lit sans fin est arrêtée après 1000 lectures. */
static int SDLCALL file_seek(SDL_RWops* rw, int offset, int whence) {
	int p = offset + (whence == RW_SEEK_CUR ? pos : whence == RW_SEEK_END ? size : 0);
	if(p < 0)
		return -1;
	return pos = p;
}
static int SDLCALL file_read(SDL_RWops* rw, void* dst, int length, int count) {
	int n = length * count, left = size > pos ? size - pos : 0;
	if(loading && ++reads > 1000)
		longjmp(escape, 1);
	if(n > left)
		n = left;
	memcpy(dst, file + pos, n);
	pos += n;
	return length ? n / length : 0;
}
static int SDLCALL file_close(SDL_RWops* rw) {
	closed++;
	SDL_FreeRW(rw);
	return 0;
}
static SDL_RWops* open_file(void) {
	SDL_RWops* rw = SDL_AllocRW();
	rw->seek = file_seek;
	rw->read = file_read;
	rw->write = NULL;
	rw->close = file_close;
	pos = reads = closed = 0;
	return rw;
}

static void text(const char* s) {
	while(*s)
		file[size++] = *s++;
}
static void le(u32 v, int n) {
	for(; n--; v >>= 8)
		file[size++] = v;
}
static void be(u32 v, int n) {
	while(n--)
		file[size++] = v >> 8 * n;
}

static void make_wav(int flags) {
	int i;
	size = 0;
	text("RIFF");
	le(36 + 4 * FRAMES, 4);
	text("WAVE");
	if(flags & JUNK) {
		text("JUNK");
		le(28, 4);
		for(i = 0; i < 28; i++)
			le(0, 1);
	}
	text("fmt ");
	le(16, 4);
	le(1, 2);
	le(2, 2);
	le(22050, 4);
	le(4 * 22050, 4);
	le(4, 2);
	le(16, 2);
	if(flags & LIST) {
		text("LIST");
		le(5, 4);
		text("titre");
		le(0, 1);
	}
	if(flags & NO_DATA)
		return;
	text("data");
	le(flags & STREAM ? 0xffffffff : flags & CUT ? 3 * 4 * FRAMES : 4 * FRAMES, 4);
	for(i = 0; i < 2 * FRAMES; i++)
		le(10000, 2);
}

static void make_aiff(int flags) {
	int i, n = flags & CUT ? 3 * FRAMES : flags & THREE ? FRAMES * 4 / 6 : FRAMES;
	size = 0;
	text("FORM");
	be(46 + 4 * n, 4);
	text("AIFF");
	if(flags & LIST) {
		text("NAME");
		be(5, 4);
		text("titre");
		be(0, 1);
	}
	text("COMM");
	be(18, 4);
	be(flags & THREE ? 3 : 2, 2);
	be(n, 4);
	be(16, 2);
	be(0x400dac44, 4); /* 22050 en virgule flottante sur 80 bits */
	be(0, 4);
	be(0, 2);
	if(flags & NO_DATA)
		return;
	text("SSND");
	be(8 + 4 * n, 4);
	be(0, 4);
	be(0, 4);
	for(i = 0; i < 2 * FRAMES; i++)
		be(10000, 2);
}

static void check(const char* what, const char* got, const char* expected) {
	char t[200];
	if(strcmp(got, expected) == 0)
		sprintf(t, "%s : ok\n", what);
	else
		sprintf(t, "%s : FAUX (obtenu %s, attendu %s)\n", what, got, expected);
	out(2, t);
}
static void check_int(const char* what, int got, int expected) {
	char g[16], e[16];
	sprintf(g, "%d", got);
	sprintf(e, "%d", expected);
	check(what, g, e);
}

static void after_mix(void* data, Uint8* stream, int len) {
	const short* p = (const short*)stream;
	int i;
	for(i = 0; i < len / 2; i++)
		if(abs(p[i]) > peak)
			peak = abs(p[i]);
}

/* Charge le fichier en mémoire comme musique, puis la joue une fois : elle doit être finie après 0,5 s */
static void play(const char* what, const char* expected) {
	static char got[60];
	Mix_Music* m;
	if(setjmp(escape) == 0) {
		loading = 1;
		m = Mix_LoadMUS_RW(open_file());
		loading = 0;
		if(m) {
			peak = 0;
			Mix_PlayMusic(m, 0);
			SDL_Delay(500);
			sprintf(got, "%d, %s", peak, Mix_PlayingMusic() ? "sans fin" : "finie");
			Mix_FreeMusic(m);
		} else
			strcpy(got, "refus");
	} else {
		loading = 0;
		strcpy(got, "chargement sans fin");
	}
	check(what, got, expected);
}

static int load_30(const char* name) {
	int i, n = 0;
	for(i = 0; i < 30; i++) {
		Mix_Music* m = Mix_LoadMUS(name);
		if(m) {
			n++;
			Mix_FreeMusic(m);
		}
	}
	return n;
}

int main(int argc, char** argv) {
	Mix_Chunk* c;
	int i, after = 0;

	SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
	Mix_OpenAudio(22050, AUDIO_S16SYS, 2, 1024);
	Mix_SetPostMix(after_mix, NULL);

	make_wav(0);
	play("musique WAV", "10000, finie");
	make_wav(CUT);
	play("musique WAV coupee", "10000, finie");
	make_wav(LIST);
	play("musique WAV, bloc de 5 octets", "10000, finie");
	make_wav(STREAM);
	play("musique WAV, longueur inconnue", "10000, finie");
	make_wav(NO_DATA);
	play("musique WAV sans donnees", "refus");
	make_aiff(0);
	play("musique AIFF", "10000, finie");
	make_aiff(CUT);
	play("musique AIFF coupee", "10000, finie");
	make_aiff(LIST);
	play("musique AIFF, bloc de 5 octets", "10000, finie");
	make_aiff(NO_DATA);
	play("musique AIFF sans donnees", "refus");

	/* Sons : la source est refermée dans tous les cas */
	make_aiff(LIST);
	c = Mix_LoadWAV_RW(open_file(), 1);
	check_int("son AIFF : octets", c ? c->alen : -1, 4 * FRAMES);
	check_int("  source refermee", closed, 1);
	Mix_FreeChunk(c);
	make_aiff(CUT);
	c = Mix_LoadWAV_RW(open_file(), 1);
	check("son AIFF coupe", c ? "accepte" : "refus", "refus");
	check_int("  source refermee", closed, 1);
	make_aiff(THREE);
	c = Mix_LoadWAV_RW(open_file(), 1);
	for(i = 0; i < 4; i++)
		after += c->abuf[c->alen + i] == (i & 1 ? 10000 & 255 : 10000 >> 8);
	check_int("son AIFF de 3 voies : octets ecrits apres son tampon", after, 0);
	Mix_FreeChunk(c);
	size = 0;
	text("ce n'est pas un son");
	c = Mix_LoadWAV_RW(open_file(), 1);
	check("fichier inconnu", c ? "accepte" : "refus", "refus");
	check_int("  source refermee", closed, 1);

	/* Pro Tools, Reaper et Logic mettent un bloc JUNK ou bext avant le format */
	make_wav(JUNK);
	play("musique WAV, bloc JUNK avant le format", "10000, finie");

	/* 30 chargements */
	check_int("court.wav charge et libere 30 fois", load_30("court.wav"), 30);
	load_30("coupe.wav");
	check_int("coupe.wav refuse 30 fois, puis court.wav 30 fois", load_30("court.wav"), 30);
	Mix_CloseAudio();
	SDL_Quit();
	return 0;
}
