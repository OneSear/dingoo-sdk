#ifndef __dingoo_audio_h__
#define __dingoo_audio_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

/* Audio Sample Format */
#define	AFMT_U8			8
#define AFMT_S16_LE		16

/* PCM ioctl command */
#define PCM_SET_SAMPLE_RATE 0
#define PCM_SET_CHANNEL     1
#define PCM_SET_FORMAT      2
#define PCM_SET_VOL         3
#define PCM_GET_VOL         4
#ifdef MPU_JZ4740
/* The firmware of the A320 (1.20 and 1.22) knows the commands 0 to 9, and returns -1 for the others. From 5 on they are not
 * those of the Ingenic sources, listed below for the other consoles: 5 doesn't tell the room left, it sets a gain. */
#define PCM_SET_GAIN        5 /* Bits 20 to 16 of the register CDCCR2 of the codec; 0 also mutes the headphones. */
#define PCM_GET_GAIN        6
#define PCM_SET_SIDES       9 /* 0: stereo, 1: the left side on both, 2: the right side on both, 3: sides swapped. */
#else
#define PCM_SET_HP_VOL      6
#define PCM_GET_HP_VOL      7
#define PCM_GET_SPACE       5
#define PCM_SET_PAUSE       8
#define PCM_SET_PLAY        9
#define PCM_RESET           10
#define PCM_SET_REPLAY      11
#define PCM_SET_RECORD      12
#define PCM_SET_MUTE        13
#define PCM_SET_EQPLAY      14
#define PCM_SET_VOLFUNCTION 15
#define PCM_GET_SAMPLE_MAX  16
#define PCM_SET_RECORD_FM   17
#endif

// The following are found in the ingenic ucosii source.
extern int   pcm_ioctl(unsigned int cmd, unsigned long arg);
extern int   pcm_can_write();


// Waveout types.
typedef struct {
	uint32_t sample_rate;
	uint16_t format;
	uint8_t  channel;
	uint8_t  volume;
} waveout_args;

typedef void waveout_inst;

// Returns the nearest sampling rate that the firmware of the A320 can play. With any other one, waveout_open() succeeds, and
// the sound is played at 8000 Hz.
static inline uint32_t waveout_nearest_rate(uint32_t inRate) {
#ifdef MPU_JZ4740
	static const uint16_t tempRates[9] = { 8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000 };
	uint32_t i, tempBest = 0;
	for(i = 1; i < 9; i++) {
		// Above the middle of two rates, the higher one is nearer.
		if((inRate * 2) > ((uint32_t)tempRates[i - 1] + tempRates[i]))
			tempBest = i;
	}
	return tempRates[tempBest];
#else
	return inRate;
#endif
}

// The following come from joyrider and from disassembly. On the A320:
// - waveout_open() takes 0.3 s and never fails. The format must be AFMT_S16_LE: the firmware plays 8 bits almost muted. The
//   volume goes from 0 to 30.
// - waveout_write() gives the samples to one of the two buffers of the firmware, 8192 samples each at most, and sleeps until
//   one of them is free: it returns when everything is taken, not when it has been played. waveout_can_write() tells
//   whether one is free.
// - waveout_close() waits for the end of the buffer which is played. The firmware closes the output 6 s later, from an
//   interrupt, unless waveout_open() is called before; waveout_close_at_once() closes it at once. In both cases the closing
//   keeps the processor busy for 0.2 s.
extern void* waveout_open(waveout_args*);
extern int   waveout_write(waveout_inst*, char* buffer, int count);
extern int   waveout_close(waveout_inst*);
extern void  waveout_close_at_once(waveout_inst*);
extern int   waveout_can_write();
extern int   waveout_set_volume(unsigned int vol);

extern unsigned long StartSwTimer(unsigned long handle, unsigned int count, void* handler, unsigned long option);

#ifdef __cplusplus
}
#endif

#endif
