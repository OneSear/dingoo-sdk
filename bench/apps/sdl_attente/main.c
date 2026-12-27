/* Attentes et horloges dans une vraie application, comparées à l'heure exacte du mini-firmware. L'application est lancée deux
 * fois : avec le compteur qui fait les ticks, puis sans lui (sdl_attente_repli), comme sur une console où le SDK ne le trouverait
 * pas. */
#include "bench.h"
#include <SDL.h>
#include <time.h>
#include <sys/time.h>
#include <dingoo/time.h>

/* La fonction du firmware, et non la macro du SDK : microsecondes, 500 de plus à chaque appel */
static u32 exact(void) { return (GetTickCount)(); }

#define NONE (1 << 30)
static int least = NONE, most = -NONE;
static void keep(int us) {
	if(us < least)
		least = us;
	if(us > most)
		most = us;
}
/* Durée depuis t, pour SDL : elle compte 10,01 ms par tick, alors que ceux du mini-firmware durent 10 ms */
static int since(u32 t) { return (exact() - 500 - t) * 1001ull / 1000; }
static void show(const char* what) {
	out(2, what);
	out(2, " : de ");
	out(2, least < 0 ? "-" : "");
	outu(2, least < 0 ? -least : least, 0);
	out(2, " a ");
	out(2, most < 0 ? "-" : "");
	outu(2, most < 0 ? -most : most, 0);
	out(2, " us\n");
	least = NONE;
	most = -NONE;
}

int main(int argc, char** argv) {
	u32 i, t;
	struct timeval tv;
	SDL_Init(SDL_INIT_VIDEO);

	for(i = 0; i < 1000; i++) {
		udelay(rnd() % 20000);
		t = exact();
		keep(clock() * (1000000 / CLOCKS_PER_SEC) - t);
	}
	show("clock(), erreur");
	for(i = 0; i < 1000; i++) {
		udelay(rnd() % 20000);
		t = exact();
		keep(GetTickCount() - t);
	}
	show("GetTickCount(), erreur");
	for(i = 0; i < 1000; i++) {
		udelay(rnd() % 20000);
		t = exact();
		gettimeofday(&tv, 0);
		keep(tv.tv_sec * 1000000 + tv.tv_usec - t);
	}
	show("gettimeofday(), erreur");

	for(i = 1; i <= 300; i++) {
		u32 ms = i % 60 + 1;
		udelay(rnd() % 10000);
		t = exact();
		SDL_Delay(ms);
		keep(since(t) - ms * 1000);
	}
	show("SDL_Delay(1 a 60 ms), duree en trop");
	for(i = 0; i < 20; i++) {
		udelay(rnd() % 10000);
		t = exact();
		SDL_Delay(500 + i * 37);
		keep(since(t) - (500 + i * 37) * 1000);
	}
	show("SDL_Delay(500 a 1 203 ms), duree en trop");

	/* La boucle habituelle d'un jeu, à une image toutes les 16 ms, avec 1 à 9 ms de calcul */
	t = exact();
	for(i = 0; i < 600; i++) {
		Uint32 start = SDL_GetTicks(), passed;
		udelay(1000 + rnd() % 8000);
		passed = SDL_GetTicks() - start;
		if(passed < 16)
			SDL_Delay(16 - passed);
	}
	keep(since(t) / 600);
	show("Jeu a une image toutes les 16 ms, duree moyenne d'une image");
	SDL_Quit();
	return 0;
}
