/* SDL_MixAudio() en 16 bits : résultat comparé à la définition de SDL, à tous les alignements, et durée. */
#include "bench.h"
#include "SDL.h"
static u8 src[1030] __attribute__((aligned(32))), dst[1030] __attribute__((aligned(32))), model[1030];
static int get(const u8* p) { return (int16_t)(p[0] | p[1] << 8); }

int main(void) {
	u32 bad = 0, done = 0, c;
	int volume, k, i;
	for(volume = 0; volume <= 128; volume += volume < 4 || volume > 123 ? 1 : 13)
		for(k = 0; k < 256; k++) {
			const u8* from = src + (k & 3);
			const int shift = k >> 2 & 3, bytes = (1000 + rnd() % 24) & ~1;
			for(i = 0; i < (int)sizeof src; i++) {
				src[i] = rnd() >> 3;
				dst[i] = model[i] = rnd() >> 5;
			}
			if(k & 16) /* sons au maximum, qui saturent */
				for(i = k & 1; i + 1 < (int)sizeof src; i += 2) {
					src[i] = k & 32 ? 0xFF : 0;
					src[i + 1] = k & 32 ? 0x7F : 0x80;
				}
			for(i = 0; i < bytes; i += 2) {
				int v = get(model + shift + i) + get(from + i) * volume / 128;
				v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
				model[shift + i] = v;
				model[shift + i + 1] = v >> 8;
			}
			SDL_MixAudio(dst + shift, from, bytes, volume);
			done++;
			bad += crc(dst, sizeof dst) != crc(model, sizeof model);
		}
	outu(1, done, 0);
	out(1, " melanges, faux : ");
	outu(1, bad, 0);
	out(1, "\n");
	for(i = 0; i < (int)sizeof src; i++) {
		src[i] = rnd() & 0x0F;
		dst[i] = 0;
	}
	WARMRUN(c, SDL_MixAudio(dst, src, 1000, 128));
	row("SDL_MixAudio(), 500 valeurs, volume maximal", c);
	WARMRUN(c, SDL_MixAudio(dst, src, 1000, 90));
	row("SDL_MixAudio(), 500 valeurs, volume de 90 sur 128", c);
	return 0;
}
