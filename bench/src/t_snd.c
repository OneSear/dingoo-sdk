/* Mixeur audio : sons au hasard (16 ou 8 bits, ADPCM, toutes fréquences), comparés à un mélange de référence, puis durées
   (parties 4 et A.3). */
#include "bench.h"
#include "sound.c" /* le fichier du SDK lui-même, pour accéder à son type de voie privé */
#include "adpcm.h"
static u32 size = 4096; /* valeurs par buffer */
static int16_t smp[6000];
static int want[4096];
/* Sons ADPCM : données au hasard, ce qu'elles valent d'après le décodeur de référence, et position de la voie */
static u8 packed[8][3000];
static int16_t plain[8][6000];
static u32 at[8], part[8];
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
#ifndef ORIGINAL
/* Change une voie en son ADPCM de count échantillons, de blocs de block octets. small : seulement de petits changements */
static void setup_adpcm(int i, u32 block, u32 count, u32 step, bool small) {
	volatile _channel_t* c = &_sound_sources[i];
	_voice_t* v = &_sound_adpcm->voice[i];
	int channels = c->stereo ? 2 : 1;
	u32 k, n;
	for(k = 0; k < sizeof packed[i]; k++)
		packed[i][k] = small ? "\x01\x80\x19\x08\x91\x10\x08\x21"[rnd() & 7] : rnd() >> 8;
	n = ima_blocks(plain[i], packed[i], sizeof packed[i], block, channels);
	c->sample_data = (int16_t*)packed[i];
	c->sample_count = (count < n ? count : n) * channels;
	c->sample_bits = 4;
	c->sample_step = step;
	memset(v, 0, sizeof *v);
	v->data = packed[i];
	v->left = c->sample_count / channels;
	v->block_count = adpcm_sample_count(block, block, channels);
	at[i] = part[i] = 0;
}
#endif
#ifdef ORIGINAL
#define FIELD(c, name) 0
#else
#define FIELD(c, name) (c)->sample_##name
#endif
/* Valeur n° o d'un son, sur 16 bits. */
static int value(volatile _channel_t* c, u32 o) {
	if(FIELD(c, bits) == 4)
		return plain[c - _sound_sources][o];
	return FIELD(c, bits) == 8 ? (((uint8_t*)c->sample_data)[o] - 128) << 8 : c->sample_data[o];
}
/* Somme valeur par valeur, limitée à 16 bits après chaque voie. Renvoie la longueur du mélange. */
static u32 model(int n, u32* offset, u32* fract, bool* used) {
	u32 i, len = 0;
	int k, side;
	for(k = 0; k < n; k++) {
		volatile _channel_t* c = &_sound_sources[k];
		bool adpcm = FIELD(c, bits) == 4;
		u32 o = adpcm ? at[k] : c->sample_offset, f = adpcm ? part[k] : FIELD(c, fract), step = FIELD(c, step) ? FIELD(c, step) : 0x10000, ch = c->stereo ? 2 : 1;
		used[k] = c->used;
		for(i = 0; i < size && used[k];) {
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
		offset[k] = at[k] = o;
		fract[k] = part[k] = f;
	}
	return len;
}
/* Une voie qui joue encore est-elle au bon endroit ? Un son ADPCM se compte à partir du premier échantillon gardé. */
static bool placed(int k, u32 offset, u32 fract) {
	volatile _channel_t* c = &_sound_sources[k];
#ifndef ORIGINAL
	if(c->sample_bits == 4) {
		_voice_t* v = &_sound_adpcm->voice[k];
		u32 n = c->sample_count / (c->stereo ? 2 : 1), first = n - v->left - v->kept_count + (v->position >> 16);
		return (v->position & 0xffff) == fract && (first + n) % n == offset / (c->stereo ? 2 : 1) % n;
	}
#endif
	return c->sample_offset == offset && FIELD(c, fract) == fract;
}
static void mix(int n) {
	int i;
	_sound_buffer_used[0] = 0;
	for(i = 0; i < n; i++)
		_sound_channel_mix(&_sound_sources[i]);
}
/* Des buffers de suite, comparés à la référence. Renvoie le nombre de ceux qui sont faux. */
static int check(int n, int buffers) {
	int j, bad = 0;
	u32 i;
	for(j = 0; j < buffers; j++) {
		u32 offset[8], fract[8], len;
		bool used[8], ok;
		len = model(n, offset, fract, used);
		mix(n);
		ok = _sound_buffer_used[0] == len;
		for(i = 0; i < len; i++)
			ok &= _sound_buffer[0][i] == want[i];
		for(i = 0; i < (u32)n; i++)
			ok &= _sound_sources[i].used == used[i] && (!used[i] || placed(i, offset[i], fract[i]));
		bad += !ok;
	}
	return bad;
}
int main(void) {
	u32 i, k, a, bad = 0;
	_sound_buffer_mixing = 0;
	for(i = 0; i < 6000; i++)
		smp[i] = (int16_t)rnd() >> 1;
	for(k = 0; k < 40; k++) {
		int n = 1 + rnd() % 8;
		setup(n, 2, k & 1);
		bad += check(n, 3);
	}
	out(1, "mixages faux : ");
	outu(1, bad, 0);
	out(1, " sur 120\n");
#ifndef ORIGINAL
	_sound_adpcm_init();
	for(bad = k = 0; k < 520; k++) { /* 20 longs buffers, puis des petits, pour qu'ils finissent partout dans un bloc */
		int n = 1 + (k & 3);
		size = _sound_buffer_size = k < 20 ? 4096 : 2 + (rnd() % 150) * 2;
		setup(n, 2, k >> 2 & 1);
		for(i = 0; i < (u32)n; i++)
			if(rnd() & 3) { /* des blocs et des sons très courts aussi, d'un seul échantillon à toutes les données */
				int channels = _sound_sources[i].stereo ? 2 : 1;
				u32 block = 4 * channels + rnd() % (k & 8 ? 40 : 1100) * (channels == 2 ? 8 : 1);
				u32 step = rnd() & 1 ? 0x2000 << rnd() % 6 : 1 + rnd() % (rnd() & 1 ? 0x10000 : 0x40000);
				setup_adpcm(i, block < 3000 ? block : 1024, 1 + rnd() % (k & 16 ? 30 : 6000), step, false);
			}
		bad += check(n, k < 20 ? 3 : 12);
	}
	size = _sound_buffer_size = 4096;
	out(1, "mixages avec des sons ADPCM faux : ");
	outu(1, bad, 0);
	out(1, " sur 6060\n");
#endif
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
#define ADPCM(name, n, mono, rate)                                  \
	do {                                                            \
		setup(n, mono, 1);                                          \
		for(i = 0; i < n; i++)                                      \
			setup_adpcm(i, 1024, 6000, rate * 512 / 375, true);     \
		mix(n);                                                     \
		COLDRUN(a, mix(n));                                         \
		row(name, a);                                               \
	} while(0)
	ADPCM("mixeur 1 voie mono, ADPCM, 22 050 Hz", 1, 1, 22050);
	ADPCM("mixeur 8 voies mono, ADPCM, 22 050 Hz", 8, 1, 22050);
	ADPCM("mixeur 1 voie stereo, ADPCM, 44 100 Hz", 1, 0, 44100);
#endif
	return 0;
}
