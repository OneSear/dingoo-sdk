/* Fondus de 0 ms de SDL_mixer : ils finissent tout de suite, sans division par zéro (l'application plantait). */
#include "bench.h"
#include <SDL.h>
#include <SDL_mixer.h>
#include <stdio.h>

static short sound[2 * 2205];

static void check(const char* what, int got, int expected) {
	char t[200];
	if(got == expected)
		sprintf(t, "%s : ok\n", what);
	else
		sprintf(t, "%s : FAUX (obtenu %d, attendu %d)\n", what, got, expected);
	out(2, t);
}

int main(int argc, char** argv) {
	Mix_Chunk* c;
	int i, n;

	for(i = 0; i < 2 * 2205; i++)
		sound[i] = 10000;
	SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
	Mix_OpenAudio(22050, AUDIO_S16SYS, 2, 512);
	c = Mix_QuickLoad_RAW((Uint8*)sound, sizeof(sound));
	out(2, "fondus de 0 ms, 20 fois chacun\n");

	/* Les délais font tomber l'appel à tous les moments d'un tampon (23 ms) */
	for(i = n = 0; i < 20; i++) {
		Mix_PlayChannel(0, c, -1);
		SDL_Delay(30 + i);
		n += Mix_FadeOutChannel(0, 0);
		SDL_Delay(50);
		n += 100 * Mix_Playing(0);
	}
	check("Mix_FadeOutChannel(0, 0) : la voie s'arrete", n, 20);
	for(i = n = 0; i < 20; i++) {
		Mix_FadeInChannel(1, c, -1, 0);
		SDL_Delay(50 + i);
		n += Mix_Volume(1, -1) == MIX_MAX_VOLUME && Mix_FadingChannel(1) == MIX_NO_FADING;
		Mix_HaltChannel(1);
	}
	check("Mix_FadeInChannel(1, son, -1, 0) : plein volume", n, 20);
	Mix_CloseAudio();
	Mix_FreeChunk(c);
	SDL_Quit();
	return 0;
}
