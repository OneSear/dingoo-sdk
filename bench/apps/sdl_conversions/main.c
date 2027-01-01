/* SDL_BuildAudioCVT() et SDL_ConvertAudio() : toutes les conversions entre 6 formats, 4 fréquences et 1, 2, 4 ou 6 voies, comparées au
 * même calcul fait ici échantillon par échantillon. Rien ne doit être écrit avant le son, ni après la place annoncée. Puis ce qui
 * doit être refusé : 3 ou 5 voies, des échantillons qui n'ont ni 8 ni 16 bits, et une fréquence si haute que la liste des conversions
 * n'y suffit plus. */
#include "bench.h"
#include <SDL.h>
#include <string.h>

#define FRAMES 40
static const Uint16 formats[6] = {AUDIO_U8, AUDIO_S8, AUDIO_U16LSB, AUDIO_S16LSB, AUDIO_U16MSB, AUDIO_S16MSB};
static const char* const names[6] = {"U8", "S8", "U16LSB", "S16LSB", "U16MSB", "S16MSB"};
static const u8 voices[4] = {1, 2, 4, 6};
static const int rates[4] = {11025, 22050, 32000, 44100};
static u8 source[FRAMES * 12], space[64 + FRAMES * 12 * 2 * 2 * 4 + 64];
#define work (space + 64)

/* Un échantillon, de -32768 à 32767 */
static int get(const u8* p, int format) {
	int v = (format & 0xFF) == 8 ? p[0] << 8 : format & 0x1000 ? p[0] << 8 | p[1] : p[1] << 8 | p[0];
	return format & 0x8000 ? (Sint16)v : v - 32768;
}

/* La voie k d'une trame de `to` voies, faite d'une trame de `from` voies. Ordre : avant gauche et droite, arrière gauche et droite,
 * centre, graves. Le calcul se fait après le changement de format : en 8 bits, l'unité vaut 256. */
static int mix(const int* frame, int from, int to, int k, int unit) {
	int s[6], i;
	for(i = 0; i < from; i++)
		s[i] = frame[i] / unit;
	if(from == 1 && to > 1)
		s[1] = s[0], from = 2;
	if(from == 6 && to < 6)
		from = to < 4 ? 2 : 4;
	if(from == 4 && to < 4)
		s[0] = (s[0] + s[2]) / 2, s[1] = (s[1] + s[3]) / 2, from = 2;
	if(from == 2 && to == 1)
		s[0] = (s[0] + s[1]) / 2;
	if(from == 2 && to > 2)
		s[2] = (s[1] - s[0]) / 2, s[3] = (s[0] - s[1]) / 2;
	if(from != 1 && from != 6)
		s[4] = s[5] = (s[0] + s[1]) / 2;
	return s[k] * unit;
}

int main(int argc, char** argv) {
	int f, g, v, w, r, s, i, k, tried, wrong, larger = 0;
	u32 start, total[3] = {0, 0, 0}, sums;
	SDL_AudioCVT cvt;
	SDL_Init(0);
	for(i = 0; i < sizeof source; i++)
		source[i] = rnd() >> 7;
	for(f = 0; f < 6; f++)
		for(g = 0; g < 6; g++) {
			tried = wrong = sums = 0;
			for(v = 0; v < 4; v++)
				for(w = 0; w < 4; w++)
					for(r = 0; r < 4; r++)
						for(s = 0; s < 4; s++) {
							const int from = voices[v] * (f < 2 ? 1 : 2), to = voices[w] * (g < 2 ? 1 : 2);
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
							memset(space, 0x5A, 64);
							memcpy(work, source, cvt.len);
							memset(work + room, 0x5A, 64);
							start = CYC();
							SDL_ConvertAudio(&cvt);
							total[v == w ? 0 : v < 2 && w < 2 ? 1 : 2] += CYC() - start;
							sums = sums * 31 + crc(work, cvt.len_cvt);
							for(i = 0; i < 64; i++)
								bad |= space[i] != 0x5A || work[room + i] != 0x5A;
							bad |= cvt.len_cvt != FRAMES * times / parts * to;
							larger += room > cvt.len && room > cvt.len_cvt;
							for(i = 0; i < FRAMES * times / parts && !bad; i++) {
								int frame[6];
								for(k = 0; k < voices[v]; k++) {
									frame[k] = get(source + i / times * parts * from + k * (f < 2 ? 1 : 2), formats[f]);
									if(g < 2)
										frame[k] &= ~255;
								}
								for(k = 0; k < voices[w]; k++)
									bad |= get(work + i * to + k * (g < 2 ? 1 : 2), formats[g]) != mix(frame, voices[v], voices[w], k, g < 2 ? 256 : 1);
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
	row("conversions qui gardent les voies", total[0]);
	row("conversions entre 1 et 2 voies", total[1]);
	row("conversions avec 4 ou 6 voies", total[2]);
	out(2, "conversions qui demandent plus de place que le son avant et apres : "), outu(2, larger, 0), out(2, "\n");
	for(i = 3; i < 6; i += 2)
		if(SDL_BuildAudioCVT(&cvt, AUDIO_S16, i, 22050, AUDIO_S16, 2, 22050) != -1)
			out(2, "ce nombre de voies devrait etre refuse\n");
	/* Sinon, division par zero ou boucle sans fin pendant la conversion */
	for(i = 0; i < 64; i++)
		if((SDL_BuildAudioCVT(&cvt, i, 2, 22050, AUDIO_S16, 1, 22050) == 1) != (i == 8 || i == 16) ||
		   (SDL_BuildAudioCVT(&cvt, AUDIO_S16, 2, 22050, i, 1, 22050) == 1) != (i == 8 || i == 16))
			out(2, "format accepte ou refuse a tort : "), outu(2, i, 0), out(2, "\n");
	/* 9 conversions au plus : au-dela, la liste debordait */
	for(i = 1; i < 16; i++) {
		r = SDL_BuildAudioCVT(&cvt, AUDIO_U8, 1, 44100 << i, AUDIO_S16MSB, 2, 44100);
		if((r == 1) != (i + 3 <= 9) || (r == 1 && cvt.filters[i + 3] != NULL))
			out(2, "liste de conversions fausse, frequence 44100 * 2^"), outu(2, i, 0), out(2, "\n");
	}
	SDL_Quit();
	return 0;
}
