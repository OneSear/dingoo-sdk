/* SDL_BuildAudioCVT() et SDL_ConvertAudio() : toutes les conversions entre 6 formats et 4 fréquences, de 1, 2, 4 ou 6 voies vers 1 ou 2,
 * ce que joue la console. Celles qui gardent les voies et celles d'une voie vers deux sont comparées au même calcul, fait ici
 * échantillon par échantillon ; les autres ont une somme. Rien ne doit être écrit après la place annoncée. */
#include "bench.h"
#include <SDL.h>
#include <string.h>

#define FRAMES 40
static const Uint16 formats[6] = {AUDIO_U8, AUDIO_S8, AUDIO_U16LSB, AUDIO_S16LSB, AUDIO_U16MSB, AUDIO_S16MSB};
static const char* const names[6] = {"U8", "S8", "U16LSB", "S16LSB", "U16MSB", "S16MSB"};
static const u8 voices[4] = {1, 2, 4, 6};
static const int rates[4] = {11025, 22050, 32000, 44100};
static u8 source[FRAMES * 12], work[FRAMES * 12 * 2 * 2 * 4 + 64];

/* Un échantillon, de -32768 à 32767 */
static int get(const u8* p, int format) {
	int v = (format & 0xFF) == 8 ? p[0] << 8 : format & 0x1000 ? p[0] << 8 | p[1] : p[1] << 8 | p[0];
	return format & 0x8000 ? (Sint16)v : v - 32768;
}

int main(int argc, char** argv) {
	int f, g, v, w, r, s, i, k, tried, wrong, larger = 0;
	u32 start, total = 0, sums;
	SDL_Init(0);
	for(i = 0; i < sizeof source; i++)
		source[i] = rnd() >> 7;
	for(f = 0; f < 6; f++)
		for(g = 0; g < 6; g++) {
			tried = wrong = sums = 0;
			for(v = 0; v < 4; v++)
				for(w = 0; w < 2; w++)
					for(r = 0; r < 4; r++)
						for(s = 0; s < 4; s++) {
							const int from = voices[v] * (f < 2 ? 1 : 2), to = voices[w] * (g < 2 ? 1 : 2);
							SDL_AudioCVT cvt;
							int room, times = 1, parts = 1, bad = 0;
							if(SDL_BuildAudioCVT(&cvt, formats[f], voices[v], rates[r], formats[g], voices[w], rates[s]) < 0)
								continue;
							tried++;
							while(rates[r] * times * 2 / 100 <= rates[s] / 100)
								times *= 2;
							while(rates[s] * parts * 2 / 100 <= rates[r] / 100)
								parts *= 2;
							cvt.buf = work;
							cvt.len = FRAMES * from;
							room = cvt.len * cvt.len_mult;
							memcpy(work, source, cvt.len);
							memset(work + room, 0x5A, 64);
							start = CYC();
							SDL_ConvertAudio(&cvt);
							total += CYC() - start;
							sums = sums * 31 + crc(work, cvt.len_cvt);
							for(i = 0; i < 64; i++)
								bad |= work[room + i] != 0x5A;
							bad |= cvt.len_cvt != FRAMES * times / parts * to;
							larger += room > cvt.len && room > cvt.len_cvt;
							for(i = 0; i < FRAMES * times / parts && !bad; i++)
								for(k = 0; k < voices[w]; k++) {
									const u8* p = source + i / times * parts * from;
									int size = f < 2 ? 1 : 2, a, b = get(work + i * to + k * (g < 2 ? 1 : 2), formats[g]);
									if(v == w)
										a = get(p + k * size, formats[f]);
									else if(v == 0 && w == 1)
										a = get(p, formats[f]);
									else
										break;
									if(g < 2)
										a &= ~255;
									bad |= a != b;
								}
							wrong += bad;
						}
			if(wrong) {
				out(2, names[f]), out(2, " vers "), out(2, names[g]), out(2, " : FAUX pour "), outu(2, wrong, 0), out(2, " conversions sur "),
				    outu(2, tried, 0), out(2, "\n");
			} else {
				out(2, names[f]), out(2, " vers "), out(2, names[g]), out(2, " : "), outu(2, tried, 0), out(2, " conversions, somme "), outx(2, sums), out(2, ", ok\n");
			}
		}
	row("toutes ces conversions", total);
	out(2, "conversions qui demandent plus de place que le son avant et apres : "), outu(2, larger, 0), out(2, "\n");
	SDL_Quit();
	return 0;
}
