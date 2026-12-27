/* Attentes et horloges dans une vraie application, comparées à l'heure exacte du petit firmware. L'application est lancée deux
 * fois : avec le compteur fin que lance le SDK, puis sans lui (sdl_attente_repli), comme sur une console où il ne tournerait
 * pas : il ne reste alors que les pas du système, de 10,01 ms. */
#include "bench.h"
#include <SDL.h>
#include <time.h>
#include <unistd.h>
#include <sys/time.h>
#include <dingoo/time.h>

static u32 exact(void) { return BENCH_NOW; }

#define NONE (1 << 30)
static int least = NONE, most = -NONE;
static void keep(int us) {
	if(us < least)
		least = us;
	if(us > most)
		most = us;
}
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
/* Une horloge du SDK ne part pas du même instant que celle du firmware : seule compte la variation de leur écart */
static int first;
static void drift(u32 i, int difference) {
	if(i == 0)
		first = difference;
	keep(difference - first);
}

int main(int argc, char** argv) {
	u32 i, t, late = 0;
	struct timeval tv;
	SDL_Init(SDL_INIT_VIDEO);

	for(i = 0; i < 1000; i++) {
		udelay(rnd() % 20000);
		t = exact();
		drift(i, clock() * (1000000 / CLOCKS_PER_SEC) - t);
	}
	out(2, _ticks_fine() ? "Compteur fin : en marche\n" : "Compteur fin : absent\n");
	show("clock(), variation de l'ecart avec l'heure exacte");
	for(i = 0; i < 1000; i++) {
		udelay(rnd() % 20000);
		t = exact();
		drift(i, GetTickCount() - t);
	}
	show("GetTickCount(), variation de l'ecart");
	for(i = 0; i < 1000; i++) {
		udelay(rnd() % 20000);
		t = exact();
		gettimeofday(&tv, 0);
		drift(i, tv.tv_sec * 1000000 + tv.tv_usec - t);
	}
	show("gettimeofday(), variation de l'ecart");
	for(i = 0; i < 1000; i++) {
		udelay(rnd() % 20000);
		t = exact();
		drift(i, SDL_GetTicks() * 1000 - t);
	}
	show("SDL_GetTicks(), variation de l'ecart");
	udelay(1500000);
	out(2, "time(), secondes depuis l'allumage : ");
	outu(2, time(0), 0);
	out(2, ", heure exacte : ");
	outu(2, exact() / 1000000, 0);
	out(2, "\n");

	for(i = 0; i < 300; i++) {
		u32 us = rnd() % 30000;
		udelay(rnd() % 10000);
		t = exact();
		usleep(us);
		keep(exact() - t - us);
	}
	show("usleep(0 a 30 ms), duree en trop");
	for(i = 1; i <= 300; i++) {
		u32 ms = i % 60 + 1;
		udelay(rnd() % 10000);
		t = exact();
		SDL_Delay(ms);
		keep(exact() - t - ms * 1000);
	}
	show("SDL_Delay(1 a 60 ms), duree en trop");
	for(i = 0; i < 20; i++) {
		udelay(rnd() % 10000);
		t = exact();
		SDL_Delay(500 + i * 37);
		keep(exact() - t - (500 + i * 37) * 1000);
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
	keep((exact() - t) / 600);
	show("Jeu a une image toutes les 16 ms, duree moyenne d'une image");

	/* Un émulateur à 60 images par seconde : chaque image a son moment prévu, et le temps qui reste est attendu avec usleep() */
	gettimeofday(&tv, 0);
	t = exact();
	for(i = 1; i <= 600; i++) {
		struct timeval now;
		int left;
		udelay(1000 + rnd() % 12000);
		gettimeofday(&now, 0);
		left = i * 50000 / 3 - ((now.tv_sec - tv.tv_sec) * 1000000 + now.tv_usec - tv.tv_usec);
		if(left > 0)
			usleep(left);
		else
			late++;
		keep(exact() - t - i * 50000 / 3);
	}
	show("Emulateur a 60 images par seconde, ecart avec le moment prevu de chaque image");
	out(2, "   images en retard : ");
	outu(2, late, 0);
	out(2, "\n");
	SDL_Quit();
	return 0;
}
