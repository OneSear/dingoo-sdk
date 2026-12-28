/* Deux tâches se servent de fichiers en même temps. Aucune ligne ne doit être perdue ou abîmée :
 * - quand elles écrivent dans le même fichier, chacune pendant que l'écriture de l'autre attend la carte ;
 * - quand la plus prioritaire interrompt l'autre dans fwrite(), à n'importe quelle instruction ;
 * - quand chacune ouvre son fichier, la plus prioritaire interrompant l'autre dans fopen() ou open().
 * Puis elles demandent et rendent de la mémoire, la plus prioritaire interrompant l'autre à n'importe quelle instruction : chaque
 * bloc doit n'appartenir qu'à une tâche. */
#include "bench.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dingoo/fsys.h>
#include <dingoo/ucos2.h>

#define LINES 400
static const char text[] = "abcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static FILE* file;
static FILE* volatile second; /* fichier ouvert par la tâche prioritaire avec fopen() */
static volatile int second_fd; /* ou avec open() */
static volatile bool ended, idle, masked;
static volatile int count[2]; /* lignes écrites par chaque tâche */
static volatile int before, after; /* moment de l'interruption : nombre d'instructions depuis l'appel de fwrite(), ou depuis la
                                    * fin d'une écriture sur la carte. 0 : pas d'interruption. */
static OS_EVENT* arrival;

/* Le simulateur appelle cette fonction après le nombre d'instructions demandé. $27 contient l'adresse où reprendre. */
extern void interrupt(void);
#define REGISTERS "1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,24,25,27,31"
asm(".text\n.set noreorder\n.set noat\ninterrupt:\naddiu $29,$29,-144\n"
    ".irp r," REGISTERS "\nsw $\\r,16+4*\\r($29)\n.endr\n"
    "mfhi $8\nmflo $9\nsw $8,16($29)\nsw $9,120($29)\njal interrupted\nmove $4,$27\n"
    "lw $8,16($29)\nlw $9,120($29)\nmthi $8\nmtlo $9\n"
    ".irp r," REGISTERS "\nlw $\\r,16+4*\\r($29)\n.endr\n"
    "jr $27\naddiu $29,$29,144\n.set at\n.set reorder\n");
static void interrupt_after(int instructions) { sc(9010, (long)interrupt, instructions, 0); }
void interrupted(u32 place) {
	if(masked || place - 0x80A00000u >= 0x600000) /* interruptions coupées, ou hors de l'application : un peu plus tard */
		interrupt_after(100);
	else if(idle) {
		idle = false;
		OSSemPost(arrival); /* l'autre tâche passe tout de suite */
	}
}

/* L'application appelle les fonctions du firmware à travers un saut : le modifier les remplace */
extern void __dcache_writeback_all(void);
extern void __icache_invalidate_all(void);
static void* replace(void* function, void* other) {
	u32* jump = function;
	void* old = (void*)(0x80000000 | (*jump & 0x03FFFFFF) << 2);
	*jump = 0x08000000 | ((u32)other >> 2 & 0x03FFFFFF);
	__dcache_writeback_all(); /* le processeur ne voit le nouveau saut qu'une fois les caches vidés */
	__icache_invalidate_all();
	return old;
}
static u32 save_sr(void) {
	u32 old = masked;
	masked = true;
	return old;
}
static void restore_sr(u32 old) { masked = old; }
static int (*real_write)(const void*, size_t, size_t, void*);
static int slow_write(const void* data, size_t size, size_t number, void* stream) {
	int result;
	OSTimeDly(1);
	result = real_write(data, size, number, stream);
	if(after)
		interrupt_after(after);
	return result;
}

/* Une ligne : la tâche, son numéro et quelques lettres */
static int make(char* line, int who, int number) {
	return sprintf(line, "%c %d %.*s\n", "AB"[who], number, (number * 7 + who) % 60, text);
}
static void write_line(int who) {
	char line[80];
	int size = make(line, who, count[who]);
	if(before && !who)
		interrupt_after(before);
	fwrite(line, 1, size, file);
	count[who]++;
}
static void worker(void* data) {
	while(count[1] < LINES)
		write_line(1);
	ended = true;
	OSTaskDel(10);
}
static void urgent(void* data) {
	u8 error;
	for(;;) {
		idle = true;
		OSSemPend(arrival, 0, &error);
		write_line(1);
	}
}
static void opener(void* data) {
	u8 error;
	for(;;) {
		idle = true;
		OSSemPend(arrival, 0, &error);
		FILE* new = fopen("b.txt", "wb");
		fputs("b", new);
		second = new;
	}
}
static int create(const char* name) {
	int fd = open(name, O_WRONLY | O_CREAT | O_TRUNC);
	write(fd, name, 1);
	return fd;
}
static void creator(void* data) {
	u8 error;
	for(;;) {
		idle = true;
		OSSemPend(arrival, 0, &error);
		second_fd = create("b.txt");
	}
}
/* Mémoire : chaque tâche a ses blocs, et vérifie leur contenu avant de les rendre */
#define SLOTS 150
static struct {
	u8* memory;
	u16 size;
	u8 value;
} slot[2][SLOTS];
static volatile int lost, turns;
static void change(int who, u32 number) {
	int k = number % SLOTS, i;
	u8* p = slot[who][k].memory;
	if(p) {
		for(i = 0; i < slot[who][k].size; i++)
			lost += p[i] != (u8)(slot[who][k].value + i);
		free(p);
		slot[who][k].memory = NULL;
	} else {
		int size = number >> 8 & 15 ? number >> 12 & 127 : number >> 12 & 1023;
		p = malloc(size);
		slot[who][k].memory = p;
		slot[who][k].size = size;
		slot[who][k].value = number >> 24;
		for(i = 0; i < size; i++)
			p[i] = (u8)((number >> 24) + i);
	}
}
static u32 next(u32* seed) { return *seed = *seed * 1664525 + 1013904223; }
static void taker(void* data) {
	static u32 seed = 99;
	u8 error;
	for(;;) {
		idle = true;
		OSSemPend(arrival, 0, &error);
		change(1, next(&seed) >> 3);
		change(1, next(&seed) >> 3);
		turns++;
	}
}
static bool written(const char* name) {
	FILE* in = fopen(name, "rb");
	bool found = fgetc(in) != EOF;
	fclose(in);
	return found;
}

static void check(const char* name) {
	static char line[200], wanted[200], seen[2][20000];
	int good[2] = {0, 0}, wrong = 0, who, number;
	fclose(file);
	memset(seen, 0, sizeof seen);
	file = fopen("journal.txt", "rb");
	while(fgets(line, sizeof line, file)) {
		who = line[0] == 'B';
		number = atoi(line + 2);
		make(wanted, who, number);
		if(number >= 0 && number < count[who] && strcmp(line, wanted) == 0 && !seen[who][number]++)
			good[who]++;
		else
			wrong++;
	}
	fclose(file);
	sprintf(line, "%s : lignes justes : %d sur %d et %d sur %d, lignes abimees : %d : %s\n", name, good[0], count[0], good[1],
	    count[1], wrong, good[0] == count[0] && good[1] == count[1] && !wrong ? "ok" : "FAUX");
	out(2, line);
	count[0] = count[1] = 0;
}

int main(int argc, char** argv) {
	static OS_STK stack[1024];
	OS_STK* top = OS_STK_TOP(stack, 1024);
	int i, j;
	char line[100];
	u8 error;
	real_write = replace(fsys_fwrite, slow_write);
	replace(OSCPUSaveSR, save_sr);
	replace(OSCPURestoreSR, restore_sr);

	file = fopen("journal.txt", "wb");
	OSTaskCreate(worker, NULL, top, 10);
	while(count[0] < LINES)
		write_line(0);
	while(!ended)
		OSTimeDly(1);
	check("carte lente");

	arrival = OSSemCreate(0);
	file = fopen("journal.txt", "wb");
	OSTaskCreate(urgent, NULL, top, 10);
	for(i = 1; i < 400; i++)
		for(j = 0; j < 24; j++) {
			before = j & 1 ? i : 0;
			after = j & 1 ? 0 : i;
			write_line(0);
		}
	before = after = 0;
	while(!idle)
		OSTimeDly(1);
	OSTaskDel(10);
	idle = false;
	check("interruption a chaque instruction");

	/* fflush(NULL) écrit les octets en attente des fichiers ouverts : il doit connaître les deux */
	OSTaskCreate(opener, NULL, top, 10);
	for(i = 1, j = 0; i <= 2500; i++) {
		second = NULL;
		interrupt_after(i);
		file = fopen("a.txt", "wb");
		fputs("a", file);
		while(second == NULL);
		fflush(NULL);
		fsys_flush_cache(file); /* la taille des fichiers encore ouverts, pour ceux qui les ouvrent */
		j += written("a.txt") && written("b.txt");
		fclose(file);
		fclose(second);
	}
	OSTaskDel(10);
	sprintf(line, "deux fopen() a la fois : fichiers connus : %d fois sur 2500 : %s\n", j, j == 2500 ? "ok" : "FAUX");
	out(2, line);

	/* Chaque open() doit donner un fichier différent */
	OSTaskCreate(creator, NULL, top, 10);
	for(i = 5000, j = 0; i > 0; i--) {
		int fd;
		second_fd = -1;
		interrupt_after(i);
		fd = create("a.txt");
		while(second_fd == -1);
		j += close(fd) == 0 && close(second_fd) == 0 && written("a.txt") && written("b.txt");
	}
	OSTaskDel(10);
	sprintf(line, "deux open() a la fois : fichiers ecrits et fermes : %d fois sur 5000 : %s\n", j, j == 5000 ? "ok" : "FAUX");
	out(2, line);

	u32 seed = 7;
	OSTaskCreate(taker, NULL, top, 10);
	for(i = 0; i < 60000; i++) {
		interrupt_after(i % 700 + 1);
		change(0, next(&seed) >> 3);
	}
	while(!idle)
		OSTimeDly(1);
	OSTaskDel(10);
	for(i = 0; i < 2; i++)
		for(j = 0; j < SLOTS; j++)
			if(slot[i][j].memory)
				change(i, j);
	sprintf(line, "malloc() et free() dans les deux : octets abimes : %d, %s : %s\n", lost,
	    turns > 10000 ? "plus de 10 000 interruptions" : "trop peu d'interruptions", !lost && turns > 10000 ? "ok" : "FAUX");
	out(2, line);
	OSSemDel(arrival, OS_DEL_ALWAYS, &error);
	return 0;
}
