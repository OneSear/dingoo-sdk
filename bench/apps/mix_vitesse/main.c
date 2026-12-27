/* Durée des mélanges de modplay, dont le son est comparé à l'empreinte de celui des boucles simples d'origine (sauf, en stéréo
 * et sur 8 bits, la valeur qui suivait la fin d'un son et qu'elles faisaient parfois entendre), et des conversions
 * de SDL_ConvertAudio() que demandent les sons chargés par SDL_mixer, comparées à un modèle. */
#define u8  bench_u8 /* modplay a ses propres types, de même nom */
#define u16 bench_u16
#define u32 bench_u32
#include "mod_essai.h"
#undef u8
#undef u16
#undef u32
#include <SDL.h>
#include <modplay/modplay_a320.h>
#include <stdlib.h>

/* 16 voies : des notes, des volumes et des côtés différents, des boucles de 64 et de 6 valeurs, un son sans boucle */
#define NOTES                                                                                                                      \
	"C-4 1 vC2/E-4 2 vCD/G-4 3/C-5 4 v30/C-3 1/E-3 2 v20/G-3 3 vCF/C-4 4 vC0/A-5 1/B-5 2/D-6 3 v38/F-5 4/A-2 1 vC4/B-2 2/D-2 3/F-2 4" \
	"||||E-5 3/C-5 3/G-3 1 A08/D-4 1 105/A-4 4 205/F-4 2 446|||C-6 1/C-7 4/C-6 3"

static MODFILE m;
static short sound[2 * 1024];

/* Les modules de mod_essai.h n'ont que des sons sur 8 bits */
static void sounds_of_16_bits(void) {
	int i, j;
	for(i = 0; i < m.nSamples; i++) {
		MOD_SAMPLEINFO16* s = &m.samples[i].sampleInfo;
		signed char* old = s->sampledata;
		short* wide = calloc(s->length + 8, sizeof(short));
		for(j = 0; j < s->length; j++)
			wide[j] = old[j] * 256 + j * 3;
		free(old);
		s->sampledata = wide;
		s->bit_16 = 1;
	}
}
/* Une seconde de musique */
static void song(const char* name, int count, int bits, int rate, int channels, bench_u32 expected) {
	bench_u32 start, cycles = 0, sum = 0;
	int i;
	voices = count;
	module(XM, NOTES);
	modplay_init(&m);
	modplay_loadmod_from_buffer(file_size, file, &m);
	MODFILE_SetFormat(&m, rate, channels, 16, 1);
	if(bits == 16)
		sounds_of_16_bits();
	for(i = 0; i < rate / 1024; i++) {
		m.mixingbuf = (void*)sound;
		m.mixingbuflen = 1024 * 2 * channels;
		start = CYC();
		MODFILE_Player(&m);
		cycles += CYC() - start;
		sum = sum * 31 + crc(sound, m.mixingbuflen);
	}
	modplay_term(&m);
	row(name, cycles);
	out(2, name);
	if(sum == expected)
		out(2, " : ok\n");
	else
		out(2, " : FAUX (obtenu "), outx(2, sum), out(2, ", attendu "), outx(2, expected), out(2, ")\n");
}

/* Conversion d'un son de channels voies vers 16 bits, 2 voies et times fois plus d'échantillons, de toutes les tailles */
static void conversion(const char* name, int format, int channels, int times) {
	static Uint8 from[2 * 2 * 1500];
	static int room[2 * 1500 * 4 + 1];
	bench_u32 start, cycles = 0;
	int i, j, wrong = 0, size = (format & 0xFF) / 8;
	for(i = 0; i <= 200; i++) {
		int count = i < 200 ? i : 1500;
		SDL_AudioCVT cvt;
		SDL_BuildAudioCVT(&cvt, format, channels, 11025, AUDIO_S16SYS, 2, 11025 * times);
		cvt.buf = (Uint8*)room + (i & 1) * 2;
		cvt.len = count * channels * size;
		for(j = 0; j < cvt.len; j++)
			from[j] = cvt.buf[j] = rnd() >> 8;
		start = CYC();
		SDL_ConvertAudio(&cvt);
		cycles = CYC() - start;
		wrong += cvt.len_cvt != count * times * 2 * 2;
		for(j = 0; j < count * times * 2; j++) {
			int k = j / 2 / times * channels + (channels == 2 ? j & 1 : 0);
			wrong += ((short*)cvt.buf)[j] != (size == 2 ? ((short*)from)[k] : (from[k] - 128) * 256);
		}
	}
	row(name, cycles);
	out(2, name);
	if(!wrong)
		out(2, " : ok\n");
	else
		out(2, " : FAUX (obtenu "), outu(2, wrong, 0), out(2, " valeurs fausses, attendu 0)\n");
}

int main(int argc, char** argv) {
	song("modplay, 4 voies, 1 seconde a 22 kHz mono", 4, 8, 22050, 1, 0x9774db3d);
	song("modplay, 4 voies, 1 seconde a 44,1 kHz stereo", 4, 8, 44100, 2, 0xbcafd9cd);
	song("modplay, 16 voies, 1 seconde a 22 kHz mono", 16, 8, 22050, 1, 0xa39960ce);
	song("modplay, 16 voies, 1 seconde a 44,1 kHz stereo", 16, 8, 44100, 2, 0x90bb5e6b);
	song("modplay, 16 voies de 16 bits, 1 seconde a 22 kHz mono", 16, 16, 22050, 1, 0x8811e316);
	song("modplay, 16 voies de 16 bits, 1 seconde a 44,1 kHz stereo", 16, 16, 44100, 2, 0xdc5054a0);
	conversion("1500 echantillons de 16 bits, mono vers stereo", AUDIO_S16SYS, 1, 1);
	conversion("1500 echantillons de 16 bits, mono vers stereo et 2 fois plus", AUDIO_S16SYS, 1, 2);
	conversion("1500 echantillons de 16 bits, stereo vers 2 fois plus", AUDIO_S16SYS, 2, 2);
	conversion("1500 echantillons de 8 bits, mono vers stereo et 4 fois plus", AUDIO_U8, 1, 4);
	return 0;
}
