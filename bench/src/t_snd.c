/* Mixeur audio : SDK contre version réécrite (parties 4 et A.3). */
#include "bench.h"
#include "sound.c" /* le fichier du SDK lui-même, pour accéder à son type de voie privé */
#include "fast_mix.h"
static int16_t smp[6000], ref[4096];
static _channel_t ch0[16];
bool mtaudio_init(void* c, uint32_t r) {
	(void)c;
	(void)r;
	return true;
}
void mtaudio_term() {}
void mtaudio_buffer_set(void* b, uintptr_t s, uint8_t c, uint8_t v, uint32_t r) {
	(void)b;
	(void)s;
	(void)c;
	(void)v;
	(void)r;
}
static void setup(int n, int mono, int loop) {
	int i;
	for(i = 0; i < n; i++) {
		_channel_t* c = (_channel_t*)&_sound_sources[i];
		c->sample_data = smp + (rnd() % 500) * 2;
		c->sample_count = loop ? 700 + (rnd() % 1200) * 2 : 5000;
		c->sample_offset = 0;
		c->stereo = mono == 2 ? (rnd() & 1) : !mono;
		c->loop = loop;
		c->used = true;
	}
}
int main(void) {
	u32 i, k, a, b, bad = 0;
	_sound_buffer_mixing = 0;
	for(i = 0; i < 6000; i++)
		smp[i] = (int16_t)rnd() >> 1;
	for(k = 0; k < 60; k++) { /* même son et même état des voies avec les deux versions */
		int n = 1 + rnd() % 8;
		setup(n, 2, k & 1);
		for(i = 0; i < 16; i++)
			ch0[i] = *(_channel_t*)&_sound_sources[i];
		_sound_buffer_used[0] = 0;
		for(i = 0; i < (u32)n; i++)
			_sound_channel_mix(&_sound_sources[i]);
		for(i = 0; i < 4096; i++)
			ref[i] = _sound_buffer[0][i];
		a = _sound_buffer_used[0];
		{
			_channel_t t[16];
			for(i = 0; i < 16; i++)
				t[i] = *(_channel_t*)&_sound_sources[i];
			for(i = 0; i < 16; i++)
				*(_channel_t*)&_sound_sources[i] = ch0[i];
			_sound_buffer_used[0] = 0;
			for(i = 0; i < (u32)n; i++)
				n_mix((_channel_t*)&_sound_sources[i]);
			if(a != _sound_buffer_used[0])
				bad++;
			for(i = 0; i < a; i++)
				if(ref[i] != _sound_buffer[0][i]) {
					bad++;
					break;
				}
			for(i = 0; i < (u32)n; i++)
				if(t[i].sample_offset != _sound_sources[i].sample_offset || t[i].used != _sound_sources[i].used) {
					bad++;
					break;
				}
		}
	}
	out(1, "mixage ecarts=");
	outu(1, bad, 0);
	out(1, "/60 crc=");
	outx(1, crc(_sound_buffer[0], 8192));
	out(1, "\n");
#define MIX(f, n)                                 \
	do {                                          \
		_sound_buffer_used[0] = 0;                \
		for(i = 0; i < n; i++)                    \
			f(&((_channel_t*)_sound_sources)[i]); \
	} while(0)
	setup(1, 0, 1);
	COLDRUN(a, MIX(_sound_channel_mix, 1));
	setup(1, 0, 1);
	COLDRUN(b, MIX(n_mix, 1));
	row("mixeur 1 voie stereo (un buffer = 42,7 ms)", a, b);
	setup(8, 0, 1);
	COLDRUN(a, MIX(_sound_channel_mix, 8));
	setup(8, 0, 1);
	COLDRUN(b, MIX(n_mix, 8));
	row("mixeur 8 voies stereo", a, b);
	setup(8, 1, 1);
	COLDRUN(a, MIX(_sound_channel_mix, 8));
	setup(8, 1, 1);
	COLDRUN(b, MIX(n_mix, 8));
	row("mixeur 8 voies mono", a, b);
	return 0;
}
