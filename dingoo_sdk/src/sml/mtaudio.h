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
// mtaudio_init() opens the output for two channels. A callback which gives one channel, or another rate, has it closed and opened
// again, which takes 0.3 s. To avoid that, call this first: mtaudio_buffer_set(NULL, 0, 1, inVolume, inRate);
extern void mtaudio_buffer_set(void* inBuffer, uintptr_t inSize, uint8_t inChannels, uint8_t inVolume, uint32_t inRate);

extern void mtaudio_pause(bool pause);



// A stream, for a program which computes its sound as it runs, such as an emulator:
//
//	mtaudio_stream_init(32768, 2, 4);
//	while(...) {
//		tempDraw = ((mtaudio_stream_left() >= 2) || (tempLate == 3)); // Late: this image is not drawn, up to 3 times in a row.
//		tempLate = (tempDraw ? 0 : (tempLate + 1));
//		(compute the sound of an image, and the image itself if tempDraw is true)
//		if(tempDraw)
//			display_flip(tempDisplay);
//		mtaudio_stream_write(tempSamples, tempCount); // Waits while the program is ahead: this gives it the right speed.
//	}
//
// The samples may have any rate: they are converted to the nearest one that the console plays. A rate that it plays itself costs
// no conversion: 8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100 and 48000 Hz on the A320. A lower one, and one channel
// instead of two, take less time in the program and in the firmware.

/**
	\brief Opens the sound output, instead of mtaudio_init()
	\param inRate the rate of the samples, from 1000 to 200000 Hz
	\param inChannels 1 or 2
	\param inAhead how many blocks are kept in advance, from 2 to 16: the sound of an image is heard at most inAhead + 1 images
	after mtaudio_stream_write() was given it, and as many images may last longer than they should before the sound breaks off
	\return false if there is no memory left or if the parameters are wrong
*/
extern bool mtaudio_stream_init(uint32_t inRate, uint32_t inChannels, uint32_t inAhead);
extern void mtaudio_stream_term(void);

/**
	\brief Gives a block of sound, then waits until fewer than inAhead blocks are left
	\param inSamples samples of 16 bits, the left one first. They are copied
	\param inCount the number of samples: the left and the right value count as one
	Give the sound of one image at once: the blocks are played one by one, and the program goes on each time one of them ends, so
	that the images are regular. A block of less than 10 ms waits for the next one, a block of more than 22 ms makes several.
	While mtaudio_pause(true) lasts, it does not wait, and what is given is lost.
*/
extern void mtaudio_stream_write(const int16_t* inSamples, uint32_t inCount);

/**
	\brief Returns the number of blocks that the firmware has not taken yet. It has up to two other ones
	After mtaudio_stream_write(), there are inAhead - 1 of them when the program is on time, and fewer when it is late.
*/
extern uint32_t mtaudio_stream_left(void);

/**
	\brief Changes the rate of the samples to come, without a break. The output keeps the rate chosen by mtaudio_stream_init()
*/
extern void mtaudio_stream_rate(uint32_t inRate);

/**
	\brief Sets the volume, from 0 to 30, which is the default
*/
extern void mtaudio_stream_volume(uint32_t inVolume);

#ifdef __cplusplus
}
#endif

#endif
