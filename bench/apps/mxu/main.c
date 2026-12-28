/* mxu_usable() : la réponse de la bibliothèque, le temps qu'elle prend et la mémoire qu'elle rend. Puis des moments où l'essai ne
 * peut pas avoir lieu : question posée par une tâche plus prioritaire que la sienne, priorités toutes prises, mémoire pleine. */
#include "bench.h"
#include "memoire.h"

/* Une seconde copie, qui peut oublier sa réponse */
#define mxu_usable usable_again
#include "../../../dingoo_sdk/src/libc/mxu.c"
#undef mxu_usable
extern bool mxu_usable();

static void answer(const char* when, bool usable, u32 since) {
	out(2, when);
	out(2, usable ? " : oui, en " : " : non, en ");
	outu(2, (BENCH_NOW - since) / 1000, 0);
	out(2, " ms\n");
}
static void ask(const char* when) {
	u32 since = BENCH_NOW;
	_mxu_answer = 0;
	answer(when, usable_again(), since);
}

static OS_STK stacks[18][256] __attribute__((aligned(8)));
static void urgent(void* data) {
	ask("tache de priorite 5");
	OSTaskDel(0xFF);
}
static void asleep(void* data) {
	for(;;)
		OSTimeDly(1000);
}

int main(void) {
	static void* blocks[64];
	u32 before = memory(), since = BENCH_NOW, cycles;
	int i, size, count = 0;
	bool usable = mxu_usable();
	answer("mxu_usable()", usable, since);
	since = BENCH_NOW;
	cycles = CYC();
	usable = mxu_usable();
	cycles = CYC() - cycles;
	answer("deuxieme appel", usable, since);
	out(2, "ROW|mxu_usable(), une fois la reponse connue|");
	outu(2, cycles, 0);
	out(2, "\n");
	outu(2, memory() - before, 0);
	out(2, " octets de plus reserves\n");

	ask("tache principale");
	os_task_create(urgent, NULL, stacks[0], 256, 5);
	OSTimeDly(5);
	for(size = 1 << 20; size >= 512; size /= 2)
		while(count < 64 && (blocks[count] = malloc(size)))
			count++;
	ask("memoire pleine");
	while(count--)
		free(blocks[count]);
	for(i = 0; i < 18; i++)
		os_task_create(asleep, NULL, stacks[i], 256, 5 + i);
	ask("priorites 5 a 22 prises");
	for(i = 0; i < 18; i++)
		OSTaskDel(5 + i);
	ask("priorites rendues");
	outu(2, memory() - before, 0);
	out(2, " octets de plus reserves\n");
	return 0;
}
