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

// The following come from joyrider and from disassembly.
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
