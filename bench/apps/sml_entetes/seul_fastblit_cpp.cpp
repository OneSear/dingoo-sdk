#include <dingoo/fastblit.h>
/* Copie de petites images et mélange des lignes de pixels, de et vers des adresses paires quelconques, et compare à un modèle
 * simple. Renvoie le nombre de pixels faux. */
static uint16_t from[400], to[400];
static uint16_t was(int i) { return i * 40503 >> 3; }

static uint16_t blend(int s, int d, int level) {
	static const int shift[3] = {11, 5, 0}, mask[3] = {31, 63, 31};
	int color = 0;
	for(int i = 0; i < 3; i++) {
		int a = s >> shift[i] & mask[i], b = d >> shift[i] & mask[i];
		color |= (b + ((a - b) * level >> 5)) << shift[i];
	}
	return color;
}

extern "C" int fastblit_cpp(void) {
	static const int levels[5] = {0, 5, 16, 31, 32};
	int bad = 0;
	for(int i = 0; i < 400; i++)
		from[i] = i * 771 + 1;
	for(int w = 0; w <= 70; w++)
		for(int a = 0; a < 18; a++) {
			int b = (w + a) & 3, i;
			for(i = 0; i < 400; i++)
				to[i] = was(i);
			__copy_16bit_image((uint8_t*)(to + a), (const uint8_t*)(from + b), w, 3, (w + 5) * 2, (w + 2) * 2);
			for(i = 0; i < 400; i++) {
				int x = i < a ? w : (i - a) % (w + 5), y = i < a ? 3 : (i - a) / (w + 5);
				bad += to[i] != (x < w && y < 3 ? from[b + y * (w + 2) + x] : was(i));
			}
		}
	for(int n = 0; n <= 20; n++)
		for(int k = 0; k < 20; k++) {
			int a = k & 1, b = k >> 1 & 1, level = levels[k >> 2], i;
			for(i = 0; i < 40; i++)
				to[i] = was(i);
			__blend_rgb565(to + a + 1, from + b, n, level, 0, 0);
			for(i = 0; i < 40; i++)
				bad += to[i] != (i > a && i <= a + n ? blend(from[i - a - 1 + b], was(i), level) : was(i));
		}
	return bad;
}
