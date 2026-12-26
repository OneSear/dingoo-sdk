/* Voies de SDL_mixer : une voie arrêtée ne joue plus, son volume est rendu après un fondu, les numéros hors du tableau sont refusés,
 * les effets de position donnent le bon volume du bon côté sans écrire après le son. À la fin : aucune voie. */
#include "bench.h"
#include <SDL.h>
#include <SDL_mixer.h>
#include <stdio.h>
#include <stdlib.h>

static short stereo[2 * 2205]; /* 0,1 s : 10000 à gauche, 5000 à droite */
static short mono[1001];
static int finished[8];
static int left, right; /* valeurs les plus fortes du dernier tampon */
static int overflow;
static u32 start, cycles;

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

static void done(int channel) { finished[channel]++; }

/* Appelées avant et après le mélange des voies */
static void before_mix(void* data, Uint8* stream, int len) { start = CYC(); }
static void after_mix(void* data, Uint8* stream, int len) {
	const short* p = (const short*)stream;
	int i;
	cycles = CYC() - start;
	left = right = 0;
	for(i = 0; i + 1 < len / 2; i += 2) {
		if(abs(p[i]) > left)
			left = abs(p[i]);
		if(abs(p[i + 1]) > right)
			right = abs(p[i + 1]);
	}
}

/* Effets placés avant et après celui de position : les 2 octets qui suivent le son ne doivent pas changer */
static void before_effect(int channel, void* stream, int len, void* data) { *(short*)data = *(short*)((char*)stream + len); }
static void after_effect(int channel, void* stream, int len, void* data) {
	if(*(short*)data != *(short*)((char*)stream + len))
		overflow++;
}

int main(int argc, char** argv) {
	Mix_Chunk *c, *d;
	short kept;
	int i;

	for(i = 0; i < 2205; i++) {
		stereo[2 * i] = 10000;
		stereo[2 * i + 1] = 5000;
	}
	for(i = 0; i < 1001; i++)
		mono[i] = 10000;
	SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
	Mix_OpenAudio(22050, AUDIO_S16SYS, 2, 1024);
	Mix_ChannelFinished(done);
	c = Mix_QuickLoad_RAW((Uint8*)stereo, sizeof(stereo));

	/* Son répété, arrêté de quatre façons */
	Mix_PlayChannel(0, c, 50);
	SDL_Delay(100);
	Mix_HaltChannel(0);
	check("son repete 50 fois, Mix_HaltChannel() : Mix_Playing()", Mix_Playing(0), 0, 0);
	Mix_PlayChannel(0, c, 0);
	check("  nouveau son : appels de Mix_ChannelFinished()", finished[0], 1, 1);
	Mix_PlayChannel(1, c, 50);
	SDL_Delay(100);
	Mix_FadeOutChannel(1, 100);
	SDL_Delay(300);
	check("son repete 50 fois, Mix_FadeOutChannel() : Mix_Playing()", Mix_Playing(1), 0, 0);
	Mix_PlayChannelTimed(2, c, 50, 100);
	SDL_Delay(300);
	check("son repete 50 fois, Mix_PlayChannelTimed() : Mix_Playing()", Mix_Playing(2), 0, 0);
	d = Mix_QuickLoad_RAW((Uint8*)stereo, sizeof(stereo));
	Mix_PlayChannel(3, d, 50);
	SDL_Delay(100);
	Mix_FreeChunk(d);
	check("son repete 50 fois, Mix_FreeChunk() : Mix_Playing()", Mix_Playing(3), 0, 0);
	d = Mix_QuickLoad_RAW((Uint8*)stereo, 220 * 4);
	Mix_PlayChannel(4, d, 1);
	SDL_Delay(300);
	check("son de 10 ms joue deux fois : appels de Mix_ChannelFinished()", finished[4], 1, 1);
	Mix_HaltChannel(-1);
	Mix_FreeChunk(d);

	/* Volume de la voie après un fondu */
	for(i = 0; i < 5; i++)
		Mix_Volume(i, 60);
	Mix_PlayChannel(0, c, -1);
	Mix_FadeOutChannel(0, 100);
	SDL_Delay(300);
	check("volume 60, fondu de fin termine", Mix_Volume(0, -1), 60, 60);
	Mix_PlayChannel(1, c, -1);
	Mix_FadeOutChannel(1, 1000);
	SDL_Delay(500);
	Mix_PlayChannel(1, c, 0);
	check("volume 60, autre son pendant un fondu de fin", Mix_Volume(1, -1), 60, 60);
	Mix_FadeInChannel(2, c, -1, 1000);
	SDL_Delay(300);
	Mix_PlayChannel(2, c, 0);
	check("volume 60, autre son pendant un fondu de debut", Mix_Volume(2, -1), 60, 60);
	Mix_FadeInChannel(3, c, -1, 1000);
	SDL_Delay(300);
	Mix_FadeInChannel(3, c, -1, 100);
	SDL_Delay(300);
	check("volume 60, deux fondus de debut de suite", Mix_Volume(3, -1), 60, 60);
	Mix_FadeInChannelTimed(4, c, -1, 1000, 300);
	SDL_Delay(600);
	check("volume 60, son arrete pendant son fondu de debut", Mix_Volume(4, -1), 60, 60);
	Mix_HaltChannel(-1);
	Mix_Volume(-1, MIX_MAX_VOLUME);

	/* Voies 0 à 7 : la voie 8 n'existe pas */
	check("Mix_Paused(8) avec 8 voies", Mix_Paused(8), 0, 0);
	check("Mix_GroupChannel(8, 1) avec 8 voies", Mix_GroupChannel(8, 1), 0, 0);
	check("Mix_GroupChannels(0, 8, 1) avec 8 voies", Mix_GroupChannels(0, 8, 1), 8, 8);

	/* Effets de position */
	Mix_HookMusic(before_mix, NULL);
	Mix_SetPostMix(after_mix, NULL);
	Mix_PlayChannel(0, c, -1);
	SDL_Delay(200);
	check("sans effet : gauche", left, 10000, 10000);
	check("sans effet : droite", right, 5000, 5000);
	Mix_SetPanning(0, 200, 55);
	SDL_Delay(200);
	check("Mix_SetPanning(200, 55) : gauche", left, 7842, 7844);
	check("Mix_SetPanning(200, 55) : droite", right, 1077, 1079);
	Mix_SetPanning(0, 255, 255);
	Mix_SetPosition(0, 270, 0);
	SDL_Delay(200);
	check("Mix_SetPosition(270), son a gauche : gauche", left, 4999, 5000);
	check("Mix_SetPosition(270), son a gauche : droite", right, 0, 0);
	Mix_SetPosition(0, -90, 0);
	SDL_Delay(200);
	check("Mix_SetPosition(-90), pareil : gauche", left, 4999, 5000);
	check("Mix_SetPosition(-90), pareil : droite", right, 0, 0);
	Mix_HaltChannel(0);
	for(i = 0; i < 4; i++)
		Mix_PlayChannel(i, c, -1);
	SDL_Delay(200);
	row("4 voies, 1024 echantillons", cycles);
	for(i = 0; i < 4; i++)
		Mix_SetPanning(i, 200, 55);
	SDL_Delay(200);
	row("4 voies avec panoramique, 1024 echantillons", cycles);
	Mix_CloseAudio();

	/* Son mono d'un nombre impair d'échantillons */
	Mix_OpenAudio(22050, AUDIO_S16SYS, 1, 1024);
	d = Mix_QuickLoad_RAW((Uint8*)mono, sizeof(mono));
	Mix_PlayChannel(0, d, 0);
	Mix_RegisterEffect(0, before_effect, NULL, &kept);
	Mix_SetDistance(0, 128);
	Mix_RegisterEffect(0, after_effect, NULL, &kept);
	SDL_Delay(200);
	check("mono, 1001 echantillons, Mix_SetDistance() : ecritures apres le son", overflow, 0, 0);
	Mix_FreeChunk(d);
	Mix_FreeChunk(c);

	/* Aucune voie : division par zéro */
	check("Mix_AllocateChannels(0)", Mix_AllocateChannels(0), 0, 0);
	check("Mix_Volume(-1, 64) sans voie", Mix_Volume(-1, 64), 0, 0);
	Mix_CloseAudio();
	SDL_Quit();
	return 0;
}
