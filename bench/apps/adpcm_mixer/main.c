/* Musique ADPCM de SDL_mixer, avec de vrais fichiers faits par ffmpeg (mono, blocs de 1 024 octets) et par SoX (stéréo, blocs
 * de 512). Elle est lue bloc par bloc : ce qui sort doit être la même chose qu'avec le même son en 16 bits, à toutes les
 * fréquences et tailles de tampon, avec des répétitions. Puis des fichiers abîmés ou qu'on ne peut plus lire. */
#include "bench.h"
#include <SDL.h>
#include <SDL_mixer.h>
#include <sml/adpcm.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define TAKE 60000
static char line[200];
static u8 file[16000], plain[16 + 24 + 8 + 13230 * 4 + 64];
static u32 file_size, plain_size;
static int block, channels;
static Sint16 sound[2][TAKE];
static volatile int taken, into;

static void check(const char* what, int got, int good) {
	if(got == good)
		sprintf(line, "%s : ok\n", what);
	else
		sprintf(line, "%s : FAUX (obtenu %d, attendu %d)\n", what, got, good);
	out(2, line);
}
/* Garde ce qui sort, à partir du premier tampon qui n'est pas vide */
static void after_mix(void* data, Uint8* stream, int len) {
	int i;
	for(i = 0; taken == 0 && i < len && !stream[i]; i++);
	if(taken == 0 && i == len)
		return;
	len = len / 2 < TAKE - taken ? len / 2 : TAKE - taken;
	memcpy(&sound[into][taken], stream, len * 2);
	taken += len;
}
static u32 get(const u8* p, int n) {
	u32 v = 0;
	while(n--)
		v = v << 8 | p[n];
	return v;
}
static void put(u8* p, u32 v, int n) {
	for(; n; n--, v >>= 8)
		*p++ = v;
}
static u8* chunk(const char* name) {
	u32 at = 12;
	while(at < file_size && memcmp(file + at, name, 4))
		at += 8 + get(file + at + 4, 4) + (get(file + at + 4, 4) & 1);
	return file + at + 8;
}
/* Lit un fichier et en fait un autre en 16 bits, dans plain[] */
static void read_file(const char* name) {
	static int32_t table[ADPCM_TABLE_SIZE];
	FILE* f = fopen(name, "rb");
	u8 *format, *data;
	u32 count, i, per_block, head;
	adpcm_channel_t state[2];
	file_size = fread(file, 1, sizeof file, f);
	fclose(f);
	format = chunk("fmt ");
	data = chunk("data");
	count = get(chunk("fact"), 4);
	channels = get(format + 2, 2);
	block = get(format + 12, 2);
	head = 4 * channels;
	per_block = adpcm_sample_count(block, block, channels);
	adpcm_table_init(table);
	for(i = 0; i < count; i += per_block, data += block) {
		static Sint16 pcm[5000];
		u32 n = count - i < per_block ? count - i : per_block;
		adpcm_block_begin(state, pcm, data, channels);
		adpcm_decode(table, state, pcm + channels, data + head, block - head, channels);
		memcpy(plain + 44 + i * channels * 2, pcm, n * channels * 2);
	}
	count *= channels * 2;
	memcpy(plain, "RIFF    WAVEfmt ", 16);
	put(plain + 4, 36 + count, 4);
	put(plain + 16, 16, 4);
	put(plain + 20, 1, 2);
	put(plain + 22, channels, 2);
	put(plain + 24, get(format + 4, 4), 4);
	put(plain + 28, get(format + 4, 4) * channels * 2, 4);
	put(plain + 32, channels * 2, 2);
	put(plain + 34, 16, 2);
	memcpy(plain + 36, "data", 4);
	put(plain + 40, count, 4);
	plain_size = 44 + count;
}
static int play(Mix_Music* music, int loops, int where) {
	memset(sound[where], 0, sizeof sound[where]);
	into = where;
	taken = 0;
	if(!music || Mix_PlayMusic(music, loops) < 0)
		return -1;
	while(taken < TAKE && Mix_PlayingMusic())
		SDL_Delay(20);
	Mix_HaltMusic();
	return taken;
}
static void compare(const char* name, int rate, int sides, int frames) {
	static const char* const how[3] = {"une fois", "trois fois", "sans fin"};
	static const int loops[3] = {1, 3, -1};
	Mix_Music *music[2];
	int i, k;
	read_file(name);
	Mix_OpenAudio(rate, AUDIO_S16SYS, sides, frames);
	Mix_SetPostMix(after_mix, NULL);
	music[0] = Mix_LoadMUS_RW(SDL_RWFromMem(plain, plain_size));
	music[1] = Mix_LoadMUS(name);
	for(i = 0; i < 3; i++) {
		int n[2], wrong = 0, loud = 0;
		n[0] = play(music[0], loops[i], 0);
		n[1] = play(music[1], loops[i], 1);
		for(k = 0; k < TAKE; k++) {
			wrong += sound[0][k] != sound[1][k];
			loud += sound[0][k] != 0;
		}
		/* le silence qui suit la fin du son dépend du moment où l'application la remarque : seul ce qui s'entend est compté */
		sprintf(line, "%s, sortie %d Hz %s, tampon de %d, %s : %d valeurs non nulles, ", name, rate,
		        sides == 1 ? "mono" : "stereo", frames, how[i], loud);
		out(2, line);
		check(n[0] < 0 || n[1] < 0 ? "REFUSE" : loud < 1000 ? "SILENCE" : "fausses", wrong, 0);
	}
	Mix_FreeMusic(music[0]);
	Mix_FreeMusic(music[1]);
	Mix_CloseAudio();
}
/* À demi-volume, la musique est lue puis mélangée par morceaux : en 16 bits, un bloc aussi grand que le tampon de 32 768
 * échantillons, ou que le reste de ce son de 100 000 octets, dépasserait la pile de la tâche du son, qui a 64 Ko. */
static void half_volume(const char* name) {
	static const int frames[] = {333, 4096, 32768};
	static u8 large[44 + 100000];
	const Sint16* good = (const Sint16*)(large + 44);
	int f, k, i;
	read_file(name);
	memcpy(large, plain, plain_size);
	memcpy(large + plain_size, plain + 44, sizeof large - plain_size);
	put(large + 40, sizeof large - 44, 4);
	for(f = 0; f < 3; f++) {
		Mix_OpenAudio(44100, AUDIO_S16SYS, 2, frames[f]);
		Mix_SetPostMix(after_mix, NULL);
		Mix_VolumeMusic(MIX_MAX_VOLUME / 2);
		for(k = 0; k < 2; k++) {
			Mix_Music* music = k ? Mix_LoadMUS(name) : Mix_LoadMUS_RW(SDL_RWFromMem(large, sizeof large));
			int wrong = 0, n = play(music, 1, 0), count = (k ? plain_size - 44 : sizeof large - 44) / 2;
			for(i = 0; i < TAKE; i++)
				wrong += sound[0][i] != (i < count ? good[i] / 2 : 0);
			sprintf(line, "%s, %s, a demi-volume, tampon de %d : ", name, k ? "ADPCM" : "16 bits", frames[f]);
			out(2, line);
			check(n < count ? "REFUSE" : "valeurs fausses", wrong, 0);
			Mix_FreeMusic(music);
		}
		Mix_CloseAudio();
	}
}
/* Un fichier modifié : le nombre de valeurs jouées, ou -1 s'il est refusé. Un tampon vide de plus peut s'y ajouter à la fin. */
static int damaged(int size) {
	Mix_Music* music = Mix_LoadMUS_RW(SDL_RWFromMem(file, size));
	int n = music ? play(music, 1, 0) : -1;
	Mix_FreeMusic(music);
	return n;
}
/* Joue-t-il les premiers échantillons du son, et rien d'autre ? Renvoie le nombre de valeurs fausses, ou -1 s'il est refusé. */
static int cut(int size, int samples) {
	const Sint16* good = (const Sint16*)(plain + 44);
	int i, wrong = 0, n = damaged(size);
	for(i = 0; i < TAKE; i++)
		wrong += sound[0][i] != (i < samples * 2 ? good[i] : 0);
	return n < 0 ? -1 : wrong;
}
/* Une carte qui ne répond plus après un certain nombre d'octets */
static int left_to_read;
static int (*real_read)(SDL_RWops*, void*, int, int);
static int broken_read(SDL_RWops* rw, void* to, int size, int n) {
	left_to_read -= size * n;
	return left_to_read < 0 ? 0 : real_read(rw, to, size, n);
}
static void errors(void) {
	int i, n, data, whole, samples;
	u8* format;
	read_file("sox.wav");
	format = chunk("fmt ");
	data = chunk("data") - file;
	samples = get(chunk("fact"), 4);
	Mix_OpenAudio(44100, AUDIO_S16SYS, 2, 500);
	Mix_SetPostMix(after_mix, NULL);
	whole = samples * 2;
	check("fichier entier : valeurs fausses", cut(file_size, samples), 0);
	check("coupe apres 5 blocs et 100 octets : valeurs fausses", cut(data + 5 * block + 100, 5 * (block - 7) + 89), 0);
	check("coupe au debut des donnees : refuse", damaged(data + 3), -1);
	put(chunk("fact"), 1000, 4);
	check("bloc fact de 1 000 echantillons : valeurs fausses", cut(file_size, 1000), 0);
	put(chunk("fact"), 0, 4);
	check("bloc fact a zero : tout est joue", damaged(file_size) >= whole, 1);
	put(chunk("fact"), 0xffffffff, 4);
	check("bloc fact trop grand : tout est joue", damaged(file_size) >= whole, 1);
	put(chunk("fact"), samples, 4);
	for(i = 0; i < 6; i++) {
		static const struct {
			const char* name;
			int at, bytes, value;
		} t[6] = {{"blocs de 0 octet", 12, 2, 0},   {"blocs de 7 octets", 12, 2, 7},     {"blocs de 12 octets", 12, 2, 12},
		          {"3 bits", 14, 2, 3},             {"3 voies", 2, 2, 3},                {"ADPCM de Microsoft", 0, 2, 2}};
		u32 old = get(format + t[i].at, t[i].bytes);
		put(format + t[i].at, t[i].value, t[i].bytes);
		sprintf(line, "%s : ", t[i].name);
		out(2, line);
		check("refuse", damaged(file_size), -1);
		put(format + t[i].at, old, t[i].bytes);
	}
	for(i = n = 0; i < 40; i++) {
		int k;
		read_file("sox.wav");
		for(k = 0; k < 200; k++)
			file[data + rnd() % (file_size - data)] = rnd() >> 8;
		k = damaged(file_size);
		n += k >= whole && k <= whole + 2000;
	}
	check("200 octets faux dans les donnees, 40 fichiers : joues en entier", n, 40);
	{
		SDL_RWops* rw = SDL_RWFromFile("sox.wav", "rb");
		Mix_Music* music;
		real_read = rw->read;
		rw->read = broken_read;
		left_to_read = data + 10 * block;
		music = Mix_LoadMUS_RW(rw);
		n = play(music, 1, 0);
		check("carte retiree apres 10 blocs : la musique s'arrete", n > 0 && n < whole - 1000, 1);
		n = play(music, -1, 0);
		check("  et ne repart pas sans fin", n < whole - 1000, 1);
		Mix_FreeMusic(music);
		SDL_RWclose(rw);
	}
	Mix_CloseAudio();
}
/* Durée de la lecture et du décodage, sans la carte : la seconde de musique qui suit les premiers tampons */
extern int WAVStream_PlaySome(void* wave, Uint8* stream, int len); /* wave : deuxième membre d'une musique */
static void speed(const char* name, int rate, int sides, const char* note) {
	Mix_Music* music;
	int kind, i;
	read_file(name);
	Mix_OpenAudio(rate, AUDIO_S16SYS, sides, 2048);
	for(kind = 0; kind < 2; kind++) {
		u32 t, total = 0;
		music = kind ? Mix_LoadMUS(name) : Mix_LoadMUS_RW(SDL_RWFromMem(plain, plain_size));
		Mix_PlayMusic(music, -1);
		SDL_LockAudio();
		for(i = 0; i < 5; i++) {
			memset(sound[0], 0, sizeof sound[0]);
			COLDRUN(t, WAVStream_PlaySome(((void**)music)[1], (Uint8*)sound[0], 1000 * sides * 2));
			total += t;
		}
		SDL_UnlockAudio();
		sprintf(line, "%s, %s%s, 1 000 echantillons", name, kind ? "ADPCM" : "16 bits", note);
		row(line, total / 5);
		Mix_HaltMusic();
		Mix_FreeMusic(music);
	}
	Mix_CloseAudio();
}
int main(int argc, char** argv) {
	SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
	compare("ffmpeg.wav", 22050, 1, 512);
	compare("ffmpeg.wav", 44100, 2, 1000);
	compare("sox.wav", 44100, 2, 4096);
	compare("sox.wav", 44100, 2, 333);
	compare("sox.wav", 11025, 1, 512);
	half_volume("sox.wav");
	errors();
	speed("ffmpeg.wav", 22050, 1, "");
	speed("sox.wav", 44100, 2, "");
	speed("ffmpeg.wav", 44100, 2, ", convertis en 44 100 Hz stereo");
	speed("sox.wav", 22050, 1, ", convertis en 22 050 Hz mono");
	SDL_Quit();
	return 0;
}
