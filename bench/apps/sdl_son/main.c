/* Son de SDL : verrou pris plusieurs fois de suite ou depuis la fonction de l'application, son lancé par Mix_ChannelFinished(),
 * formats et fréquences à convertir, tampons très courts et fermeture. Lit les blocs que reçoit waveout_write(). */
#include "bench.h"
#include <SDL.h>
#include <SDL_mixer.h>
#include <string.h>
#include <dingoo/audio.h>
#undef free
extern void free(void*); /* celle du firmware */

static void check(const char* what, u32 got, u32 min, u32 max) {
	out(2, what);
	if(got >= min && got <= max) {
		out(2, " : ok\n");
		return;
	}
	out(2, " : FAUX (obtenu ");
	outu(2, got, 0);
	out(2, ", attendu ");
	outu(2, min, 0);
	if(min != max) {
		out(2, " a ");
		outu(2, max, 0);
	}
	out(2, ")\n");
}
/* Remplace une fonction du firmware et renvoie son adresse. L'application l'appelle à travers un saut, qui est modifié. */
extern void __dcache_writeback_all(void);
extern void __icache_invalidate_all(void);
static void* hook(void* function, void* by) {
	u32 *jump = function, old = *jump;
	*jump = 0x08000000 | ((u32)by >> 2 & 0x03FFFFFF);
	__dcache_writeback_all(); /* le processeur ne voit le nouveau saut qu'une fois les caches vidés */
	__icache_invalidate_all();
	return (void*)(0x80000000 | (old & 0x03FFFFFF) << 2);
}

/* ---- Fonction de l'application */
static volatile u32 calls, locked, unprotected, noise, longest, busy, freed;
static u32 silence, slow, test_lock;
static void* stream_used;
static void callback(void* data, Uint8* stream, int size) {
	int i;
	u32 start = SDL_GetTicks();
	calls++;
	unprotected += locked;
	busy = 1;
	stream_used = stream;
	for(i = 0; i < size; i++)
		noise += stream[i] != silence;
	if(test_lock) {
		SDL_LockAudio();
		SDL_LockAudio();
		SDL_UnlockAudio();
		SDL_UnlockAudio();
	}
	if(slow)
		SDL_Delay(50);
	((u32*)stream)[0] = calls; /* numéro du bloc */
	for(i = 4; i < size; i++)
		stream[i] = 1;
	busy = 0;
	start = SDL_GetTicks() - start;
	if(start > longest)
		longest = start;
}
static void (*real_free)(void*);
static void my_free(void* p) {
	freed += busy && p == stream_used;
	real_free(p);
}
static int (*real_write)(void*, char*, int);
static u32 last, repeated;
static int converted; /* valeur attendue, après conversion, de ce qu'écrit callback() */
static u32 wrong, right;
static int my_write(waveout_inst* instance, char* data, int size) {
	u32 number = *(u32*)data;
	int i;
	repeated += number && number <= last;
	last = number;
	for(i = 8; converted && ((short*)data)[size / 2 - 1] && i < size / 2; i++)
		if(((short*)data)[i] == converted)
			right++;
		else
			wrong++;
	return real_write(instance, data, size);
}
static void open(int rate, u16 format, int channels, int samples) {
	SDL_AudioSpec spec;
	memset(&spec, 0, sizeof spec);
	spec.freq = rate;
	spec.format = format;
	spec.channels = channels;
	spec.samples = samples;
	spec.callback = callback;
	silence = format == AUDIO_U8 ? 0x80 : 0;
	calls = noise = longest = last = repeated = 0;
	if(SDL_OpenAudio(&spec, NULL) < 0)
		out(2, SDL_GetError());
	SDL_PauseAudio(0);
}

/* ---- Application */
static int build(int rate) {
	static SDL_AudioCVT cvt;
	int result = SDL_BuildAudioCVT(&cvt, AUDIO_S16, 2, rate, AUDIO_S16, 2, 44100);
	return result > 0 ? cvt.len_mult : result;
}
static u32 finished;
static Mix_Chunk* sound;
static void again(int channel) {
	finished++;
	if(finished < 5)
		Mix_PlayChannel(channel, sound, 0);
}
int main(int argc, char** argv) {
	static u8 samples[8820]; /* 50 ms */
	u32 start, i;
	real_free = hook(free, my_free);
	real_write = hook(waveout_write, my_write);
	SDL_Init(SDL_INIT_AUDIO | SDL_INIT_TIMER);

	open(44100, AUDIO_S16, 2, 512);
	SDL_Delay(100);
	start = SDL_GetTicks();
	SDL_LockAudio();
	SDL_LockAudio();
	SDL_UnlockAudio();
	locked = 1;
	SDL_Delay(100);
	locked = 0;
	SDL_UnlockAudio();
	check("SDL_LockAudio() deux fois de suite, duree en ms", SDL_GetTicks() - start - 100, 0, 30);
	check("fonction appelee pendant ce temps", unprotected, 0, 0);
	calls = unprotected = 0;
	SDL_Delay(100);
	check("fonction appelee ensuite, en 100 ms", calls, 5, 12);
	SDL_LockAudio();
	locked = 1;
	SDL_Delay(100);
	locked = 0;
	SDL_UnlockAudio();
	check("verrou suivant, fonction appelee", unprotected, 0, 0);
	SDL_CloseAudio();

	open(44100, AUDIO_S16, 2, 512);
	test_lock = 1;
	SDL_Delay(100);
	test_lock = 0;
	SDL_CloseAudio();
	check("SDL_LockAudio() dans la fonction, duree en ms", longest, 0, 10);

	open(44100, AUDIO_S16, 2, 512);
	SDL_Delay(100);
	SDL_LockAudio();
	SDL_Delay(100);
	start = SDL_GetTicks();
	SDL_CloseAudio();
	check("SDL_LockAudio() puis SDL_CloseAudio(), duree en ms", SDL_GetTicks() - start, 0, 200);

	Mix_OpenAudio(44100, AUDIO_S16, 2, 512);
	sound = Mix_QuickLoad_RAW(samples, sizeof samples);
	Mix_ChannelFinished(again);
	Mix_PlayChannel(0, sound, 0);
	SDL_Delay(500);
	check("Mix_PlayChannel() dans Mix_ChannelFinished(), sons joues en 500 ms", finished, 5, 5);
	Mix_CloseAudio();

	Mix_OpenAudio(44100, AUDIO_S16, 2, 512);
	Mix_PlayChannel(0, sound, -1);
	SDL_Delay(50);
	finished = 0;
	start = SDL_GetTicks();
	Mix_HaltChannel(0); /* appelle again() avec le verrou */
	check("Mix_HaltChannel() avec Mix_ChannelFinished(), duree en ms", SDL_GetTicks() - start, 0, 30);
	Mix_CloseAudio();

	converted = -127 * 256;
	open(22050, AUDIO_U8, 1, 512);
	SDL_Delay(300);
	SDL_CloseAudio();
	check("tampon a remplir, 8 bits : octets differents du silence", noise, 0, 0);
	check("  conversion en 16 bits : echantillons faux", right ? wrong : 1, 0, 0);
	converted = 0x0101;
	right = wrong = 0;
	open(22050, AUDIO_S16, 4, 512);
	SDL_Delay(300);
	SDL_CloseAudio();
	check("tampon a remplir, 4 voies : octets differents du silence", noise, 0, 0);
	check("  conversion en stereo : echantillons faux", right ? wrong : 1, 0, 0);
	converted = 0;
	slow = 1;
	open(22050, AUDIO_S16, 4, 512);
	SDL_Delay(200);
	SDL_CloseAudio();
	slow = 0;
	check("SDL_CloseAudio() pendant la fonction, tampons liberes trop tot", freed, 0, 0);

	for(i = 32; i <= 512; i *= 4) {
		out(2, "tampons de ");
		outu(2, i, 3);
		open(44100, AUDIO_S16, 2, i);
		SDL_Delay(500);
		SDL_CloseAudio();
		check(" echantillons, blocs joues deux fois", repeated, 0, 0);
	}
	/* Le firmware ne connaît que neuf fréquences, et joue les autres à 8 000 Hz sans le dire : SDL prend la plus proche */
	{
		static const int asked[7] = {5000, 20000, 22050, 30000, 44099, 46051, 96000};
		static const int nearest[7] = {8000, 22050, 22050, 32000, 44100, 48000, 48000};
		for(i = 0; i < 7; i++) {
			SDL_AudioSpec spec, got;
			char name[80];
			memset(&spec, 0, sizeof spec);
			memset(&got, 0, sizeof got);
			spec.freq = asked[i];
			spec.format = AUDIO_S16;
			spec.channels = 2;
			spec.samples = 512;
			spec.callback = callback;
			sprintf(name, "SDL_OpenAudio() a %d Hz : frequence obtenue", asked[i]);
			check(name, SDL_OpenAudio(&spec, &got) < 0 ? 0 : got.freq, nearest[i], nearest[i]);
			SDL_PauseAudio(0);
			SDL_Delay(100);
			SDL_CloseAudio();
		}
		/* Sans la taille du tampon, SDL en choisit une. Elle dépassait 65 535 au-dessus de 712 999 Hz, et l'ouverture ne finissait pas */
		for(i = 0; i < 4; i++) {
			static const int rate[4] = {8000, 48000, 96000, 1000000};
			static const int chosen[4] = {512, 4096, 4096, 4096};
			SDL_AudioSpec spec, got;
			char name[80];
			memset(&spec, 0, sizeof spec);
			memset(&got, 0, sizeof got);
			spec.freq = rate[i];
			spec.format = AUDIO_S16;
			spec.channels = 2;
			spec.callback = callback;
			sprintf(name, "SDL_OpenAudio() a %d Hz : taille choisie", rate[i]);
			check(name, SDL_OpenAudio(&spec, &got) < 0 ? 0 : got.samples, chosen[i], chosen[i]);
			SDL_CloseAudio();
		}
	}
	SDL_Quit();

	/* Fréquence d'un fichier WAV abîmé, en dernier : SDL écrivait après son tableau de filtres */
	check("SDL_BuildAudioCVT(), 8000 Hz vers 44100 Hz, multiple", build(8000), 4, 4);
	check("SDL_BuildAudioCVT(), 100 Hz vers 44100 Hz, multiple", build(100), 256, 256);
	check("SDL_BuildAudioCVT(), 40 Hz, refus", build(40) == -1, 1, 1);
	out(2, "SDL_BuildAudioCVT(), 0 Hz, refus");
	check("", build(0) == -1, 1, 1);
	return 0;
}
