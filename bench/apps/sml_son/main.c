/* Son de la SML : les numéros rendus par sound_play(), la pause qui ne dure pas après sound_term(), les fichiers WAV de 24 bits
 * joués et ceux d'un autre nombre de bits refusés, sound_play() sans sound_init(). */
#include "bench.h"
#include <stdio.h>
#include <string.h>
#include <dingoo/ucos2.h>
#include <sml/sound.h>
#include <sml/mtaudio.h>
#include <sml/wav.h>
#define FRAMES 2400 /* 50 ms */
static char line[160];
static int16_t tone[48000], want[FRAMES * 2];
static uint8_t file[44 + FRAMES * 2 * 4];
extern int16_t _sound_buffer[3][4096]; /* ce que le mélangeur a préparé */

static void check(const char* name, int32_t got, int32_t good) {
	if(got == good)
		sprintf(line, "%s : ok\n", name);
	else
		sprintf(line, "%s : FAUX (obtenu %d, attendu %d)\n", name, (int)got, (int)good);
	out(2, line);
}
static void clear(void) { memset(_sound_buffer, 0, sizeof _sound_buffer); }
/* Nombre de valeurs différentes de zéro dans les tampons du mélangeur */
static int heard(void) {
	int i, n = 0;
	for(i = 0; i < 3 * 4096; i++)
		n += _sound_buffer[0][i] != 0;
	return n;
}

static void numbers(sound_t music) {
	uintptr_t id[17];
	int i, bad = 0;
	sound_init();
	for(i = 0; i < 17; i++) {
		id[i] = sound_play(music, true);
		bad += i < 16 && id[i] == 0;
	}
	check("16 sons, numeros nuls", bad, 0);
	check("17e son, refuse", id[16], 0);
	sound_stop(id[3]);
	id[3] = sound_play(music, true);
	check("une place libre apres sound_stop() d'un son", id[3] != 0, 1);
	OSTimeDly(10);
	sound_stop(0);
	OSTimeDly(20);
	clear();
	OSTimeDly(20);
	check("sound_stop(0) arrete tous les sons", heard(), 0);
	sound_term();
}

static void paused(sound_t music) {
	sound_init();
	sound_play(music, true);
	OSTimeDly(20);
	mtaudio_pause(true);
	OSTimeDly(20);
	clear();
	OSTimeDly(20);
	check("mtaudio_pause(true) arrete le son", heard(), 0);
	sound_term();
	sound_init();
	clear();
	sound_play(music, true);
	OSTimeDly(20);
	check("apres sound_term() et sound_init(), le son est joue", heard() > 0, 1);
	sound_term();
}

static void put(uint8_t* p, u32 v, int n) {
	for(; n; n--, v >>= 8)
		*p++ = v;
}
/* Un fichier WAV. Chaque échantillon a want[] comme bits de poids fort, et n'importe quoi en dessous. */
static sound_t* wav(int bits, int channels) {
	int i, k, bytes = (bits + 7) / 8, block = bytes * channels, size = FRAMES * block;
	uint8_t* p = file + 44;
	memcpy(file, "RIFF    WAVEfmt ", 16);
	put(file + 4, 36 + size, 4);
	put(file + 16, 16, 4);
	put(file + 20, 1, 2);
	put(file + 22, channels, 2);
	put(file + 24, 48000, 4);
	put(file + 28, 48000 * block, 4);
	put(file + 32, block, 2);
	put(file + 34, bits, 2);
	memcpy(file + 36, "data", 4);
	put(file + 40, size, 4);
	for(i = 0; i < FRAMES * channels; i++) {
		want[i] = rnd() | 1;
		for(k = 0; k < bytes - 2; k++)
			*p++ = rnd() >> 8;
		if(bytes > 1)
			*p++ = want[i];
		*p++ = want[i] >> 8;
	}
	return wav_load_from_buffer(file, 44 + size);
}
static void files(void) {
	static const struct {
		int bits, channels;
	} t[] = {{8, 1}, {16, 2}, {24, 1}, {24, 2}, {32, 1}, {32, 2}};
	int i, k;
	char name[60];
	sound_init();
	for(i = 0; i < 6; i++) {
		int bits = t[i].bits, channels = t[i].channels, bad = 0;
		sound_t* s = wav(bits, channels);
		sprintf(name, "WAV de %d bits, %s : ", bits, channels == 1 ? "mono" : "stereo");
		out(2, name);
		if(!s) {
			out(2, "FAUX (refuse)\n");
			continue;
		}
		for(k = 0; k < FRAMES * channels; k++)
			bad += s->sample_bits == 16 ? s->sample_data[k] != want[k] : ((uint8_t*)s->sample_data)[k] != (uint8_t)(want[k] >> 8);
		check("valeurs fausses", bad, 0);
		out(2, name);
		check("nombre de bits du son", s->sample_bits, bits == 8 ? 8 : 16);
		out(2, name);
		check("sound_play() le joue", sound_play(*s, false) != 0, 1);
	}
	/* 24 bits en stéréo : les valeurs jusqu'au mélangeur */
	OSTimeDly(40);
	clear();
	{
		sound_t* s = wav(24, 2);
		int at, found = 0;
		if(s && sound_play(*s, false)) {
			OSTimeDly(20);
			for(at = 0; at < 3 * 4096 - 64 && !found; at++)
				found = !memcmp(_sound_buffer[0] + at, want, 64 * sizeof *want);
		}
		check("WAV de 24 bits : ses valeurs arrivent a la sortie audio", found, 1);
	}
	sound_term();
	check("WAV de 0 bit refuse", wav(0, 1) == NULL, 1);
	check("WAV de 12 bits refuse", wav(12, 1) == NULL, 1);
	check("WAV de 20 bits refuse", wav(20, 2) == NULL, 1);
}

/* mtaudio seul, sans le mélangeur. L'application appelle le firmware à travers un saut, qui est remplacé pour compter. */
#include <dingoo/audio.h>
extern void __dcache_writeback_all(void);
extern void __icache_invalidate_all(void);
static void* replace(void* function, void* other) {
	u32* jump = function;
	void* old = (void*)(0x80000000 | (*jump & 0x03FFFFFF) << 2);
	*jump = 0x08000000 | ((u32)other >> 2 & 0x03FFFFFF);
	__dcache_writeback_all();
	__icache_invalidate_all();
	return old;
}
static void* (*real_open)(waveout_args*);
static int (*real_write)(waveout_inst*, char*, int);
extern OS_STK* _audio_thread_stack; /* pile de la tâche du son, 4 Ko */
static u32 opened, rate, channels, written, small_stack;
static void* my_open(waveout_args* args) {
	opened++;
	rate = args->sample_rate;
	channels = args->channel;
	small_stack = (u32)&args - (u32)_audio_thread_stack < 4096;
	return real_open(args);
}
static int my_write(waveout_inst* inst, char* data, int size) {
	written += size;
	return real_write(inst, data, size);
}
static int16_t block[4096];
static u32 block_size, block_rate;
static void fill(void) { mtaudio_buffer_set(block, block_size, 2, 30, block_rate); }
static void fill_mono(void) { mtaudio_buffer_set(block, block_size, 1, 30, block_rate); }
/* Octets donnés au firmware en une demi-seconde, pour des blocs de size octets */
static u32 played(u32 size, u32 hz) {
	block_size = size;
	block_rate = hz;
	opened = written = 0;
	mtaudio_buffer_set(block, size, 2, 30, hz); /* avant mtaudio_init() : la sortie du son n'est pas encore ouverte */
	mtaudio_init(fill, hz);
	OSTimeDly(50);
	mtaudio_term();
	return written;
}
static void alone(void) {
	u32 n;
	real_open = replace(waveout_open, my_open);
	real_write = replace(waveout_write, my_write);
	n = played(4096, 44100);
	check("mtaudio_buffer_set() avant mtaudio_init() : une seule ouverture de la sortie du son", opened, 1);
	/* une demi-seconde à 44 100 Hz : 88 200 octets, plus les deux buffers du firmware */
	check("blocs de 23 ms a 44 100 Hz : debit tenu", n >= 84000 && n <= 100000, 1);
	n = played(512, 44100);
	check("blocs de 3 ms : debit tenu, sans attendre le pas suivant du systeme", n >= 84000 && n <= 100000, 1);
	n = played(1024, 37800);
	check("37 800 Hz, que la console ne sait pas jouer : frequence la plus proche", rate, 32000);
	/* La tâche du son demande un premier bloc avant la fin de mtaudio_init(), qui a ouvert la sortie pour deux voies. */
	opened = written = 0;
	block_size = 1024;
	block_rate = 22050;
	mtaudio_init(fill_mono, 22050);
	OSTimeDly(50);
	mtaudio_term();
	check("blocs a une voie : la sortie est rouverte pour une voie", opened == 2 && channels == 1, 1);
	/* une demi-seconde à 22 050 Hz : 22 050 octets, plus les deux buffers du firmware */
	check("blocs a une voie : joues a la bonne vitesse", written >= 20000 && written <= 27000, 1);
	/* waveout_open() peut occuper 22 Ko de pile quand la batterie est faible */
	check("la sortie n'est pas rouverte sur la petite pile de la tache", small_stack, 0);
	replace(waveout_open, real_open);
	replace(waveout_write, real_write);
}

int main(void) {
	int i;
	sound_t music = {tone, 48000, 48000, 16, 1};
	for(i = 0; i < 48000; i++)
		tone[i] = i % 100 * 40 + 1;
	numbers(music);
	paused(music);
	files();
	alone();
	/* Sans sound_init(), l'attente ne finissait jamais. */
	sound_stop(0);
	check("sound_play() sans sound_init()", sound_play(music, true), 0);
	return 0;
}
