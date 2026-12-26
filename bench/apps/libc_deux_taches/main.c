/* Deux tâches écrivent des lignes dans le même fichier, comme dans un journal, et chacune travaille pendant que l'écriture de
 * l'autre attend la carte. Aucune ligne ne doit être perdue ou abîmée. */
#include "bench.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dingoo/fsys.h>
#include <dingoo/ucos2.h>

#define LINES 400
static const char text[] = "abcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static FILE* file;
static volatile bool ended;

/* L'application appelle les fonctions du firmware à travers un saut : le modifier les remplace */
static int (*real_write)(const void*, size_t, size_t, void*);
static int slow_write(const void* data, size_t size, size_t count, void* stream) {
	OSTimeDly(1);
	return real_write(data, size, count, stream);
}
static void hook(void) {
	u32* jump = (u32*)fsys_fwrite;
	real_write = (void*)(0x80000000 | (*jump & 0x03FFFFFF) << 2);
	*jump = 0x08000000 | ((u32)slow_write >> 2 & 0x03FFFFFF);
}

static void write_lines(char name) {
	int i;
	for(i = 0; i < LINES; i++)
		fprintf(file, "%c %d %.*s\n", name, i, (i * 7 + name) % 60, text);
}
static void worker(void* data) {
	write_lines('B');
	ended = true;
	OSTaskDel(10);
}

int main(int argc, char** argv) {
	static OS_STK stack[1024];
	static char line[200], wanted[200];
	int next[2] = {0, 0}, wrong = 0, who;
	hook();
	file = fopen("journal.txt", "wb");
	OSTaskCreate(worker, NULL, (OS_STK*)((uintptr_t)&stack[1023] & ~7), 10);
	write_lines('A');
	while(!ended)
		OSTimeDly(1);
	fclose(file);

	file = fopen("journal.txt", "rb");
	while(fgets(line, sizeof line, file)) {
		who = line[0] == 'B';
		sprintf(wanted, "%c %d %.*s\n", "AB"[who], next[who], (next[who] * 7 + "AB"[who]) % 60, text);
		if(next[who] < LINES && strcmp(line, wanted) == 0)
			next[who]++;
		else
			wrong++;
	}
	fclose(file);
	sprintf(line, "lignes justes : %d et %d sur %d, lignes abimees : %d : %s\n", next[0], next[1], LINES, wrong,
	    next[0] == LINES && next[1] == LINES && !wrong ? "ok" : "FAUX");
	out(2, line);
	return 0;
}
