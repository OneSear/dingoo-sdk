/* Sons ADPCM de la SML, avec de vrais fichiers faits par ffmpeg (mono, blocs de 1 024 octets) et par SoX (stéréo, blocs de 512) :
 * wav_load() les garde compressés, le décodeur donne les mêmes valeurs que celui de SoX, et sound_play() joue la même chose que
 * pour le même son en 16 bits. */
#include "bench.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dingoo/audio.h>
#include <dingoo/ucos2.h>
#include <sml/adpcm.h>
#include <sml/sound.h>
#include <sml/wav.h>
#define PLAYED 48000 /* paires gauche-droite */
static char line[200];
static int16_t played[2][PLAYED][2];
static u32 n_played[2];
static volatile int take; /* où garder ce qui est joué */

static void check(const char* file, const char* name, u32 got, u32 good) {
	if(got == good)
		sprintf(line, "%s, %s : ok\n", file, name);
	else
		sprintf(line, "%s, %s : FAUX (obtenu %x, attendu %x)\n", file, name, (unsigned)got, (unsigned)good);
	out(2, line);
}
/* Remplace une fonction du firmware dans la table de l'application, et rend l'ancienne */
extern void __dcache_writeback_all(void);
extern void __icache_invalidate_all(void);
static void* replace(void* function, void* other) {
	u32* jump = function;
	void* old = (void*)(0x80000000 | (*jump & 0x03FFFFFF) << 2);
	*jump = 0x08000000 | ((u32)other >> 2 & 0x03FFFFFF);
	__dcache_writeback_all(); /* le processeur ne voit le nouveau saut qu'une fois les caches vidés */
	__icache_invalidate_all();
	return old;
}
static int (*real_write)(waveout_inst*, char*, int);
static int record(waveout_inst* inst, char* data, int bytes) {
	u32 n = bytes / 4, left = PLAYED - n_played[take];
	n = n < left ? n : left;
	memcpy(played[take][n_played[take]], data, n * 4);
	n_played[take] += n;
	return real_write(inst, data, bytes);
}

/* Le son, décodé en entier avec les fonctions de sml/adpcm.h */
static int16_t* decode(const sound_t* s) {
	static int32_t table[ADPCM_TABLE_SIZE];
	const u8* data = (const u8*)s->sample_data;
	u32 per_block = adpcm_sample_count(s->block_size, s->block_size, s->channels), head = 4 * s->channels, i;
	int16_t* pcm = malloc((s->sample_count + per_block) * s->channels * 2);
	adpcm_channel_t state[2];
	adpcm_table_init(table);
	for(i = 0; i < s->sample_count; i += per_block, data += s->block_size) {
		int16_t* to = pcm + i * s->channels;
		adpcm_block_begin(state, to, data, s->channels);
		adpcm_decode(table, state, to + s->channels, data + head, s->block_size - head, s->channels);
	}
	return pcm;
}
static u32 play(sound_t s, bool loop, int where) {
	u32 id;
	memset(played[where], 0, sizeof played[where]);
	n_played[where] = 0;
	take = where;
	id = sound_play(s, loop);
	OSTimeDly(70);
	sound_stop(id);
	OSTimeDly(20);
	return id != 0;
}
static void test(char* file, u32 rate, int channels, u32 count, u32 block, u32 sum) {
	sound_t *s = wav_load(file), plain;
	int16_t* pcm;
	int loop;
	if(!s) {
		check(file, "wav_load()", 0, 1);
		return;
	}
	check(file, "nombre de bits", s->sample_bits, 4);
	check(file, "nombre d'echantillons", s->sample_count, count);
	check(file, "frequence", s->sample_rate, rate);
	check(file, "nombre de voies", s->channels, channels);
	check(file, "taille d'un bloc", s->block_size, block);
	pcm = decode(s);
	check(file, "valeurs decodees, comme SoX", crc(pcm, count * channels * 2), sum);
	plain = *s;
	plain.sample_data = pcm;
	plain.sample_bits = 16;
	for(loop = 0; loop < 2; loop++) {
		u32 i, both, wrong = 0, sounding = 0;
		check(file, loop ? "en boucle, son de 16 bits" : "son de 16 bits joue", play(plain, loop, 0), 1);
		check(file, loop ? "en boucle, son ADPCM" : "son ADPCM joue", play(*s, loop, 1), 1);
		/* une boucle peut être arrêtée un buffer plus tard que l'autre */
		both = n_played[0] < n_played[1] ? n_played[0] : n_played[1];
		check(file, "  meme duree", n_played[0] - both <= 2048 * loop && n_played[1] - both <= 2048 * loop, 1);
		for(i = 0; i < both; i++) {
			wrong += memcmp(played[0][i], played[1][i], 4) != 0;
			sounding += played[0][i][0] != 0;
		}
		check(file, "  paires de valeurs differentes", wrong, 0);
		check(file, "  du son est sorti", sounding > count, 1);
	}
	free(pcm);
	wav_delete(s);
}

int main(void) {
	real_write = replace(waveout_write, record);
	sound_init();
	test("ffmpeg.wav", 22050, 1, 8820, 1024, 0x0cf28d2a);
	test("sox.wav", 44100, 2, 13230, 512, 0xc9c35507);
	sound_term();
	return 0;
}
