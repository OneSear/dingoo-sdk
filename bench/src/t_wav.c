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
	return 0;
}
