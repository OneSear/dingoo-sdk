/* Musique de SDL_mixer : fondu plus court qu'un tampon, fondu pendant une répétition ou une pause, position et reprise d'un fichier OGG
 * (marches.ogg : 5 s, de plus en plus fort à chaque seconde). À la fin : fondu de fin pendant un fondu de début très court. */
#include "bench.h"
#include <SDL.h>
#include <SDL_mixer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAMES 3000 /* un tampon : 136 ms, qui ne tombe pas juste avec les blocs du fichier OGG */

static struct {
	char riff[4];
	u32 size;
	char wave[4], fmt[4];
	u32 fmt_size;
	u16 format, channels;
	u32 rate, bytes;
	u16 align, bits;
	char data[4];
	u32 data_size;
	short samples[4 * FRAMES];
} wav; /* deux tampons, tous les échantillons à 10000 */

static volatile int level;   /* valeur la plus forte du dernier tampon */
static volatile int first;   /* celle du premier tampon depuis « first = -1 » */
static volatile int previous, louder; /* tampons plus forts que le précédent */
static volatile int waiting;

static void check(const char* what, int got, int min, int max) {
	char t[200];
	if(got >= min && got <= max)
		sprintf(t, "%s : ok\n", what);
	else if(min == max)
		sprintf(t, "%s : FAUX (obtenu %d, attendu %d)\n", what, got, min);
	else
		sprintf(t, "%s : FAUX (obtenu %d, attendu %d a %d)\n", what, got, min, max);
	out(2, t);
}

static void after_mix(void* data, Uint8* stream, int len) {
	const short* p = (const short*)stream;
	int i, m = 0;
	for(i = 0; i < len / 2; i++)
		if(abs(p[i]) > m)
			m = abs(p[i]);
	level = m;
	if(first < 0)
		first = m;
	if(m > previous)
		louder++;
	previous = m;
	/* Une fonction qui attend la fin d'un fondu pendant une pause n'en sort jamais : fin de la pause après 4 s */
	if(waiting && ++waiting > 30) {
		waiting = 0;
		Mix_ResumeMusic();
	}
}

int main(int argc, char** argv) {
	Mix_Music *music, *other;
	int i, again = 0;
	u32 t;

	memcpy(&wav, "RIFF    WAVEfmt ", 16);
	memcpy(wav.data, "data", 4);
	wav.size = sizeof(wav) - 8;
	wav.fmt_size = 16;
	wav.format = 1;
	wav.channels = 2;
	wav.rate = 22050;
	wav.bytes = 4 * 22050;
	wav.align = 4;
	wav.bits = 16;
	wav.data_size = sizeof(wav.samples);
	for(i = 0; i < 4 * FRAMES; i++)
		wav.samples[i] = 10000;
	SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
	Mix_OpenAudio(22050, AUDIO_S16SYS, 2, FRAMES);
	Mix_SetPostMix(after_mix, NULL);
	music = Mix_LoadMUS_RW(SDL_RWFromMem(&wav, sizeof(wav)));
	other = Mix_LoadMUS("marches.ogg");
	if(!music || !other)
		out(2, "chargement des musiques : FAUX\n");

	/* Fondus */
	Mix_FadeInMusic(other, 0, 50);
	SDL_Delay(800);
	check("fondu de debut de 50 ms : niveau apres 0,8 s", level, 3000, 5000);
	Mix_PlayMusic(music, -1);
	SDL_Delay(1000);
	Mix_FadeOutMusic(3000);
	SDL_Delay(400);
	louder = 0;
	SDL_Delay(2200);
	check("fondu de fin d'une musique repetee : tampons plus forts que le precedent", louder, 0, 0);
	SDL_Delay(1000);
	check("  puis Mix_PlayingMusic()", Mix_PlayingMusic(), 0, 0);

	/* Fondu de fin pendant une pause */
	Mix_PlayMusic(music, -1);
	SDL_Delay(500);
	Mix_PauseMusic();
	Mix_FadeOutMusic(500);
	t = SDL_GetTicks();
	waiting = 1;
	Mix_PlayMusic(other, 0);
	waiting = 0;
	check("pause, fondu de fin, puis Mix_PlayMusic() : duree en ms", SDL_GetTicks() - t, 0, 500);
	SDL_Delay(500);
	Mix_PauseMusic();
	Mix_FadeOutMusic(500);
	t = SDL_GetTicks();
	waiting = 1;
	Mix_FreeMusic(other);
	waiting = 0;
	check("pause, fondu de fin, puis Mix_FreeMusic() : duree en ms", SDL_GetTicks() - t, 0, 500);

	/* Position dans un fichier OGG */
	other = Mix_LoadMUS("marches.ogg");
	Mix_PlayMusic(other, 0);
	SDL_Delay(500);
	check("marches.ogg, premiere seconde : niveau", level, 3000, 5000);
	check("Mix_SetMusicPosition(3.2)", Mix_SetMusicPosition(3.2), 0, 0);
	SDL_Delay(400);
	check("  quatrieme seconde : niveau", level, 14500, 17500);
	SDL_Delay(1000);
	check("  puis la cinquieme : niveau", level, 18500, 21500);
	for(i = 0; i < 4; i++) {
		Mix_PlayMusic(other, 0);
		SDL_Delay(2300 + 150 * i);
		Mix_PlayMusic(other, 0);
		first = -1;
		SDL_Delay(400);
		if(first > again)
			again = first;
	}
	check("musique relancee pendant la troisieme seconde : niveau du premier tampon", again, 3000, 5000);
	Mix_FadeInMusicPos(other, 0, 0, 2.2);
	SDL_Delay(400);
	check("Mix_FadeInMusicPos(2.2) : niveau", level, 10500, 13500);
	Mix_FreeMusic(other);

	/* Division par zéro : fondu de fin avant le premier tampon d'un fondu de début très court */
	Mix_FadeInMusic(music, -1, 50);
	check("fondu de debut de 50 ms, puis Mix_FadeOutMusic(500)", Mix_FadeOutMusic(500), 1, 1);
	SDL_Delay(1000);
	check("  puis Mix_PlayingMusic()", Mix_PlayingMusic(), 0, 0);
	Mix_FreeMusic(music);
	Mix_CloseAudio();
	SDL_Quit();
	return 0;
}
