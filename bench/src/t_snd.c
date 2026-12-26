/* Mixeur audio : sons au hasard (16 ou 8 bits, toutes fréquences), comparés à un mélange de référence, puis durées
   (parties 4 et A.3). */
#include "bench.h"
#include "sound.c" /* le fichier du SDK lui-même, pour accéder à son type de voie privé */
#define SIZE 4096 /* valeurs par buffer */
static int16_t smp[6000];
static int want[SIZE];
bool mtaudio_init(void* c, uint32_t r) { return true; }
void mtaudio_term() {}
void mtaudio_buffer_set(void* b, uintptr_t s, uint8_t c, uint8_t v, uint32_t r) {}
static void setup(int n, int mono, int loop) {
	int i;
	for(i = 0; i < n; i++) {
		volatile _channel_t* c = &_sound_sources[i];
		c->sample_data = smp + (rnd() % 500) * 2;
		c->sample_count = loop ? 700 + (rnd() % 1200) * 2 : 3000 + (rnd() % 1000) * 2;
		c->sample_offset = 0;
		c->stereo = mono == 2 ? (rnd() & 1) : !mono;
		c->loop = loop;
		c->used = true;
#ifndef ORIGINAL /* l'ancien SDK ne lit que des sons de 16 bits à 48 000 Hz */
		c->sample_bits = 16;
		c->sample_step = 0;
		c->sample_fract = 0;
		if(mono == 2 && (rnd() & 3)) {
			c->sample_bits = rnd() & 1 ? 8 : 16;
			c->sample_step = 1 + rnd() % 0x30000;
			c->sample_fract = rnd() & 0xffff;
		}
#endif
	}
}
#ifdef ORIGINAL
#define FIELD(c, name) 0
#else
#define FIELD(c, name) (c)->sample_##name
#endif
/* Valeur n° o d'un son, sur 16 bits. */
static int value(volatile _channel_t* c, u32 o) {
	return FIELD(c, bits) == 8 ? (((uint8_t*)c->sample_data)[o] - 128) << 8 : c->sample_data[o];
}
/* Somme valeur par valeur, limitée à 16 bits après chaque voie. Renvoie la longueur du mélange. */
static u32 model(int n, u32* offset, u32* fract, bool* used) {
	u32 i, len = 0;
	int k, side;
	for(k = 0; k < n; k++) {
		volatile _channel_t* c = &_sound_sources[k];
		u32 o = c->sample_offset, f = FIELD(c, fract), step = FIELD(c, step) ? FIELD(c, step) : 0x10000, ch = c->stereo ? 2 : 1;
		used[k] = c->used;
		for(i = 0; i < SIZE && used[k];) {
			/* entre deux échantillons ; le dernier d'une boucle est suivi du premier */
			u32 next = o + ch < c->sample_count ? o + ch : c->loop ? 0 : o;
			for(side = 0; side < 2; side++, i++) {
				int a = value(c, o + side * (ch - 1)), b = value(c, next + side * (ch - 1));
				int v = a + (((b - a) * (int)(f >> 1)) >> 15) + (i < len ? want[i] : 0);
				want[i] = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
			}
			f += step;
			o += (f >> 16) * ch;
			f &= 0xffff;
			if(o >= c->sample_count) {
				used[k] = c->loop;
				o %= c->sample_count;
			}
		}
		if(c->used && i > len)
			len = i;
		offset[k] = o;
		fract[k] = f;
	}
	return len;
}
static void mix(int n) {
	int i;
	_sound_buffer_used[0] = 0;
	for(i = 0; i < n; i++)
		_sound_channel_mix(&_sound_sources[i]);
}
int main(void) {
	u32 i, k, j, a, bad = 0;
	_sound_buffer_mixing = 0;
	for(i = 0; i < 6000; i++)
		smp[i] = (int16_t)rnd() >> 1;
	for(k = 0; k < 40; k++) { /* trois buffers de suite */
		int n = 1 + rnd() % 8;
		setup(n, 2, k & 1);
		for(j = 0; j < 3; j++) {
			u32 offset[8], fract[8], len;
			bool used[8], ok;
			len = model(n, offset, fract, used);
			mix(n);
			ok = _sound_buffer_used[0] == len;
			for(i = 0; i < len; i++)
				ok &= _sound_buffer[0][i] == want[i];
			for(i = 0; i < (u32)n; i++)
				ok &= _sound_sources[i].used == used[i] && (!used[i] || (_sound_sources[i].sample_offset == offset[i] && FIELD(&_sound_sources[i], fract) == fract[i]));
			bad += !ok;
		}
	}
	out(1, "mixages faux : ");
	outu(1, bad, 0);
	out(1, " sur 120\n");
#define COST(name, n, mono)      \
	do {                         \
		setup(n, mono, 1);       \
		COLDRUN(a, mix(n));      \
		row(name, a);            \
	} while(0)
	COST("mixeur 1 voie stereo (un buffer = 42,7 ms)", 1, 0);
	COST("mixeur 8 voies stereo", 8, 0);
	COST("mixeur 8 voies mono", 8, 1);
#ifndef ORIGINAL /* l'ancien SDK refuse ces sons */
#define CONVERT(name, mono, bits, rate)                          \
	do {                                                         \
		setup(8, mono, 1);                                       \
		for(i = 0; i < 8; i++) {                                 \
			_sound_sources[i].sample_bits = bits;                \
			_sound_sources[i].sample_step = rate * 512 / 375;    \
		}                                                        \
		COLDRUN(a, mix(8));                                      \
		row(name, a);                                            \
	} while(0)
	CONVERT("mixeur 8 voies mono, 8 bits, 22 050 Hz", 1, 8, 22050);
	CONVERT("mixeur 8 voies mono, 16 bits, 22 050 Hz", 1, 16, 22050);
	CONVERT("mixeur 8 voies stereo, 8 bits, 44 100 Hz", 0, 8, 44100);
	CONVERT("mixeur 8 voies stereo, 16 bits, 44 100 Hz", 0, 16, 44100);
#endif
	return 0;
}
