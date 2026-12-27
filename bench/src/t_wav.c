/* Fichiers WAV avec d'autres blocs que « fmt » et « data » : wav_load() doit rendre le même son (partie 6). */
#include "bench.h"
#include <sml/wav.h>
#define FILE_MAX 20000
#include "fsys.h"
extern void heap_reset(void);
static u8 want[8000];
static void put(u32 v, int bytes) {
	for(; bytes; bytes--, v >>= 8)
		file[file_size++] = v;
}
static void chunk(const char* name, u32 size) { /* un bloc inconnu, plein de valeurs au hasard */
	u32 i;
	for(i = 0; i < 4; i++)
		file[file_size++] = name[i];
	put(size, 4);
	for(i = 0; i < size + (size & 1); i++)
		file[file_size++] = rnd() >> 8;
}
#ifndef ORIGINAL
/* Un fichier ADPCM, qui doit rester compressé. fact : nombre d'échantillons du bloc « fact », ou -1 s'il n'y en a pas. */
static void adpcm(const char* name, int channels, u32 block, int bits, u32 bytes, int fact, u32 lost, u32 count) {
	u32 i;
	sound_t* s;
	file_size = 0;
	chunk("RIFF", 4);
	file_size -= 4;
	put(0x45564157, 4); /* WAVE */
	chunk("fmt ", 20);
	file_size -= 20;
	put(0x11, 2);
	put(channels, 2);
	put(22050, 4);
	put(11100, 4);
	put(block, 2);
	put(bits, 2);
	put(2, 2);
	put(505, 2);
	if(fact >= 0) {
		chunk("fact", 4);
		file_size -= 4;
		put(fact, 4);
	}
	chunk("data", bytes);
	file_size -= bytes + (bytes & 1);
	for(i = 0; i < bytes - lost; i++)
		file[file_size++] = want[i] = rnd() >> 8;
	s = wav_load("/a.wav");
	out(1, name);
	if(!s)
		out(1, count ? "refuse, FAUX\n" : "refuse\n");
	else if(!count || s->sample_count != count || s->sample_rate != 22050 || s->sample_bits != 4 ||
	        s->channels != channels || s->block_size != block || memcmp(s->sample_data, want, bytes - lost))
		out(1, "faux\n");
	else
		out(1, "juste\n");
	heap_reset();
}
#endif
/* extra : octets à la fin de « fmt ». lost : octets de données qui manquent à la fin du fichier. */
static void load(const char* name, const char* before, u32 size, u32 extra, int bits, int channels, u32 frames, u32 lost,
                 u32 after) {
	u32 bytes = frames * channels * bits / 8, i;
	sound_t* s;
	file_size = 0;
	chunk("RIFF", 4);
	file_size -= 4;
	put(0x45564157, 4); /* WAVE */
	if(before && before[0] != 'f') /* « fact » est toujours après « fmt » */
		chunk(before, size);
	chunk("fmt ", 16 + extra);
	file_size -= 16 + extra;
	put(1, 2);
	put(channels, 2);
	put(22050, 4);
	put(22050 * channels * bits / 8, 4);
	put(channels * bits / 8, 2);
	put(bits, 2);
	file_size += extra;
	if(before)
		chunk(before, size);
	chunk("data", bytes);
	file_size -= bytes + (bytes & 1);
	for(i = 0; i < bytes - lost; i++)
		file[file_size++] = want[i] = rnd() >> 8;
	if(after)
		chunk("id3 ", after);
	i = file_size - 8;
	file[4] = i;
	file[5] = i >> 8;
	s = wav_load("/a.wav");
	bytes = (bytes - lost) / (channels * bits / 8) * (channels * bits / 8);
	out(1, name);
	out(1, !s ? "refuse\n"
	       : s->sample_count == bytes / (channels * bits / 8) && s->sample_rate == 22050 && s->sample_bits == bits &&
	               s->channels == channels && !memcmp(s->sample_data, want, bytes)
	           ? "juste\n"
	           : "faux\n");
	heap_reset();
}
int main(void) {
	load("16 bits, stereo                         : ", 0, 0, 0, 16, 2, 1000, 0, 0);
	load("8 bits, mono, nombre impair de valeurs  : ", 0, 0, 0, 8, 1, 1001, 0, 0);
	load("bloc fmt de 18 octets et bloc fact      : ", "fact", 4, 2, 16, 1, 1000, 0, 0);
	load("bloc LIST avant fmt et avant data       : ", "LIST", 26, 0, 16, 2, 1000, 0, 0);
	load("bloc inconnu de taille impaire          : ", "junk", 33, 0, 16, 2, 1000, 0, 0);
	load("bloc apres les donnees                  : ", 0, 0, 0, 16, 2, 1000, 0, 50);
	load("fichier coupe avant la fin des donnees  : ", 0, 0, 0, 16, 2, 1000, 1002, 0);
#ifndef ORIGINAL
	adpcm("ADPCM mono, blocs de 256 octets         : ", 1, 256, 4, 2560, -1, 0, 5050);
	adpcm("ADPCM mono, le bloc fact donne la fin   : ", 1, 256, 4, 2560, 4900, 0, 4900);
	adpcm("ADPCM mono, dernier bloc plus court     : ", 1, 256, 4, 2660, 9999, 0, 5050 + 193);
	adpcm("ADPCM mono, bloc fact a zero            : ", 1, 256, 4, 2560, 0, 0, 5050);
	adpcm("ADPCM stereo, blocs de 512 octets       : ", 2, 512, 4, 5120, -1, 0, 5050);
	adpcm("ADPCM stereo, fichier coupe             : ", 2, 512, 4, 5120, 5050, 1030, 7 * 505 + 497);
	adpcm("ADPCM stereo, blocs de 500 octets       : ", 2, 500, 4, 5000, -1, 0, 0);
	adpcm("ADPCM de 3 bits                         : ", 1, 256, 3, 2560, -1, 0, 0);
	adpcm("ADPCM de 3 voies                        : ", 3, 256, 4, 2560, -1, 0, 0);
	adpcm("ADPCM, blocs de 2 octets                : ", 1, 2, 4, 2560, -1, 0, 0);
	adpcm("ADPCM, blocs de 0 octet                 : ", 1, 0, 4, 2560, -1, 0, 0);
#endif
	return 0;
}
