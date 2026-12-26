#include <dingoo/audio.h>
int audio_c(void) {
	waveout_args args = {48000, AFMT_S16_LE, 2, 30};
	return args.sample_rate + args.volume;
}
