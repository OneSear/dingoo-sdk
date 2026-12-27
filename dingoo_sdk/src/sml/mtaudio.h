#ifndef __sml_mtaudio_h__
#define __sml_mtaudio_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

extern bool mtaudio_init(void* inCallback,uint32_t inRate);
extern void mtaudio_term();

// Gives the samples to play next: 16 bits, inSize bytes. To be called from the callback given to mtaudio_init(), which runs
// in the task of the sound, or before mtaudio_init(). A sampling rate that the console can't play is replaced by the nearest
// one, see waveout_nearest_rate() in dingoo/audio.h.
extern void mtaudio_buffer_set(void* inBuffer, uintptr_t inSize, uint8_t inChannels, uint8_t inVolume, uint32_t inRate);

extern void mtaudio_pause(bool pause);

#ifdef __cplusplus
}
#endif

#endif
