/* Programme qui ne garde de MikMod que les fichiers MOD et XM, par sa propre MikMod_RegisterAllLoaders(), et qui n'a pas son
 * mélangeur de haute qualité, dont SDL_mixer ne se sert pas : le reste n'est pas dans le programme, les fichiers S3M et IT sont
 * refusés et refermés, les deux autres jouent, et DMODE_HQMIXER donne le mélangeur normal. */
#include "mod_essai.h"
#include <SDL/SDL.h>
#include <SDL/SDL_mixer.h>
#include <mikmod.h>
#include <stdio.h>

extern struct MLOADER load_669 __attribute__((weak)), load_amf __attribute__((weak)), load_dsm __attribute__((weak)),
	load_far __attribute__((weak)), load_gdm __attribute__((weak)), load_imf __attribute__((weak)), load_it __attribute__((weak)),
	load_m15 __attribute__((weak)), load_med __attribute__((weak)), load_mtm __attribute__((weak)), load_okt __attribute__((weak)),
	load_s3m __attribute__((weak)), load_stm __attribute__((weak)), load_stx __attribute__((weak)), load_ult __attribute__((weak)),
	load_uni __attribute__((weak));
extern const void* VC_HQMixer(void);

void MikMod_RegisterAllLoaders(void) {
	MikMod_RegisterLoader(&load_mod);
	MikMod_RegisterLoader(&load_xm);
}

static volatile int loudest;
static void listen(void* data, Uint8* sound, int size) {
	int i;
	for(i = 0; i < size; i += 2)
		if(*(Sint16*)(sound + i) > loudest)
			loudest = *(Sint16*)(sound + i);
}
static void check(const char* what, int ok) {
	out(2, what), out(2, ok ? " : ok\n" : " : FAUX\n");
}
static Mix_Music* load(int format, const char* text) {
	SDL_RWops* memory_file;
	Mix_Music* music;
	module(format, text);
	memory_file = SDL_RWFromMem(file, file_size);
	SDL_SetError("");
	music = Mix_LoadMUS_RW(memory_file);
	SDL_RWclose(memory_file);
	return music;
}
static void with_mixer(void) {
	static const char text[] = "C-4 1||||||||||||||||||||||||||||||";
	Mix_Music* music;
	Mix_OpenAudio(22050, AUDIO_S16SYS, 2, 1024);
	Mix_SetPostMix(listen, NULL);
	check("XM charge", (music = load(XM, text)) != NULL);
	loudest = 0, Mix_PlayMusic(music, 0), SDL_Delay(300);
	check("  entendu", loudest > 1000);
	Mix_FreeMusic(music);
	check("MOD charge", (music = load(MOD, text)) != NULL);
	loudest = 0, Mix_PlayMusic(music, 0), SDL_Delay(300);
	check("  entendu", loudest > 1000);
	Mix_FreeMusic(music);
	check("S3M refuse", load(S3M, text) == NULL);
	out(2, "  "), out(2, Mix_GetError()), out(2, "\n");
	Mix_CloseAudio();
}
/* MikMod sans SDL_mixer, qui a déjà choisi le pilote : somme du son d'un module */
static u32 alone(int mode) {
	static short sound[8192];
	MODULE* song;
	FILE* f;
	u32 sum = 0;
	int i;
	md_mode = DMODE_16BITS | DMODE_STEREO | DMODE_SOFT_MUSIC | DMODE_INTERP | mode;
	md_mixfreq = 22050;
	if(MikMod_Init("")) return 0;
	MikMod_SetNumVoices(8, 0);
	module(XM, "C-4 1/E-4 1|/G-4 2|A-4 3");
	f = fopen("t.xm", "wb"), fwrite(file, 1, file_size, f), fclose(f);
	song = Player_Load("t.xm", 8, 0);
	if(!song) return 0;
	Player_Start(song);
	for(i = 0; i < 4; i++)
		VC_WriteBytes((SBYTE*)sound, sizeof sound), sum = sum * 31 + crc(sound, sizeof sound);
	Player_Stop();
	Player_Free(song);
	MikMod_Exit();
	return sum;
}

int main(int argc, char** argv) {
	u32 before, normal;
	check("chargeurs qui ne servent pas : pas dans le programme", !&load_669 && !&load_amf && !&load_dsm && !&load_far && !&load_gdm &&
		!&load_imf && !&load_it && !&load_m15 && !&load_med && !&load_mtm && !&load_okt && !&load_s3m && !&load_stm && !&load_stx &&
		!&load_ult && !&load_uni);
	check("melangeur de haute qualite : pas dans le programme", VC_HQMixer() == NULL);
	SDL_Init(SDL_INIT_AUDIO);
	SDL_Quit();
	before = memory();
	SDL_Init(SDL_INIT_AUDIO);
	with_mixer();
	SDL_Quit();
	normal = alone(0);
	check("MikMod seul : du son", normal != 0);
	check("  avec DMODE_HQMIXER : le melangeur normal", alone(DMODE_HQMIXER) == normal);
	check("memoire rendue", memory() == before);
	return 0;
}
