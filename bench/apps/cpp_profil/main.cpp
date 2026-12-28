/* Profil d'exécution (dingoo_sdk/doc/gcc12.txt) : un petit émulateur (machine.h) fait tourner une cartouche.
 * cpp_profil est compilé par GCC 4.1.2 et cpp_profil_gcc12 par GCC 12. Pour cpp_profil_appris, GCC 12 le compile d'après les
 * compteurs qu'il a écrits lui-même en faisant tourner une AUTRE cartouche : le fichier autre.txt le demande. Les trois doivent
 * donner les mêmes résultats ; seule la durée change. */
#include "machine.h"
#include <stdio.h>
#include <string.h>

/* Une cartouche au hasard : les instructions, dont certaines reviennent bien plus souvent que d'autres, puis des motifs où un quart
 * des lignes sont vides. */
static void fill(machine& m, bool other) {
	static const u8 often[2][16] = {
	    {1, 2, 2, 3, 4, 4, 5, 6, 8, 9, 9, 11, 11, 13, 22, 28}, {1, 2, 4, 4, 4, 5, 6, 7, 8, 9, 9, 10, 11, 12, 14, 24}};
	u32 i, k;
	memset(&m, 0, sizeof m);
	for(i = 0; i < sizeof m.ram; i++)
		m.ram[i] = rnd();
	for(i = 0; i < sizeof m.cartridge; i++) {
		k = rnd();
		m.cartridge[i] = k & 0x700 ? often[other][k >> 4 & 15] : k >> 16;
	}
	for(i = 0; i < 0x1000; i += 4)
		if(!(rnd() & 3))
			memset(m.cartridge + i, 0, 4);
	m.sp = 0xFFF;
}

static machine m;
int main(void) {
	FILE* other = fopen("autre.txt", "r");
	u32 i, k, time[2] = {0, 0}, sum = 0;
	if(other) {
		rs_ = 0x87654321;
		fclose(other);
	}
	fill(m, other != 0);
	for(i = 0; i < 12; i++) {
		u32 c = CYC();
		for(k = 0; k < 200; k++) { /* un programme au hasard finit vite par tourner en rond : il repart d'ailleurs */
			m.pc = rnd();
			processor_run(m, 100);
		}
		time[0] += CYC() - c;
		c = CYC();
		screen_draw(m);
		time[1] += CYC() - c;
		sum = 31 * sum + crc(m.screen, sizeof m.screen) + crc(m.ram, sizeof m.ram) + m.a + m.x + m.pc + m.port_uses;
	}
	out(2, "resultat : ");
	outx(2, sum);
	out(2, "\n");
	row("processeur, 20 000 instructions", time[0] / 12);
	row("ecran, 960 motifs et 64 objets", time[1] / 12);
	return 0;
}
