/* pcmdiff : compare des sons PCM 16 bits au premier de la liste, écart maximal et écart moyen. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int main(int ac, char** av) {
	for(int i = 2; i < ac; i++) {
		FILE *a = fopen(av[1], "rb"), *b = fopen(av[i], "rb");
		int16_t x, y;
		long n = 0, max = 0;
		double sum = 0;
		if(!a || !b) {
			perror("pcmdiff");
			return 2;
		}
		while(fread(&x, 2, 1, a) == 1 && fread(&y, 2, 1, b) == 1) {
			long d = labs((long)x - y);
			if(d > max)
				max = d;
			sum += d;
			n++;
		}
		printf("%s : ecart maximal %ld, ecart moyen %.3f sur 32767 (%ld valeurs)\n", av[i], max, n ? sum / n : 0, n);
		fclose(a);
		fclose(b);
	}
	return 0;
}
