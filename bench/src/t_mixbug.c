/* Son stéréo à nombre impair de trames : le mixeur ne doit ni se bloquer, ni échanger gauche et droite (partie 6.1).
 * FAST : version réécrite au lieu de celle du SDK. */
#include "bench.h"
#include "sound.c" /* le fichier du SDK lui-même, pour accéder à son type de voie privé */
#include "fast_mix.h"
#ifdef FAST
#define MIX(c) n_mix((_channel_t*)(c))
#else
#define MIX(c) _sound_channel_mix(c)
#endif
#define P(s) out(1, s)
#define N(v) outu(1, v, 0)
static int16_t smp[70000];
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
static void play(int channels, u32 frames, bool loop) {
	sound_t s = {smp, frames, 48000, 16, channels};
	sound_play(s, loop);
}
static void mix(u32 buffers) {
	u32 i;
	while(buffers--) {
		_sound_buffer_used[0] = 0;
		for(i = 0; i < 16; i++)
			MIX(&_sound_sources[i]);
	}
}
int main(void) {
	u32 i;
	_sound_buffer_mixing = 0;
	for(i = 0; i < 70000; i++) /* gauche = 1, droite = 2 */
		smp[i] = 1 + (i & 1);
	play(2, 5, true);
	mix(1);
	P("stereo de 5 trames en boucle (gauche=1, droite=2) : ");
	for(i = 0; i < 16; i++)
		N(_sound_buffer[0][i]);
	P("\n");
	sound_stop(0);
	P("stereo de 62398 trames, puis mono : ");
	play(2, 62398, false);
	play(1, 60000, false);
	mix(40);
	P("termine\nmono, puis stereo de 62399 trames : ");
	play(1, 60000, false);
	play(2, 62399, false);
	mix(40);
	P("termine\nstereo de 62399 trames, puis mono : ");
	play(2, 62399, false); /* autant de trames que samples/sml_mixer_demo/test.wav */
	play(1, 60000, false);
	mix(40);
	P("termine\n");
	return 0;
}
