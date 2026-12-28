/* Mémoire qu'une petite application a réservée, d'après le mini-firmware et le SDK */
#ifndef MEMOIRE_H
#define MEMOIRE_H
#include "bench.h"

/* Mémoire demandée à malloc() et pas encore rendue : les petits blocs, que le SDK compte lui-même, puis les autres d'après l'en-tête
 * que le mini-firmware met devant chaque bloc. Ni les tables de 1028 octets où le SDK note l'adresse des blocs, ni les blocs où il
 * découpe les petits, de 31 octets et de plusieurs fois 1056, ne comptent. */
extern size_t _pool_used(void);
static inline u32 memory(void) {
	const u32* p = (const u32*)0x81025820;
	u32 total = _pool_used();
	for(; p[1] == 0x600DB10Cu || p[1] == 0xF4EEB10Cu; p += (p[0] + 71 & ~31u) / 4)
		if(p[1] == 0x600DB10Cu && p[0] != 1028 && (p[0] < 8 * 1056 || (p[0] - 31) % 1056))
			total += p[0];
	return total;
}
#endif
