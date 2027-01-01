/* Musique de SDL_mixer : fondu plus court qu'un tampon, fondu pendant une répétition ou une pause, position et reprise d'un fichier OGG
 * (marches.ogg : 5 s, de plus en plus fort à chaque seconde), état d'une musique répétée, musiques qui se suivent, chargement par un
 * nom ou par un SDL_RWops, et qui le ferme, puis fondu de fin pendant un fondu de début très court. À la fin : musiques répétées dont
 * la durée n'est pas un nombre entier de tampons. */
#include "bench.h"
#include "mod_essai.h"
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
static volatile int counting, silent; /* plus longue suite d'échantillons nuls à gauche, tant que « counting » */
static volatile int finished;
static Mix_Music *next, *again_and_again;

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
	for(i = 0; counting && i < len / 2; i += 2)
		if(p[i])
			counting = 2; /* la musique a commencé */
		else if(counting > 1 && ++counting - 2 > silent)
			silent = counting - 2;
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

/* Appelée quand une musique est finie : lance la suivante */
static void music_done(void) {
	Mix_Music* m = next;
	finished++;
	next = again_and_again;
	if(m)
		Mix_PlayMusic(m, 0);
}

static void states(Mix_Music* music, Mix_Music* ogg) {
	int i, stopped = 0;

	/* La musique dure deux tampons exactement : elle est relancée au début du suivant */
	Mix_PlayMusic(music, -1);
	for(i = 0; i < 200; i++) {
		SDL_Delay(10);
		if(!Mix_PlayingMusic())
			stopped++;
	}
	check("musique repetee, Mix_PlayingMusic() demande 200 fois : reponses 0", stopped, 0, 0);
	Mix_PlayMusic(music, 3);
	for(i = stopped = 0; i < 70; i++) { /* 816 ms de musique */
		SDL_Delay(10);
		if(!Mix_PlayingMusic())
			stopped++;
	}
	check("musique jouee 3 fois, Mix_PlayingMusic() demande 70 fois : reponses 0", stopped, 0, 0);
	SDL_Delay(500);
	check("  puis, une fois finie", Mix_PlayingMusic(), 0, 0);

	/* Pause, retour au début */
	Mix_PlayMusic(ogg, 0);
	SDL_Delay(600);
	Mix_PauseMusic();
	SDL_Delay(2000);
	check("pause : Mix_PausedMusic()", Mix_PausedMusic(), 1, 1);
	check("  niveau", level, 0, 0);
	check("  Mix_PlayingMusic()", Mix_PlayingMusic(), 1, 1);
	Mix_ResumeMusic();
	SDL_Delay(300);
	check("  puis Mix_ResumeMusic(), toujours la premiere seconde : niveau", level, 3000, 5000);
	SDL_Delay(2500);
	check("  2,5 s plus tard, quatrieme seconde : niveau", level, 14500, 17500);
	Mix_RewindMusic();
	SDL_Delay(400);
	check("Mix_RewindMusic(), premiere seconde : niveau", level, 3000, 5000);

	/* État du fondu, type de la musique */
	check("Mix_FadingMusic(), sans fondu", Mix_FadingMusic(), MIX_NO_FADING, MIX_NO_FADING);
	check("Mix_GetMusicType(NULL), OGG", Mix_GetMusicType(NULL), MUS_OGG, MUS_OGG);
	Mix_FadeInMusic(music, -1, 1000);
	check("Mix_FadingMusic(), fondu de debut", Mix_FadingMusic(), MIX_FADING_IN, MIX_FADING_IN);
	check("Mix_GetMusicType(NULL), WAV", Mix_GetMusicType(NULL), MUS_WAV, MUS_WAV);
	SDL_Delay(1500);
	check("  une fois fini", Mix_FadingMusic(), MIX_NO_FADING, MIX_NO_FADING);
	Mix_FadeOutMusic(500);
	check("Mix_FadingMusic(), fondu de fin", Mix_FadingMusic(), MIX_FADING_OUT, MIX_FADING_OUT);
	SDL_Delay(1000);
	check("  une fois fini", Mix_FadingMusic(), MIX_NO_FADING, MIX_NO_FADING);
	check("Mix_GetMusicType(NULL), rien", Mix_GetMusicType(NULL), MUS_NONE, MUS_NONE);
	check("Mix_GetMusicType(musique)", Mix_GetMusicType(music), MUS_WAV, MUS_WAV);

	/* Fonction de fin */
	Mix_HookMusicFinished(music_done);
	Mix_PlayMusic(music, 2);
	SDL_Delay(1000);
	check("musique finie : appels de la fonction de Mix_HookMusicFinished()", finished, 1, 1);
	Mix_PlayMusic(music, -1);
	SDL_Delay(300);
	Mix_FadeOutMusic(300);
	SDL_Delay(800);
	check("fondu de fin fini : appels", finished, 2, 2);
	Mix_PlayMusic(music, -1);
	SDL_Delay(300);
	Mix_HaltMusic();
	SDL_Delay(300);
	check("Mix_HaltMusic() : appels, comme SDL_mixer 1.2.12", finished, 2, 2);
}

/* Fichier de la carte, qui ne peut plus être lu quand elle est retirée */
static int (*card_read)(SDL_RWops*, void*, int, int);
static int present, reads;
static int broken_read(SDL_RWops* rw, void* data, int size, int count) {
	reads++;
	return present ? card_read(rw, data, size, count) : 0;
}
static void removed(const char* name, const void* data, int size) {
	char t[120];
	int i, loops, calls = finished;
	for(loops = 0; loops < 3; loops++) {
		SDL_RWops* rw = SDL_RWFromConstMem(data, size);
		Mix_Music* m;
		card_read = rw->read;
		rw->read = broken_read;
		present = 1;
		m = Mix_LoadMUS_RW(rw);
		next = NULL;
		Mix_PlayMusic(m, loops == 2 ? -1 : loops);
		present = loops > 0;
		SDL_Delay(200);
		present = 0;
		SDL_Delay(4000);
		sprintf(t, "%s, carte retiree, %d repetitions : Mix_PlayingMusic()", name, loops == 2 ? -1 : loops);
		check(t, Mix_PlayingMusic(), 0, 0);
		check("  appels de la fonction de fin", finished - calls, loops + 1, loops + 1);
		i = reads;
		SDL_Delay(1000);
		check("  puis lectures", reads - i, 0, 0);
		Mix_FreeMusic(m);
		SDL_RWclose(rw);
	}
	/* La fonction de fin lance une musique qui ne peut pas être lue non plus */
	{
		SDL_RWops* rw = SDL_RWFromConstMem(data, size);
		rw->read = broken_read;
		present = 1;
		next = Mix_LoadMUS_RW(rw);
		present = 0;
		again_and_again = next;
		Mix_PlayMusic(next, 0);
		i = finished;
		SDL_Delay(1000);
		sprintf(t, "%s, carte retiree, relancee par la fonction de fin : appels en une seconde", name);
		check(t, finished - i, 1, 16);
		next = again_and_again = NULL;
		Mix_HaltMusic();
		SDL_RWclose(rw);
	}
}

/* Deux musiques qui se suivent : la fonction de fin de la première, qui s'arrête au milieu d'un tampon, lance la seconde */
static void chained(Mix_Music* second) {
	Mix_Music* m;
	wav.data_size = 3 * sizeof(wav.samples) / 4;
	m = Mix_LoadMUS_RW(SDL_RWFromMem(&wav, sizeof(wav) - sizeof(wav.samples) / 4));
	wav.data_size = sizeof(wav.samples);
	silent = 0;
	counting = 1;
	next = second;
	Mix_PlayMusic(m, 0);
	SDL_Delay(380); /* 204 ms et 272 ms de musique */
	counting = 0;
	check("musique lancee par la fonction de fin d'une autre : echantillons nuls de suite", silent, 0, 0);
	SDL_Delay(500);
	check("  puis Mix_PlayingMusic()", Mix_PlayingMusic(), 0, 0);
	Mix_FreeMusic(m);
	removed("WAV", &wav, sizeof(wav));
}

/* Musiques WAV d'une seule valeur à gauche, et d'une autre à droite. Une fois la musique convertie, sa fin tombe entre deux
 * échantillons de la sortie, et le tampon de 1837 échantillons n'est un multiple de rien. La répétition doit pourtant suivre sans
 * silence, et aucun échantillon n'être décalé d'un octet ni d'une voie */
#define LEFT 0x1230
#define RIGHT -0x3210
static int wanted[2], wrong, heard;
static void constant(void* data, Uint8* stream, int len) {
	Sint16* s = (Sint16*)stream;
	int i, voices = (int)data;
	for(i = 0; i < len / 2; i++) {
		if(!heard && !s[i])
			continue;
		heard++;
		if(s[i] != wanted[i % voices])
			wrong++;
	}
}
static void short_loops(void) {
	static const int rates[] = {5512, 11025, 22050, 44100, 96000};
	Mix_Music* m;
	char t[120];
	int i, k, sides, voices;
	for(voices = 1; voices <= 2; voices++) {
		Mix_OpenAudio(22050, AUDIO_S16SYS, voices, 1837);
		for(sides = 1; sides <= 2; sides++) {
			for(i = 0; i < (int)(sizeof(wav.samples) / sizeof(*wav.samples)); i++)
				wav.samples[i] = i % sides ? RIGHT : LEFT;
			wav.channels = sides;
			wav.align = 2 * sides;
			wav.data_size = 2347 * wav.align;
			for(k = 0; k < (int)(sizeof(rates) / sizeof(*rates)); k++) {
				int half = k % 2; /* un volume sur deux */
				wav.rate = rates[k];
				wav.bytes = rates[k] * wav.align;
				m = Mix_LoadMUS_RW(SDL_RWFromMem(&wav, sizeof(wav)));
				wanted[0] = (voices < sides ? (LEFT + RIGHT) / 2 : LEFT) / (half + 1);
				wanted[1] = (sides == 2 ? RIGHT : LEFT) / (half + 1);
				wrong = heard = 0;
				Mix_VolumeMusic(MIX_MAX_VOLUME / (half + 1));
				Mix_SetPostMix(constant, (void*)voices);
				Mix_PlayMusic(m, -1);
				SDL_Delay(700);
				Mix_SetPostMix(NULL, NULL);
				Mix_FreeMusic(m);
				sprintf(t, "WAV de %d Hz a %d voies, repetee, sortie a 22050 Hz a %d voies : echantillons faux",
				        rates[k], sides, voices);
				check(t, heard ? wrong : -1, 0, 0);
			}
		}
		/* Une fois convertie, celle-ci ne dure plus un seul échantillon : la répéter n'a pas de fin */
		wav.data_size = wav.align;
		m = Mix_LoadMUS_RW(SDL_RWFromMem(&wav, sizeof(wav)));
		Mix_PlayMusic(m, -1);
		SDL_Delay(200);
		check("  WAV d'un seul echantillon, repetee : Mix_PlayingMusic()", Mix_PlayingMusic(), 0, 0);
		Mix_FreeMusic(m);
		Mix_CloseAudio();
	}
}

/* marches.ogg dure 30 tampons de 3675 échantillons exactement : sa répétition suit sans silence */
static void whole_buffers(void) {
	Mix_Music* m;
	Mix_OpenAudio(22050, AUDIO_S16SYS, 2, 3675);
	Mix_SetPostMix(after_mix, NULL);
	m = Mix_LoadMUS("marches.ogg");
	silent = 0;
	counting = 1;
	Mix_PlayMusic(m, 2);
	SDL_Delay(9000);
	counting = 0;
	check("OGG de 30 tampons joue deux fois : echantillons nuls de suite", silent, 0, 20);
	Mix_FreeMusic(m);
	Mix_CloseAudio();
}

/* Fichiers en mémoire qui comptent leurs fermetures */
static int closed;
static int (*close_memory)(SDL_RWops*);
static int counted_close(SDL_RWops* rw) {
	closed++;
	return close_memory(rw);
}
static SDL_RWops* counted(const void* data, int size) {
	SDL_RWops* rw = SDL_RWFromConstMem(data, size);
	close_memory = rw->close;
	rw->close = counted_close;
	return rw;
}

/* Un même contenu chargé de toutes les façons : son type, qui le ferme, et la mémoire rendue. type : MUS_NONE s'il est refusé */
static void load(const char* name, const void* data, int size, Mix_MusicType type) {
	static const char* const asked[4] = {"Mix_LoadMUS_RW()", "Mix_LoadMUSType_RW(MUS_NONE, 0)", "Mix_LoadMUSType_RW(MUS_NONE, 1)",
		"Mix_LoadMUSType_RW(un autre type, 1)"};
	int i;
	for(i = 0; i < 4; i++) {
		char t[120];
		u32 used = memory();
		SDL_RWops* rw = counted(data, size);
		Mix_Music* m = i == 0 ? Mix_LoadMUS_RW(rw) : Mix_LoadMUSType_RW(rw, i < 3 ? MUS_NONE : type == MUS_OGG ? MUS_WAV : MUS_OGG, i > 1);
		sprintf(t, "%s, %s : type", name, asked[i]);
		check(t, m ? Mix_GetMusicType(m) : MUS_NONE, i < 3 ? type : MUS_NONE, i < 3 ? type : MUS_NONE);
		if(m) {
			Mix_PlayMusic(m, 0);
			SDL_Delay(200);
			Mix_FreeMusic(m);
		}
		check("  fermetures du fichier", closed, i > 1, i > 1);
		if(i < 2 && !closed)
			SDL_RWclose(rw);
		closed = 0;
		check("  octets perdus", memory() - used, 0, 0);
	}
}

static void loading(void) {
	static u8 ogg[60000];
	FILE* f = fopen("marches.ogg", "rb");
	int i, size = fread(ogg, 1, sizeof(ogg), f);
	Mix_Music* m;
	u32 t, used;
	fclose(f);

	removed("OGG", ogg, size);
	Mix_HookMusicFinished(NULL);
	module(MOD, "C-4 1");
	Mix_FreeMusic(Mix_LoadMUS_RW(SDL_RWFromMem(file, file_size))); /* MikMod garde sa mémoire après son premier module */
	load("WAV", &wav, sizeof(wav), MUS_WAV);
	load("OGG", ogg, size, MUS_OGG);
	load("MOD", file, file_size, MUS_MOD);
	put(0, "FORMULE 1");
	load("MOD dont le titre est FORMULE 1", file, file_size, MUS_MOD);
	memset(&file[1080], 0, 4);
	load("fichier inconnu", file, file_size, MUS_NONE);
	load("OGG coupe apres 1000 octets", ogg, 1000, MUS_NONE);
	load("fichier de 11 octets", ogg, 11, MUS_NONE);
	load("en-tete WAV seul", &wav, 12, MUS_NONE);

	/* Par un nom : le contenu compte plus que l'extension */
	f = fopen("marches.wav", "wb");
	fwrite(ogg, 1, size, f);
	fclose(f);
	used = memory();
	m = Mix_LoadMUS("marches.wav");
	check("fichier OGG nomme marches.wav : type", m ? Mix_GetMusicType(m) : MUS_NONE, MUS_OGG, MUS_OGG);
	Mix_FreeMusic(m);
	remove("marches.wav");
	check("Mix_LoadMUS(absent.ogg)", Mix_LoadMUS("absent.ogg") != NULL, 0, 0);
	for(i = 0; i < 20; i++)
		WARMRUN(t, Mix_FreeMusic(Mix_LoadMUS("marches.ogg")));
	row("Mix_LoadMUS() et Mix_FreeMusic(), fichier OGG", t);
	check("60 chargements : octets perdus", memory() - used, 0, 0);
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

	/* Sans son : division par zéro */
	other = Mix_LoadMUS("marches.ogg");
	check("musique OGG chargee avant Mix_OpenAudio() : Mix_PlayMusic()", Mix_PlayMusic(other, 0), -1, -1);
	check("  Mix_PlayingMusic()", Mix_PlayingMusic(), 0, 0);
	Mix_FreeMusic(other);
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

	states(music, other);
	chained(music);
	loading();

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
	/* La même, qui joue déjà : son fondu de début, puis l'attente de son fondu de fin */
	Mix_FadeInMusicPos(other, 0, 1600, 2.2);
	SDL_Delay(400);
	check("  relancee avec un fondu de 1,6 s : niveau", level, 2000, 4500);
	Mix_FadeOutMusic(300);
	again = SDL_GetTicks();
	Mix_FadeInMusicPos(other, 0, 0, 2.2);
	check("  relancee pendant un fondu de fin de 0,3 s : attente", SDL_GetTicks() - again, 200, 450);
	Mix_HaltMusic();
	Mix_FadeInMusicPos(other, 0, -1000, 2.2);
	SDL_Delay(400);
	check("  avec un fondu de duree negative : niveau", level, 10500, 13500);
	Mix_FreeMusic(other);

	/* Division par zéro : fondu de fin avant le premier tampon d'un fondu de début très court */
	Mix_FadeInMusic(music, -1, 50);
	check("fondu de debut de 50 ms, puis Mix_FadeOutMusic(500)", Mix_FadeOutMusic(500), 1, 1);
	SDL_Delay(1000);
	check("  puis Mix_PlayingMusic()", Mix_PlayingMusic(), 0, 0);
	Mix_FreeMusic(music);
	Mix_CloseAudio();
	short_loops();
	whole_buffers();
	SDL_Quit();
	return 0;
}
