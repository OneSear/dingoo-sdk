/* Voies de SDL_mixer : une voie arrêtée ne joue plus, son volume est rendu après un fondu, les numéros hors du tableau sont refusés,
 * les effets de position donnent le bon volume du bon côté sans écrire après le son. Une pause ne change ni la durée qui reste à
 * jouer, ni un fondu ; les groupes, les voies réservées et les sons pris dans un fichier en mémoire. À la fin : aucune voie. */
#include "bench.h"
#include "memoire.h"
#include <SDL.h>
#include <SDL_mixer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static short stereo[2 * 2205]; /* 0,1 s : 10000 à gauche, 5000 à droite */
static short mono[1001];
static int finished[12];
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

static Mix_Chunk* following; /* son que la fonction de fin d'une voie lance sur cette voie, avec un fondu */
static void done(int channel) {
	Mix_Chunk* c = following;
	finished[channel]++;
	following = NULL;
	if(c)
		Mix_FadeInChannel(channel, c, -1, 100);
}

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

/* Pauses : ce qui reste à jouer d'une voie limitée dans le temps, ou d'un fondu, ne doit pas changer */
static void pauses(Mix_Chunk* c) {
	int volume;
	Mix_PlayChannelTimed(0, c, -1, 400);
	SDL_Delay(200);
	Mix_Resume(-1);
	SDL_Delay(400);
	check("voie de 400 ms, Mix_Resume() sans pause : Mix_Playing() apres 600 ms", Mix_Playing(0), 0, 0);
	Mix_PlayChannelTimed(0, c, -1, 400);
	SDL_Delay(100);
	Mix_Pause(-1);
	SDL_Delay(300);
	Mix_Pause(0);
	check("Mix_Pause() deux fois : Mix_Paused(-1)", Mix_Paused(-1), 1, 1);
	SDL_Delay(100);
	check("  Mix_Playing()", Mix_Playing(0), 1, 1);
	Mix_Resume(0);
	SDL_Delay(200);
	check("  200 ms apres Mix_Resume(), sur les 300 qui restent : Mix_Playing()", Mix_Playing(0), 1, 1);
	SDL_Delay(250);
	check("  450 ms apres", Mix_Playing(0), 0, 0);
	Mix_PlayChannel(0, c, -1);
	Mix_FadeOutChannel(0, 1000);
	SDL_Delay(300);
	Mix_Pause(0);
	volume = Mix_Volume(0, -1);
	check("fondu de fin d'une seconde, volume apres 300 ms", volume, 85, 96);
	SDL_Delay(2000);
	Mix_Resume(0);
	SDL_Delay(200);
	check("  pause de 2 s, volume 200 ms apres", Mix_Volume(0, -1), volume - 35, volume - 15);
	check("  Mix_Playing()", Mix_Playing(0), 1, 1);
	SDL_Delay(700);
	check("  Mix_Playing() 700 ms plus tard", Mix_Playing(0), 0, 0);
	/* Fondu et durée demandés pendant une pause : ils commencent quand elle finit */
	Mix_PlayChannel(0, c, -1);
	Mix_PlayChannel(1, c, -1);
	SDL_Delay(50);
	Mix_Pause(-1);
	SDL_Delay(500);
	Mix_FadeOutChannel(0, 400);
	Mix_ExpireChannel(1, 400);
	SDL_Delay(500);
	Mix_Resume(-1);
	SDL_Delay(200);
	check("fondu de 400 ms demande pendant une pause, volume 200 ms apres sa fin", Mix_Volume(0, -1), 50, 80);
	check("Mix_ExpireChannel(1, 400) pendant une pause, 200 ms apres : Mix_Playing()", Mix_Playing(1), 1, 1);
	SDL_Delay(300);
	check("  300 ms plus tard : voies qui jouent", Mix_Playing(-1), 0, 0);
	Mix_PlayChannel(1, c, -1);
	check("Mix_ExpireChannel(1, 200)", Mix_ExpireChannel(1, 200), 1, 1);
	SDL_Delay(400);
	check("  Mix_Playing()", Mix_Playing(1), 0, 0);
	check("Mix_ExpireChannel(-1, 0)", Mix_ExpireChannel(-1, 0), 8, 8);
	Mix_HaltChannel(-1);
}

/* Groupes : voies 0 à 2 dans le groupe 1, 3 et 4 dans le groupe 2 */
static void groups(Mix_Chunk* c) {
	int i;
	Mix_GroupChannels(0, 7, -1);
	Mix_GroupChannels(0, 2, 1);
	Mix_GroupChannels(4, 3, 2); /* rien : la fin est avant le début */
	Mix_GroupChannels(3, 4, 2);
	check("Mix_GroupCount(1), (2), (-1)", Mix_GroupCount(1) * 100 + Mix_GroupCount(2) * 10 + Mix_GroupCount(-1), 328, 328);
	check("Mix_GroupAvailable(2)", Mix_GroupAvailable(2), 3, 3);
	for(i = 4; i >= 0; i--) {
		Mix_PlayChannel(i, c, -1);
		SDL_Delay(50);
	}
	check("Mix_GroupAvailable(2), tout joue", Mix_GroupAvailable(2), -1, -1);
	check("Mix_GroupOldest(1), Mix_GroupNewer(1)", Mix_GroupOldest(1) * 10 + Mix_GroupNewer(1), 20, 20);
	check("Mix_GroupOldest(-1), Mix_GroupNewer(-1)", Mix_GroupOldest(-1) * 10 + Mix_GroupNewer(-1), 40, 40);
	check("Mix_GroupOldest(3), vide", Mix_GroupOldest(3), -1, -1);
	Mix_HaltGroup(1);
	check("Mix_HaltGroup(1) : voies qui jouent", Mix_Playing(-1), 2, 2);
	check("Mix_FadeOutGroup(2, 100)", Mix_FadeOutGroup(2, 100), 2, 2);
	SDL_Delay(300);
	check("  voies qui jouent", Mix_Playing(-1), 0, 0);
	check("Mix_ReserveChannels(3)", Mix_ReserveChannels(3), 3, 3);
	check("  premiere voie libre", Mix_PlayChannel(-1, c, -1), 3, 3);
	check("Mix_ReserveChannels(20) avec 8 voies", Mix_ReserveChannels(20), 8, 8);
	check("  plus de voie libre", Mix_PlayChannel(-1, c, -1), -1, -1);
	Mix_ReserveChannels(0);
	Mix_HaltChannel(-1);
	check("Mix_AllocateChannels(12)", Mix_AllocateChannels(12), 12, 12);
	check("  premiere voie libre du groupe -1", Mix_GroupAvailable(-1), 0, 0);
	check("  voie 11", Mix_PlayChannel(11, c, -1), 11, 11);
	check("Mix_AllocateChannels(8)", Mix_AllocateChannels(8), 8, 8);
	check("  voies qui jouent", Mix_Playing(-1), 0, 0);
	check("  appels de Mix_ChannelFinished() pour la voie 11", finished[11], 1, 1);
}

/* Son pris directement dans un fichier WAV en mémoire, après un bloc d'un nombre impair d'octets, suivi d'un octet de plus */
static void quick(void) {
	static Uint8 wav[12 + 8 + 18 + 8 + 4 + 8 + 3 + 1 + 8 + 4000] __attribute__((aligned(4))) = "RIFF----WAVEfmt \022\0\0";
	static const Uint8 middle[] = {'f', 'a', 'c', 't', 4, 0, 0, 0, 1, 2, 3, 4, 'j', 'u', 'n', 'k', 3, 0, 0, 0, 5, 6, 7, 0, 'd', 'a', 't', 'a', 4000 & 255, 4000 >> 8, 0, 0};
	Mix_Chunk* c;
	int i;
	memcpy(wav + 38, middle, sizeof middle);
	for(i = 0; i < 4000; i += 4) {
		wav[38 + sizeof middle + i + 1] = 0x10;
		wav[38 + sizeof middle + i + 3] = 0x20;
	}
	c = Mix_QuickLoad_WAV(wav);
	check("Mix_QuickLoad_WAV() : longueur", c->alen, 4000, 4000);
	check("  debut du son", c->abuf - wav, 38 + sizeof middle, 38 + sizeof middle);
	check("Mix_VolumeChunk()", Mix_VolumeChunk(c, 64) * 1000 + Mix_VolumeChunk(c, 500) + Mix_VolumeChunk(c, -1), 128 * 1000 + 64 + 128, 128 * 1000 + 64 + 128);
	Mix_PlayChannel(0, c, -1);
	SDL_Delay(200);
	check("  gauche", left, 0x1000, 0x1000);
	check("  droite", right, 0x2000, 0x2000);
	check("Mix_GetChunk(0)", Mix_GetChunk(0) == c, 1, 1);
	check("Mix_SetReverseStereo(0, 1)", Mix_SetReverseStereo(0, 1), 1, 1);
	SDL_Delay(200);
	check("  gauche", left, 0x2000, 0x2000);
	check("  droite", right, 0x1000, 0x1000);
	check("Mix_SetReverseStereo(0, 0)", Mix_SetReverseStereo(0, 0), 1, 1);
	SDL_Delay(200);
	check("  gauche", left, 0x1000, 0x1000);
	check("Mix_UnregisterEffect(), effet absent", Mix_UnregisterEffect(0, before_effect), 0, 0);
	Mix_HaltChannel(0);
	Mix_FreeChunk(c);
}

/* Volume d'un haut-parleur pour un son qui vient d'un angle compté depuis l'avant (à gauche) ou l'arrière (à droite) : plus faible quand
 * le son vient de l'autre côté de la tête, nul quand il vient juste de là */
static int speaker(int angle, int distance) {
	angle %= 360;
	angle = angle < 90 ? 255 - 255 * angle / 89 : angle < 180 ? 255 * (angle - 90) / 89 : 255;
	return (angle * (255 - distance) * 65536u + 65024) / 65025;
}

/* Tous les angles, de 15 en 15 degrés, et trois distances, sur la voie 0 puis sur le mélange entier */
static void positions(void) {
	static const int distances[3] = {0, 100, 255};
	int channel, i, angle, wrong = 0;
	for(channel = 0; channel >= MIX_CHANNEL_POST; channel += MIX_CHANNEL_POST) {
		for(i = 0; i < 3; i++)
			for(angle = 0; angle < 360; angle += 15) {
				/* les deux voies sont échangées quand le son vient de la gauche */
				const int a = angle > 180 ? 5000 : 10000, b = 15000 - a;
				Mix_SetPosition(channel, angle - (angle & 1) * 360, distances[i]);
				SDL_Delay(150);
				wrong += left != a * speaker(angle, distances[i]) / 65536 || right != b * speaker(angle + 180, distances[i]) / 65536;
			}
		check(channel ? "Mix_SetPosition(MIX_CHANNEL_POST), 24 angles et 3 distances : faux" : "Mix_SetPosition(0), 24 angles et 3 distances : faux", wrong, 0, 0);
		check("Mix_SetDistance(0)", Mix_SetDistance(channel, 0), 1, 1);
		check("Mix_SetPanning(255, 255)", Mix_SetPanning(channel, 255, 255), 1, 1);
	}
}

/* Voies 0 à 7 : la voie 8 n'existe pas, et rien ne doit être écrit après le tableau des voies */
static void beyond(Mix_Chunk* c) {
	int i, used;
	check("Mix_Paused(8) avec 8 voies", Mix_Paused(8), 0, 0);
	check("Mix_GroupChannel(8, 1) avec 8 voies", Mix_GroupChannel(8, 1), 0, 0);
	check("Mix_GroupChannels(0, 8, 1) avec 8 voies", Mix_GroupChannels(0, 8, 1), 8, 8);
	Mix_Volume(8, 20);
	check("Mix_Volume(8, 20), puis Mix_Volume(8, -1)", Mix_Volume(8, -1), 0, 0);
	check("Mix_PlayChannel(8)", Mix_PlayChannel(8, c, 0), -1, -1);
	check("  puis Mix_Playing(8)", Mix_Playing(8), 0, 0);
	check("Mix_FadeOutChannel(8)", Mix_FadeOutChannel(8, 100), 0, 0);
	check("  puis Mix_FadingChannel(8)", Mix_FadingChannel(8), MIX_NO_FADING, MIX_NO_FADING);
	check("Mix_FadeInChannel(8)", Mix_FadeInChannel(8, c, 0, 100), -1, -1);
	check("  puis Mix_FadingChannel(8)", Mix_FadingChannel(8), MIX_NO_FADING, MIX_NO_FADING);
	Mix_Pause(8);
	Mix_Resume(8);
	Mix_HaltChannel(8);
	check("Mix_ReserveChannels(-1), puis Mix_PlayChannel(-1)", (Mix_ReserveChannels(-1), Mix_PlayChannel(-1, c, 0)), 0, 0);
	Mix_HaltChannel(-1);

	/* Une fonction d'effet absente est refusée, sans rien garder en mémoire */
	used = memory();
	for(i = 0; i < 100; i++)
		Mix_RegisterEffect(0, NULL, NULL, NULL);
	check("Mix_RegisterEffect(NULL), 100 fois : octets perdus", memory() - used, 0, 0);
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
	Mix_Volume(5, 60);
	Mix_PlayChannel(5, c, -1);
	following = c;
	Mix_FadeOutChannel(5, 100);
	SDL_Delay(600);
	check("volume 60, son lance avec un fondu par la fonction de fin, apres un fondu de fin", Mix_Volume(5, -1), 60, 60);
	check("  Mix_Playing()", Mix_Playing(5), 1, 1);
	Mix_HaltChannel(-1);
	Mix_Volume(-1, MIX_MAX_VOLUME);

	beyond(c);

	pauses(c);
	groups(c);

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
	positions();
	Mix_HaltChannel(0);
	quick();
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
