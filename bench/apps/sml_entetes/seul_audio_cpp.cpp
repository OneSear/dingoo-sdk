#include <dingoo/audio.h>
extern "C" int audio_cpp(void) {
	waveout_args args = {48000, AFMT_S16_LE, 2, 30};
	return args.sample_rate + args.volume;
}
