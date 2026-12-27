#ifndef __sml_sound_h__
#define __sml_sound_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

typedef struct {
	int16_t* sample_data;
	uint32_t sample_count; /*!< the number of samples: the left and the right value of a stereo sound count as one */
	uint32_t sample_rate;  /*!< from 1 to 192000 Hz. Any other rate than 48000 Hz is converted while the sound plays */
	uint8_t  sample_bits;  /*!< 16, 8 for unsigned bytes, or 4 for IMA ADPCM, which is decoded while the sound plays */
	uint8_t  channels;     /*!< 1 or 2 */
	uint16_t block_size;   /*!< the size of the blocks of an IMA ADPCM sound in bytes. The other ones don't use it */
} sound_t;

extern bool sound_init();
extern void sound_term();

/**
	\brief Plays a sound
	\return the number to give to sound_stop(), or 0 if the sound is not played: there are 16 of them already, sound_init()
	did not succeed, the format is not supported, or there is no memory left for the first IMA ADPCM sound, which takes 8 KB
	until sound_term()
*/
extern uintptr_t sound_play(sound_t inSound, bool inLoop);

/**
	\brief Stops a sound
	\param inSound the number that sound_play() returned. 0 stops all the sounds
*/
extern void      sound_stop(uintptr_t inSound);

/**
	\brief Sets the volume of all the sounds
	\param inVolume from 0 (silence) to 100 (loudest)
	\return the volume that was set
*/
extern uintptr_t sound_volume_set(uintptr_t inVolume);

/**
	\brief Sets how many samples are mixed at once
	\param inSamples from 1024 (21 ms) to 2048 (43 ms), which is the default
	\return the number of samples that was set
	A sound starts sooner with a shorter buffer, but breaks up if the application keeps the mixer from running in time.
*/
extern uintptr_t sound_buffer_size_set(uintptr_t inSamples);

#ifdef __cplusplus
}
#endif

#endif
