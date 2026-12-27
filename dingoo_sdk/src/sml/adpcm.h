#ifndef __sml_adpcm_h__
#define __sml_adpcm_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

/*
	Decoder of IMA ADPCM, the format 0x11 of WAV files, which has 4 bits for each value instead of 16. wav_load() keeps such a
	sound as it is, and sound_play() decodes it while it plays: the functions below are only of use to do something else with it.

	The data is made of blocks of the same size. They begin with 4 bytes for each channel, which give one sample. After them,
	each byte of a mono sound gives 2 samples, and each 8 bytes of a stereo one give 8: 4 bytes for the left, 4 for the right.
*/

/*! Number of values in the table that the decoder needs, which takes 5696 bytes. */
#define ADPCM_TABLE_SIZE (89 * 16)

/*! What the decoder has to know about a channel to go on from where it stopped. */
typedef struct {
	int32_t  value; /*!< the last value that was decoded */
	uint32_t line;  /*!< where the table has the next changes, in bytes */
} adpcm_channel_t;

/**
	\brief Makes the table, in 0.2 ms
	\param outTable ADPCM_TABLE_SIZE values
*/
extern void adpcm_table_init(int32_t* outTable);

/**
	\brief Gives the number of samples in the data. The left and the right value of a stereo sound count as one
	\param inSize the size of the data in bytes. The last block may be shorter than the other ones
	\param inBlockSize the size of a block in bytes
	\param inChannels 1 or 2
	\return the number of samples, or 0 if there can't be such blocks
*/
extern uint32_t adpcm_sample_count(uint32_t inSize, uint32_t inBlockSize, uint32_t inChannels);

/**
	\brief Decodes the beginning of a block, which is 4 bytes for each channel: one sample
	\param outState as many as there are channels
	\param outDest one value for each channel
*/
extern void adpcm_block_begin(adpcm_channel_t* outState, int16_t* outDest, const uint8_t* inSrc, uint32_t inChannels);

/**
	\brief Decodes the following bytes of a block, all at once or in several times
	\param inSize any number of bytes for a mono sound, or a multiple of 8 for a stereo one
	\param outDest 2 values for each byte
*/
extern void adpcm_decode(const int32_t* inTable, adpcm_channel_t* ioState, int16_t* outDest, const uint8_t* inSrc, uint32_t inSize, uint32_t inChannels);

#ifdef __cplusplus
}
#endif

#endif
