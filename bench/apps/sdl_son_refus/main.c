/* SDL_OpenAudio() quand la sortie audio du firmware ne s'ouvre pas, puis quand une tâche de l'application occupe déjà la première
 * priorité que prend SDL : une erreur dans le premier cas, du son dans le second, et dans les deux SDL_CloseAudio() revient. */
#include "bench.h"
#include <SDL.h>
#include <string.h>
#include <dingoo/audio.h>
#include <dingoo/ucos2.h>

static void check(const char* what, bool ok, int got, const char* want) {
	out(2, what);
	if(ok) {
		out(2, " : ok\n");
		return;
	}
	out(2, " : FAUX (obtenu ");
	out(2, got < 0 ? "-" : "");
	outu(2, got < 0 ? -got : got, 0);
	out(2, ", attendu ");
	out(2, want);
	out(2, ")\n");
}
static volatile int calls, stop;
static void callback(void* data, Uint8* stream, int size) { calls++; }
static void worker(void* data) {
	while(!stop)
		OSTimeDly(1);
	stop = 2;
	OSTaskDel(5);
}
static waveout_inst* refuse(waveout_args* args) { return NULL; }
static int nothing(waveout_inst* instance) { return 0; }
static int wait_10_ms(waveout_inst* instance, char* data, int size) {
	OSTimeDly(1);
	return size;
}
/* L'application appelle les fonctions du firmware à travers un saut : le modifier les remplace */
extern void __dcache_writeback_all(void);
extern void __icache_invalidate_all(void);
static void hook(void* function, void* by) {
	*(u32*)function = 0x08000000 | ((u32)by >> 2 & 0x03FFFFFF);
	__dcache_writeback_all(); /* le processeur ne voit le nouveau saut qu'une fois les caches vidés */
	__icache_invalidate_all();
}

int main(int argc, char** argv) {
	static OS_STK stack[256];
	u32 saved[3] = {*(u32*)waveout_open, *(u32*)waveout_write, *(u32*)waveout_close};
	SDL_AudioSpec spec;
	int result;
	memset(&spec, 0, sizeof spec);
	spec.freq = 22050;
	spec.format = AUDIO_S16;
	spec.channels = 2;
	spec.samples = 512;
	spec.callback = callback;
	SDL_Init(SDL_INIT_AUDIO);

	hook(waveout_open, refuse);
	hook(waveout_write, wait_10_ms);
	hook(waveout_close, nothing);
	result = SDL_OpenAudio(&spec, NULL);
	check("sortie audio refusee : resultat de SDL_OpenAudio()", result == -1, result, "-1");
	SDL_CloseAudio();
	*(u32*)waveout_open = saved[0];
	*(u32*)waveout_write = saved[1];
	*(u32*)waveout_close = saved[2];
	__dcache_writeback_all();
	__icache_invalidate_all();

	OSTaskCreate(worker, NULL, OS_STK_TOP(stack, 256), 5);
	calls = 0;
	result = SDL_OpenAudio(&spec, NULL);
	check("priorite 5 prise : resultat de SDL_OpenAudio()", result == 0, result, "0");
	SDL_PauseAudio(0);
	OSTimeDly(30);
	check("priorite 5 prise : appels de la fonction en 300 ms", calls >= 8, calls, "8 au moins");
	stop = 1;
	while(stop == 1)
		OSTimeDly(1);
	out(2, "priorite 5 prise : SDL_CloseAudio()");
	SDL_CloseAudio();
	out(2, " : ok\n");
	SDL_Quit();
	return 0;
}
