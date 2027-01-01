/* Deux tâches qui se croisent : la plus prioritaire interrompt l'autre, qui est dans l'application, à l'instruction demandée */
#ifndef INTERRUPTION_H
#define INTERRUPTION_H
#include "bench.h"
#include <dingoo/ucos2.h>

static OS_EVENT* arrival;     /* la tâche prioritaire attend ce sémaphore, avec idle vrai */
static volatile bool idle;
static volatile bool masked;  /* interruptions coupées par l'application */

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
static inline void watch_interrupts(void) {
	replace(OSCPUSaveSR, save_sr);
	replace(OSCPURestoreSR, restore_sr);
}
#endif
