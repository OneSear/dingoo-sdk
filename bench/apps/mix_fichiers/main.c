/* Fichiers WAV, AIFF et VOC de SDL_mixer, fabriqués en mémoire : coupés, sans données, avec des blocs en plus ; un fichier inconnu est
 * refermé.
 * court.wav (une musique de 9 ms) et coupe.wav (ses 10 premiers octets) sont chargés 30 fois : ils doivent être refermés à chaque fois. */
#include "bench.h"
#include "memoire.h"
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

/* ---- Fichiers VOC (Sound Blaster) : une suite de blocs. Le son vaut 10240 partout, sauf dans les silences. */
enum { BYTE = 211 /* 22222 Hz */, MONO = 53926, STEREO = 59731 /* 22050 Hz */ };
static void voc_block(int type, int length) {
	file[size++] = type;
	le(length, 3);
}
static void voc_sound(int count) {
	voc_block(1, 2 + count), le(BYTE, 1), le(0, 1);
	while(count--)
		file[size++] = 128 + 40;
}
static void voc_sound_16(int count) {
	voc_block(9, 12 + 2 * count), le(22050, 4), le(16, 1), le(1, 1), le(4, 2), le(0, 4);
	while(count--)
		le(40 << 8, 2);
}
static void voc_silence(int count, int rate) { voc_block(3, 3), le(count, 2), le(rate, 1); }
static void voc_start(void) {
	size = 0;
	text("Creative Voice File\x1a"), le(26, 2), le(0x10A, 2), le(0x1129, 2);
}
/* Charge le fichier et compare ce qui sera joué, en 16 bits et stéréo : ses échantillons, dont ceux qui sont muets */
static void voc(const char* what, int expected, int expected_silent) {
	Mix_Chunk* c;
	int i, count = 0, silent = 0, wrong = 0;
	char got[60], wanted[60];
	c = Mix_LoadWAV_RW(open_file(), 1);
	if(c) {
		const short* p = (const short*)c->abuf;
		count = c->alen / 4;
		for(i = 0; i < count; i++)
			if(p[2 * i] == 0 && p[2 * i + 1] == 0)
				silent++;
			else if(p[2 * i] != 40 << 8 || p[2 * i + 1] != 40 << 8)
				wrong++;
		Mix_FreeChunk(c);
	}
	sprintf(got, "%d dont %d muets et %d faux", count, silent, wrong);
	sprintf(wanted, "%d dont %d muets et 0 faux", expected, expected_silent);
	check(what, got, wanted);
	check_int("  source refermee", closed, 1);
}
static void test_voc(void) {
	int i;
	voc_start(), voc_sound(1000), file[size++] = 0; /* fin des blocs, souvent absente */
	voc("son VOC", 1000, 0);
	voc_start(), voc_sound(500), voc_block(2, 300);
	for(i = 0; i < 300; i++)
		file[size++] = 128 + 40;
	voc("VOC, suite dans un second bloc", 800, 0);
	voc_start(), voc_sound(500), voc_sound(0), voc_sound(400);
	voc("VOC, bloc vide au milieu", 900, 0);
	voc_start(), voc_block(5, 3), text("oui"), voc_block(4, 2), le(1, 2), voc_sound(500), voc_block(4, 2), le(2, 2), voc_sound(300);
	voc("VOC, texte et marqueurs", 800, 0);
	voc_start(), voc_sound(500), voc_silence(200, BYTE), voc_sound(300);
	voc("VOC, silence", 1000, 200);
	voc_start(), voc_sound(500), voc_silence(200, 166 /* 11111 Hz */), voc_sound(300);
	voc("VOC, silence compte a une autre frequence", 1200, 400);
	voc_start(), voc_sound_16(500);
	voc("VOC de 16 bits", 500, 0);
	voc_start(), voc_sound_16(500), voc_silence(111, BYTE), voc_sound_16(300);
	voc("VOC de 16 bits, silence", 910, 110);
	voc_start(), voc_silence(100, BYTE);
	voc("VOC, un silence seulement", 100, 100);
	voc_start(), voc_sound(1000), size -= 600;
	voc("VOC coupe", 400, 0);
	voc_start();
	voc("VOC sans son", 0, 0);
	voc_start(), voc_block(8, 4), le(STEREO, 2), le(0, 1), le(1, 1), voc_sound(1000);
	voc("VOC stereo, bloc 8", 500, 0);
	/* Ce fichier plantait : division par zero */
	voc_start(), voc_block(8, 4), le(MONO, 2), le(0, 1), le(0, 1), voc_sound(1000);
	voc("VOC mono, bloc 8", 1000, 0);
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

/* Mémoire et temps pour charger un son de 32 Ko : seul celui dont la fréquence est la moitié de celle du mélange doit grandir */
static void sounds(void) {
	static const struct {
		const char* name;
		int rate, voices, bits, expected;
	} kinds[] = {{"son de 22 kHz, stereo, 16 bits, deja au format du melange", 22050, 2, 16, 32768},
	    {"son de 44 kHz, stereo, 16 bits", 44100, 2, 16, 16384}, {"son de 44 kHz, mono, 16 bits", 44100, 1, 16, 32768},
	    {"son de 11 kHz, mono, 8 bits", 11025, 1, 8, 8 * 32768}};
	static u8 big[44 + 32768];
	u32 i, k, before, start;
	for(i = 0; i < 4; i++) {
		int frame = kinds[i].voices * kinds[i].bits / 8;
		Mix_Chunk* c;
		size = 0;
		text("RIFF"), le(36 + 32768, 4), text("WAVEfmt "), le(16, 4), le(1, 2), le(kinds[i].voices, 2), le(kinds[i].rate, 4);
		le(kinds[i].rate * frame, 4), le(frame, 2), le(kinds[i].bits, 2), text("data"), le(32768, 4);
		memcpy(big, file, 44);
		for(k = 0; k < 32768; k++)
			big[44 + k] = k * 7 ^ k >> 5;
		before = memory();
		start = CYC();
		c = Mix_LoadWAV_RW(SDL_RWFromMem(big, sizeof big), 1);
		start = CYC() - start;
		out(2, kinds[i].name), out(2, " :\n");
		row("   duree du chargement", start);
		row("   memoire (octets)", memory() - before - sizeof(Mix_Chunk));
		check_int("   octets a jouer", c->alen, kinds[i].expected);
		out(2, "   somme : "), outx(2, crc(c->abuf, c->alen)), out(2, "\n");
		Mix_FreeChunk(c);
	}
}

int main(int argc, char** argv) {
	Mix_Chunk* c;
	int i;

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
	/* SDL ne sait pas convertir 3 voies : elle jouait un bruit */
	make_aiff(THREE);
	c = Mix_LoadWAV_RW(open_file(), 1);
	check("son AIFF de 3 voies", c ? "accepte" : "refus", "refus");
	check_int("  source refermee", closed, 1);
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
	test_voc();
	sounds();
	check_int("programme exterieur pour la musique : refuse", Mix_SetMusicCMD("mpg123"), -1);
	check_int("  aucun : accepte", Mix_SetMusicCMD(NULL), 0);
	Mix_CloseAudio();
	SDL_Quit();
	return 0;
}
