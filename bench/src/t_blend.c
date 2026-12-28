/* Transparence de dingoo/fastblit.h : tous les niveaux de 0 à 32, des lignes de 0 à 199 pixels qui commencent n'importe où, chaque
 * pixel comparé au calcul composante par composante. Puis durée par pixel selon la longueur. */
#include "bench.h"
#include <dingoo/fastblit.h>

static u16 src[320 * 240] __attribute__((aligned(32))), dst[320 * 240] __attribute__((aligned(32))), model[320];

static int mix(int from, int to, int level) { return (from * (32 - level) + to * level) >> 5; }
static u16 blend(int d, int s, int level) {
	return mix(d >> 11, s >> 11, level) << 11 | mix(d >> 5 & 63, s >> 5 & 63, level) << 5 | mix(d & 31, s & 31, level);
}

static void image(int shift) {
	int y;
	for(y = 0; y < 240; y++) {
		int next = y < 239 ? 320 : 0;
		__blend_rgb565(dst + y * 320 + shift, src + y * 320, 320 - shift, 10, next, next);
	}
}

/* Une seule copie de la boucle, pour que le troisième appel la trouve dans le cache */
static __attribute__((noinline)) void line(int n) { __blend_rgb565(dst, src, n, 10, 0, 0); }

int main(void) {
	u32 c, bad = 0, rows = 0, sum = 0;
	int level, i, k, n;
	for(level = 0; level <= 32; level++)
		for(k = 0; k < 100; k++, rows++) {
			int a = rnd() >> 4 & 3, b = rnd() >> 7 & 3;
			n = (rnd() >> 3) % (k & 1 ? 40 : 200);
			for(i = 0; i < 260; i++) {
				src[i] = rnd() >> 9;
				dst[i] = model[i] = rnd() >> 7;
			}
			for(i = 0; i < n; i++)
				model[a + i] = blend(model[a + i], src[b + i], level);
			__blend_rgb565(dst + a, src + b, n, level, 0, 0);
			for(i = 0; i < 260 && dst[i] == model[i]; i++) {
			}
			bad += i < 260;
			sum = sum * 31 + crc(dst, 520);
		}
	outu(1, rows, 0);
	out(1, " lignes, fausses : ");
	outu(1, bad, 0);
	out(1, ", empreinte ");
	outx(1, sum);
	out(1, "\n");
	for(i = 0; i < 320 * 240; i++)
		src[i] = rnd() >> 9;
	COLDRUN(c, image(0));
	row("image 320x240", c);
	COLDRUN(c, image(1));
	row("image 320x240 decalee d'un pixel", c);
	for(n = 8; n <= 256; n *= 2) {
		static char name[] = "ligne de ... pixels en cache";
		name[9] = n < 100 ? ' ' : '0' + n / 100;
		name[10] = n < 10 ? ' ' : '0' + n / 10 % 10;
		name[11] = '0' + n % 10;
		WARMRUN(c, line(n));
		row(name, c);
	}
	return 0;
}
