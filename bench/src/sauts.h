/* Les trois sauts que le firmware met au début de la mémoire : celui des adresses sans page (0x80000000), celui des autres erreurs
 * (0x80000180) et celui des interruptions (0x80000200). L'écran d'erreur du SDK remplace les deux premiers. */
#include "bench.h"

static const char* jumps(void) {
	const u32 *first = (const u32*)0x80000000, *second = (const u32*)0x80000180, *third = (const u32*)0x80000200;
	u32 i, same = 0, replaced;
	for(i = 0; i < 4; i++) {
		if(first[i] != second[i])
			return "  sauts : FAUX, les deux premiers sont differents\n";
		same += first[i] == third[i];
	}
	/* jr $26 et nop ne changent pas, ni le registre des deux premières instructions, lui $26 et addiu $26, $26 */
	replaced = first[0] >> 16 == 0x3C1A && first[1] >> 16 == 0x275A && first[2] == third[2] && first[3] == third[3] &&
	           (first[0] << 16) + (int16_t)first[1] >= 0x80A00000u;
	return same == 4 ? "  sauts du firmware\n" : replaced ? "  sauts remplaces, sauf celui des interruptions\n" : "  sauts : FAUX\n";
}
