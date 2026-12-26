#include <dingoo/fastmem.h>
/* Copie n valeurs, de et vers des adresses paires quelconques, puis à l'envers. Renvoie le nombre de valeurs fausses. */
extern "C" int fastmem_cpp(void) {
	static uint16_t from[80], to[80];
	int n, a, b, i, bad = 0;
	for(i = 0; i < 80; i++)
		from[i] = i * 771 + 1;
	for(n = 0; n <= 70; n++)
		for(a = 0; a < 2; a++)
			for(b = 0; b < 2; b++) {
				for(i = 0; i < 80; i++)
					to[i] = 0;
				__copy_16bit(to + a + 1, from + b, n);
				for(i = 0; i < 80; i++)
					bad += to[i] != (i > a && i <= a + n ? from[i - a - 1 + b] : 0);
				__copy_16bit_reverse(to + a + 1, from + b, n);
				for(i = 0; i < 80; i++)
					bad += to[i] != (i > a && i <= a + n ? from[b + n - 1 - (i - a - 1)] : 0);
			}
	return bad;
}
