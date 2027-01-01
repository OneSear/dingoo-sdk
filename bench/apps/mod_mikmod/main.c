/* Musiques MOD, XM, MED et IT jouées par SDL_mixer avec MikMod : durée et mémoire de test.mod, durée de morceaux de 4, 8 et 16
 * voies, deuxième morceau chargé pendant que le premier joue, fichiers refermés et mémoire rendue, glissement fin de volume,
 * boucle très courte, MED aux motifs de tailles différentes, puis deux fichiers coupés, coupe.med et coupe.it, et deux abîmés. */
#include "mod_essai.h"
#include <SDL/SDL.h>
#include <SDL/SDL_mixer.h>
#include <mikmod.h>
extern UBYTE md_numchn;

static volatile int loudest;
static void listen(void* data, Uint8* sound, int size) {
	int i;
	for(i = 0; i < size; i += 2)
		if(*(Sint16*)(sound + i) > loudest)
			loudest = *(Sint16*)(sound + i);
}
static void result(int value, int expected) {
	if(value == expected)
		out(2, " ok\n");
	else
		out(2, " FAUX (obtenu "), outu(2, value, 0), out(2, ", attendu "), outu(2, expected, 0), out(2, ")\n");
}
static Mix_Music* load(int format, const char* text) {
	Mix_Music* music;
	SDL_RWops* memory_file;
	module(format, text);
	memory_file = SDL_RWFromMem(file, file_size);
	music = Mix_LoadMUS_RW(memory_file);
	SDL_RWclose(memory_file);
	if(!music)
		out(2, " (module refuse)");
	return music;
}
/* Un MED (OctaMED) de deux motifs : une ligne vide de 4 voies, puis 4 lignes de 2 voies, avec une note sur la première voie de
 * la deuxième ligne. Dans ce format, chaque nombre commence par son octet le plus fort. */
static void big16(int at, int v) {
	file[at] = v >> 8, file[at + 1] = v;
}
static Mix_Music* two_sizes(int positions) {
	enum {SONG = 52, SOUNDS = SONG + 788, PATTERNS_AT = SOUNDS + 4, SOUND = PATTERNS_AT + 8, FIRST = SOUND + 6 + 64,
		SECOND = FIRST + 8 + 4 * 4, END = SECOND + 8 + 4 * 2 * 4};
	SDL_RWops* memory_file;
	Mix_Music* music;
	int i;
	memset(file, 0, END);
	put(0, "MMD1"), big16(10, SONG), big16(18, PATTERNS_AT), big16(26, SOUNDS);
	big16(SONG + 2, 32), file[SONG + 6] = 64; /* boucle et volume du son */
	big16(SONG + 504, 2), big16(SONG + 506, positions), file[SONG + 509] = 1;
	big16(SONG + 764, 33), file[SONG + 769] = 6; /* tempo et vitesse */
	big16(SONG + 786, 64 << 8 | 1); /* volume, nombre de sons */
	big16(SOUNDS + 2, SOUND), big16(PATTERNS_AT + 2, FIRST), big16(PATTERNS_AT + 6, SECOND);
	big16(SOUND + 2, 64);
	for(i = 0; i < 64; i++)
		file[SOUND + 6 + i] = sample(1, i);
	big16(FIRST, 4), big16(SECOND, 2), big16(SECOND + 2, 4 - 1);
	file[SECOND + 8 + 2 * 4] = 25, file[SECOND + 8 + 2 * 4 + 1] = 1;
	memory_file = SDL_RWFromMem(file, END);
	music = Mix_LoadMUS_RW(memory_file);
	SDL_RWclose(memory_file);
	return music;
}
static int playing_voices(void) {
	int i, n = 0;
	SDL_LockAudio();
	for(i = 0; i < md_numchn; i++)
		n += !Voice_Stopped(i);
	SDL_UnlockAudio();
	return n;
}
/* Un morceau dont toutes les voies jouent, pendant une seconde */
static void speed(int count, const char* name) {
	static const char text[] = "C-4 1/D-4 1/E-4 1/F-4 1/G-4 1/A-4 1/B-4 1/C-5 1/C-4 1/D-4 1/E-4 1/F-4 1/G-4 1/A-4 1/B-4 1/C-5 1";
	Mix_Music* music;
	u32 start;
	voices = count;
	music = load(XM, text + (16 - count) * 6);
	Mix_PlayMusic(music, 0);
	SDL_Delay(200);
	start = CYC();
	OSTimeDly(100); /* et non SDL_Delay(), qui finit son attente en relisant l'horloge sans arrêt */
	start = CYC() - start;
	if(playing_voices() == count)
		row(name, start);
	else
		out(2, name), out(2, " : FAUX (des voies ne jouent pas)\n");
	Mix_HaltMusic();
	Mix_FreeMusic(music);
}
static int first_volume(void) {
	int v;
	SDL_LockAudio();
	v = Voice_GetVolume(0);
	SDL_UnlockAudio();
	return v;
}
/* Lit un fichier d'avance : le SDK ne refermait pas les musiques, et plus aucun fichier ne s'ouvrait après la seizième */
static SDL_RWops* cut_file(const char* name, u8* data, int size) {
	FILE* f = fopen(name, "rb");
	size = fread(data, 1, size, f);
	fclose(f);
	return SDL_RWFromMem(data, size);
}

int main(int argc, char** argv) {
	static u8 data[2][1000];
	SDL_RWops* med = cut_file("coupe.med", data[0], sizeof data[0]);
	SDL_RWops* it = cut_file("coupe.it", data[1], sizeof data[1]);
	SDL_RWops* damaged;
	Mix_Music *music, *other;
	u32 start, before = 0;
	int i, volume;

	SDL_Init(SDL_INIT_AUDIO | SDL_INIT_TIMER);
	before = memory();
	Mix_OpenAudio(44100, AUDIO_S16, 2, 2048);
	row("Mix_OpenAudio(), memoire (octets)", memory() - before);
	out(2, "voies reservees par MikMod avant le premier morceau :");
	result(md_numchn, 0);
	start = CYC();
	music = Mix_LoadMUS("test.mod");
	row("MOD avec SDL_mixer, chargement de test.mod", CYC() - start);
	Mix_PlayMusic(music, 0);
	SDL_Delay(100);
	start = CYC();
	OSTimeDly(100);
	row("MOD avec SDL_mixer, 1 seconde a 44,1 kHz stereo", CYC() - start);
	row("MOD avec SDL_mixer, memoire (octets), avec Mix_OpenAudio()", memory() - before);
	Mix_HaltMusic();
	Mix_FreeMusic(music);

	for(i = 0; i < 20 && (music = Mix_LoadMUS("test.mod")); i++) {
		Mix_FreeMusic(music);
		if(i == 4)
			before = memory();
	}
	out(2, "test.mod charge 20 fois :");
	result(i, 20);
	out(2, "octets perdus depuis la cinquieme fois :");
	result(memory() - before, 0);

	speed(4, "MikMod, 4 voies, 1 seconde a 44,1 kHz stereo");
	speed(8, "MikMod, 8 voies, 1 seconde a 44,1 kHz stereo");
	speed(16, "MikMod, 16 voies, 1 seconde a 44,1 kHz stereo");

	voices = 8;
	out(2, "voies d'un morceau de 8 voies :");
	music = load(XM, "C-4 1/D-4 1/E-4 1/F-4 1/G-4 1/A-4 1/B-4 1/C-5 1");
	Mix_PlayMusic(music, 0);
	SDL_Delay(300);
	result(playing_voices(), 8);
	out(2, "apres le chargement d'un autre morceau de 4 voies :");
	other = load(MOD, "C-4 1");
	SDL_Delay(100);
	result(playing_voices(), 8);
	Mix_HaltMusic();
	Mix_FreeMusic(other);
	Mix_FreeMusic(music);

	out(2, "XM, volume (sur 64) apres EB2 sur une ligne :");
	music = load(XM, "C-4 1||||EB2");
	Mix_PlayMusic(music, 0);
	SDL_Delay(200);
	volume = first_volume();
	SDL_Delay(1000);
	result(volume ? first_volume() * 64 / volume : 0, 62);
	Mix_HaltMusic();
	Mix_FreeMusic(music);

	out(2, "XM, boucle de 6 echantillons : elle s'entend :");
	music = load(XM, "C-4 4");
	Mix_SetPostMix(listen, 0);
	Mix_PlayMusic(music, 0);
	SDL_Delay(300);
	result(loudest > 2000, 1);
	Mix_HaltMusic();
	Mix_FreeMusic(music);

	out(2, "MED, note d'un motif de 2 voies apres un motif de 4 : sur la premiere voie :");
	music = two_sizes(2);
	Mix_PlayMusic(music, 0);
	SDL_Delay(400);
	SDL_LockAudio();
	i = !Voice_Stopped(0) && Voice_Stopped(2);
	SDL_UnlockAudio();
	result(i, 1);
	Mix_HaltMusic();
	Mix_FreeMusic(music);

	/* Avant la correction, le premier écrivait hors de ses tables et le second ne finissait pas */
	out(2, "fichier MED coupe : refuse :");
	result(Mix_LoadMUS_RW(med) != 0, 0);
	out(2, "fichier IT coupe : refuse :");
	result(Mix_LoadMUS_RW(it) != 0, 0);
	/* La liste des positions a 256 places : MikMod lisait les suivantes hors de sa table */
	out(2, "MED abime, 300 positions : refuse :");
	result(two_sizes(300) != 0, 0);
	out(2, "XM abime, 300 positions : refuse :");
	module(XM, "C-4 1");
	put16(file + 64, 300);
	damaged = SDL_RWFromMem(file, file_size);
	result(Mix_LoadMUS_RW(damaged) != 0, 0);
	SDL_RWclose(damaged);
	SDL_RWclose(med);
	SDL_RWclose(it);
	Mix_CloseAudio();

	out(2, "son rouvert, puis un morceau : il s'entend :");
	Mix_OpenAudio(44100, AUDIO_S16, 2, 2048);
	loudest = 0;
	Mix_SetPostMix(listen, 0);
	music = Mix_LoadMUS("test.mod");
	Mix_PlayMusic(music, 0);
	SDL_Delay(300);
	result(loudest > 2000, 1);
	Mix_CloseAudio();
	/* Mix_CloseAudio() a rendu les sons du morceau encore chargé, et l'autre en reçoit les numéros */
	out(2, "son rouvert avec ce morceau encore charge, puis un autre : il ne joue pas les sons de l'autre :");
	Mix_OpenAudio(44100, AUDIO_S16, 2, 2048);
	other = Mix_LoadMUS("test.mod");
	loudest = 0;
	Mix_SetPostMix(listen, 0);
	Mix_PlayMusic(music, 0);
	SDL_Delay(300);
	Mix_HaltMusic();
	result(loudest, 0);
	out(2, "une fois rendu, l'autre s'entend :");
	Mix_FreeMusic(music);
	loudest = 0;
	Mix_PlayMusic(other, 0);
	SDL_Delay(300);
	Mix_HaltMusic();
	Mix_FreeMusic(other);
	result(loudest > 2000, 1);
	Mix_CloseAudio();
	SDL_Quit();
	return 0;
}
