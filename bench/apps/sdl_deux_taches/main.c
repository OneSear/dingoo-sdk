/* Une tâche plus prioritaire, comme celle du son, appelle SDL_PushEvent() pendant que le programme se sert de la file des événements :
 * elle l'interrompt à n'importe quelle instruction. Chaque événement doit arriver une fois, et dans l'ordre où sa tâche l'a envoyé. */
#include "bench.h"
#include "interruption.h"
#include <SDL.h>
#include <string.h>

static volatile int sent[2], turns;
static int received[2], lost, strange;

static int push(int who) {
	SDL_Event e;
	memset(&e, 0, sizeof e);
	e.type = SDL_USEREVENT + who;
	e.user.code = sent[who];
	e.user.data1 = (void*)~sent[who];
	if(SDL_PushEvent(&e) < 0)
		return 0;
	sent[who]++;
	return 1;
}
static void sound(void* data) {
	u8 error;
	for(;;) {
		idle = true;
		OSSemPend(arrival, 0, &error);
		push(1);
		turns++;
	}
}
static int take(u32 mask, int max) {
	SDL_Event e[3];
	int n = SDL_PeepEvents(e, max, SDL_GETEVENT, mask), i;
	for(i = 0; i < n; i++) {
		u32 who = e[i].type - SDL_USEREVENT;
		int code = e[i].user.code;
		if(who > 1 || e[i].user.data1 != (void*)~code)
			strange++;
		else {
			if(code != received[who])
				lost++;
			received[who] = code + 1;
		}
	}
	return n;
}
static void check(const char* what, int got, int expected) {
	out(2, what);
	if(got == expected)
		out(2, " : ok\n");
	else
		out(2, " : FAUX, "), outu(2, got, 1), out(2, " au lieu de "), outu(2, expected, 1), out(2, "\n");
}

int main(int argc, char** argv) {
	static OS_STK stack[1024];
	u8 error;
	int i, j;

	SDL_Init(SDL_INIT_VIDEO);
	while(take(SDL_ALLEVENTS, 1) > 0);
	lost = strange = received[0] = received[1] = 0;
	arrival = OSSemCreate(0);
	watch_interrupts();
	OSTaskCreate(sound, NULL, OS_STK_TOP(stack, 1024), 10);
	for(i = 1; i <= 600; i++) /* instructions avant l'interruption */
		for(j = 0; j < 8; j++) {
			interrupt_after(i);
			if(j & 1)
				take(j & 2 ? SDL_EVENTMASK(SDL_USEREVENT) : SDL_EVENTMASK(SDL_USEREVENT + 1), 1 + (j >> 2));
			else if(j & 2)
				take(SDL_ALLEVENTS, 2);
			else
				push(0);
			SDL_PeepEvents(NULL, 0, SDL_PEEKEVENT, SDL_ALLEVENTS);
		}
	while(!idle)
		OSTimeDly(1);
	OSTaskDel(10);
	while(take(SDL_ALLEVENTS, 3) > 0);
	check("interruptions, au moins 2000", turns >= 2000, 1);
	check("evenements du programme", received[0], sent[0]);
	check("evenements de l'autre tache", received[1], sent[1]);
	check("perdus, en double ou dans le desordre", lost, 0);
	check("abimes", strange, 0);
	OSSemDel(arrival, OS_DEL_ALWAYS, &error);
	SDL_Quit();
	return 0;
}
