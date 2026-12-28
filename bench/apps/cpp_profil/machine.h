/* Une petite machine imaginaire, avec ce qui fait travailler un émulateur : un processeur de 8 bits, dont chaque accès à la mémoire
 * peut tomber sur la mémoire vive, sur un registre ou sur la cartouche, et un écran fait de motifs de 8×8 points. */
#ifndef MACHINE_H
#define MACHINE_H
#include "bench.h"

struct machine {
	u8 a, y, flags;
	u16 x, pc, sp;
	u8 ram[0x2000], cartridge[0x4000];
	u8 port[16];
	u32 port_uses;
	u8 screen[240][256];
};
enum { ZERO = 1, CARRY = 2, MINUS = 4 };

/* Les deux fichiers emploient cette fonction : le compilateur la met dans chacun, et l'éditeur de liens n'en garde qu'une. */
__attribute__((noinline)) inline u8 port_read(machine& m, u32 n) {
	m.port_uses++;
	if(n == 7)
		return m.port_uses;
	if(n & 8)
		return m.port[n] ^ m.port[n & 7];
	return m.port[n];
}

void processor_run(machine& m, u32 count);
void screen_draw(machine& m);
#endif
