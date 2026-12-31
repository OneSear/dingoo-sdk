/* Mémoire, sémaphore, tâche, son ou fichier refusé, un à la fois : son de SDL et SDL_mixer. */
#include "pannes.h"
#include <SDL/SDL.h>
#include <SDL/SDL_mixer.h>

static void SDLCALL muet(void* rien, Uint8* son, int taille) {}
static int son_sdl(void) {
	SDL_AudioSpec a = {22050, AUDIO_S16SYS, 1, 0, 1024, 0, 0, muet, NULL}, b;
	SDL_AudioCVT c;
	Uint8* p = NULL;
	Uint32 n;
	int bon = !SDL_Init(SDL_INIT_AUDIO);
	if(bon) {
		bon = SDL_LoadWAV("ffmpeg.wav", &b, &p, &n) != NULL && SDL_BuildAudioCVT(&c, AUDIO_U8, 1, 11025, AUDIO_S16SYS, 2, 44100) == 1;
		if(p) {
			charge(p, n);
			SDL_FreeWAV(p);
		}
		if(!SDL_OpenAudio(&a, NULL)) {
			SDL_PauseAudio(0);
			SDL_Delay(30);
			SDL_CloseAudio();
		} else
			bon = 0;
	}
	SDL_Quit();
	return bon;
}

static int ouvre(void) {
	return !SDL_Init(SDL_INIT_AUDIO) && !Mix_OpenAudio(22050, AUDIO_S16SYS, 2, 1024);
}
static void ferme(void) {
	Mix_CloseAudio();
	Mix_AllocateChannels(0); /* celles qui ont été demandées alors que le son est fermé */
	SDL_Quit();
}
static int melange(void) {
	Mix_Chunk* c[2] = {NULL};
	int i, bon = ouvre();
	bon &= Mix_AllocateChannels(12) == 12;
	c[0] = Mix_LoadWAV("bounce.wav");
	c[1] = Mix_LoadWAV("ffmpeg.wav");
	for(i = 0; i < 2; i++)
		bon &= c[i] && Mix_PlayChannel(i, c[i], 1) == i;
	/* sur une voie qui n'existe pas quand le son est fermé */
	bon &= Mix_SetPanning(0, 200, 50) & Mix_SetPosition(1, 60, 30) & Mix_SetDistance(1, 90) & Mix_SetReverseStereo(0, 1);
	Mix_Volume(-1, 60);
	bon &= Mix_FadeOutChannel(0, 100) & Mix_Playing(1);
	if(bon)
		SDL_Delay(30);
	Mix_HaltChannel(-1);
	for(i = 0; i < 2; i++)
		if(c[i]) {
			charge(c[i]->abuf, c[i]->alen);
			Mix_FreeChunk(c[i]);
		}
	bon &= Mix_AllocateChannels(4) == 4;
	ferme();
	return bon;
}
static const char* nom;
static int musique(void) {
	Mix_Music* m;
	int bon = ouvre();
	m = Mix_LoadMUS(nom);
	bon &= m && !Mix_PlayMusic(m, 1);
	if(bon)
		SDL_Delay(30);
	if(m)
		Mix_FreeMusic(m);
	ferme();
	return bon;
}

int main(int argc, char** argv) {
	int i;
	static const char* const noms[] = {"sox.wav", "test.mod", "t.ogg"};
	pannes("son de SDL", son_sdl, 1);
	pannes("melange", melange, 1);
	for(i = 0; i < 3; i++) {
		nom = noms[i];
		pannes(nom, musique, i ? 7 : 1);
	}
	return 0;
}
