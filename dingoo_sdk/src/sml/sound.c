#include <sml/sound.h>

#include <stdlib.h>
#include <string.h>

#include <dingoo/ucos2.h>

#include <sml/mtaudio.h>

// The counts and the offset are in values: a stereo sound has two values for each of its samples.
typedef struct {
	int16_t*  sample_data;
	uintptr_t sample_count;
	uintptr_t sample_offset;
	uint32_t  sample_step;  // Samples to go forward for each one played, as 16.16 fixed point, or 0 for a 16 bit sound at 48 KHz.
	uint32_t  sample_fract; // Position between two samples, from 0 to 0xFFFF.
	uint8_t   sample_bits;
	uintptr_t sound_id;
	bool      stereo;
	bool      loop;
	bool      used;
} _channel_t;



volatile uintptr_t  _sound_sources_count = 16;
volatile _channel_t _sound_sources[16];
OS_EVENT*  _sound_sources_semaphore = NULL;

int16_t   _sound_buffer[3][4096];
uintptr_t _sound_buffer_used[3]  = { 0, 0, 0 };
uintptr_t _sound_buffer_size     = 4096;
uintptr_t _sound_buffer_volume   = 30; // From 0 to 30, as expected by the codec.

uintptr_t          _sound_buffer_mixing   = 0;
volatile uintptr_t _sound_buffer_playnext = 3;
volatile uintptr_t _sound_buffer_playing  = 3;

uint8_t       _sound_mixer_thread_id         = 255;
uintptr_t     _sound_mixer_thread_stack_size = 0;
OS_STK*       _sound_mixer_thread_stack      = NULL;
volatile bool _sound_mixer_thread_kill       = false;
volatile bool _sound_closing                 = false;

bool _sound_ready  = false;
bool _sound_atexit = false;

uintptr_t _sound_id_max = 1;



#ifndef max
#define max(x, y) ((x) > (y) ? (x) : (y))
#endif

#ifndef min
#define min(x, y) ((x) < (y) ? (x) : (y))
#endif

// Keeps a sum of values within 16 bits.
static inline int32_t _sound_clip(int32_t inValue) {
	if((uint32_t)(inValue + 0x8000) > 0xFFFF)
		inValue = ((inValue >> 31) ^ 0x7FFF);
	return inValue;
}

// Writes values of a sound to a part of the buffer that holds nothing yet.
static void _sound_copy(int16_t* outDest, const int16_t* inSrc, uintptr_t inCount, bool inStereo) {
	if(inStereo) {
		memcpy(outDest, inSrc, (inCount << 1));
		return;
	}
	for(; inCount != 0; inCount--, outDest += 2) {
		int32_t tempValue = *(inSrc++);
		outDest[0] = tempValue;
		outDest[1] = tempValue;
	}
}

// Adds values of a sound to the ones that the buffer holds already.
static void _sound_add(int16_t* outDest, const int16_t* inSrc, uintptr_t inCount, bool inStereo) {
	if(inStereo) {
		for(; inCount >= 4; inCount -= 4, outDest += 4, inSrc += 4) {
			int32_t a = (outDest[0] + inSrc[0]);
			int32_t b = (outDest[1] + inSrc[1]);
			int32_t c = (outDest[2] + inSrc[2]);
			int32_t d = (outDest[3] + inSrc[3]);
			outDest[0] = _sound_clip(a);
			outDest[1] = _sound_clip(b);
			outDest[2] = _sound_clip(c);
			outDest[3] = _sound_clip(d);
		}
		for(; inCount != 0; inCount--, outDest++)
			*outDest = _sound_clip(*outDest + *(inSrc++));
		return;
	}
	for(; inCount != 0; inCount--, outDest += 2) {
		int32_t tempValue = *(inSrc++);
		int32_t a = (outDest[0] + tempValue);
		int32_t b = (outDest[1] + tempValue);
		outDest[0] = _sound_clip(a);
		outDest[1] = _sound_clip(b);
	}
}

int16_t _sound_convert_buffer[512];

// Converts the next values of a sound to 16 bits and 48 KHz, and moves its position forward.
// Returns how many values were made: inCount, or less if the sound or the buffer ends before.
static uintptr_t _sound_convert(volatile _channel_t* inChannel, uintptr_t inCount) {
	const int16_t* tempSrc      = inChannel->sample_data;
	bool           tempBytes    = (inChannel->sample_bits == 8);
	uintptr_t      tempChannels = (inChannel->stereo ? 2 : 1);
	uintptr_t      tempEnd      = inChannel->sample_count;
	uintptr_t      tempOffset   = inChannel->sample_offset;
	uint32_t       tempStep     = inChannel->sample_step;
	uint32_t       tempFract    = inChannel->sample_fract;

	uintptr_t i, j;
	inCount = min(inCount, 512);
	for(i = 0; (i < inCount) && (tempOffset < tempEnd);) {
		// Each value is between the ones of two samples. The last sample of a loop is followed by the first one.
		uintptr_t tempNext = (tempOffset + tempChannels);
		if(tempNext >= tempEnd)
			tempNext = (inChannel->loop ? 0 : tempOffset);
		for(j = 0; j < tempChannels; j++, i++) {
			int32_t a, b;
			if(tempBytes) {
				a = ((((const uint8_t*)tempSrc)[tempOffset + j] - 128) << 8);
				b = ((((const uint8_t*)tempSrc)[tempNext + j] - 128) << 8);
			} else {
				a = tempSrc[tempOffset + j];
				b = tempSrc[tempNext + j];
			}
			_sound_convert_buffer[i] = (a + (((b - a) * (int32_t)(tempFract >> 1)) >> 15));
		}
		tempFract  += tempStep;
		tempOffset += ((tempFract >> 16) * tempChannels);
		tempFract  &= 0xFFFF;
	}

	inChannel->sample_offset = tempOffset;
	inChannel->sample_fract  = tempFract;
	return i;
}

static void _sound_channel_mix(volatile _channel_t* inChannel) {
	if((inChannel == NULL) || !inChannel->used)
		return;

	int16_t*       tempBuffer = _sound_buffer[_sound_buffer_mixing];
	uintptr_t      tempUsed   = _sound_buffer_used[_sound_buffer_mixing];
	uintptr_t      tempSize   = _sound_buffer_size;
	bool           tempStereo = inChannel->stereo;
	uintptr_t      i;
	for(i = 0; i < tempSize;) {
		// The beginning of the buffer already holds the sum of other sounds.
		bool      tempAdd   = (i < tempUsed);
		uintptr_t tempCount = ((tempAdd ? tempUsed : tempSize) - i);
		if(!tempStereo)
			tempCount >>= 1; // Each value goes to both sides.

		const int16_t* tempSrc;
		if(inChannel->sample_step != 0) {
			tempCount = _sound_convert(inChannel, tempCount);
			tempSrc   = _sound_convert_buffer;
		} else {
			uintptr_t tempOffset = inChannel->sample_offset;
			tempCount = min(tempCount, (inChannel->sample_count - tempOffset));
			tempSrc   = &inChannel->sample_data[tempOffset];
			inChannel->sample_offset = (tempOffset + tempCount);
		}

		if(tempAdd)
			_sound_add(&tempBuffer[i], tempSrc, tempCount, tempStereo);
		else
			_sound_copy(&tempBuffer[i], tempSrc, tempCount, tempStereo);
		i += (tempStereo ? tempCount : (tempCount << 1));

		if(inChannel->sample_offset >= inChannel->sample_count) {
			if(!inChannel->loop) {
				inChannel->used = false;
				break;
			}
			do {
				inChannel->sample_offset -= inChannel->sample_count;
			} while(inChannel->sample_offset >= inChannel->sample_count);
		}
	}

	if(i > tempUsed)
		_sound_buffer_used[_sound_buffer_mixing] = i;
}



void _sound_mixer_thread(void* inDummy) {
	uintptr_t i;
	uint8_t tempError;

	while(!_sound_mixer_thread_kill) {
		_sound_buffer_mixing = 0;
		while((_sound_buffer_mixing == _sound_buffer_playnext) || (_sound_buffer_mixing == _sound_buffer_playing))
			_sound_buffer_mixing++;

		OSSemPend(_sound_sources_semaphore, 0, &tempError);
		_sound_buffer_used[_sound_buffer_mixing] = 0;
		for(i = 0; i < _sound_sources_count; i++)
			_sound_channel_mix(&_sound_sources[i]);
		OSSemPost(_sound_sources_semaphore);

		// Wait until the previous buffer is taken to be played, which never happens if the sound is paused.
		while((_sound_buffer_playnext < 3) && !_sound_mixer_thread_kill)
			OSTimeDly(1);
		if(!_sound_mixer_thread_kill)
			_sound_buffer_playnext = _sound_buffer_mixing;
	}
	_sound_mixer_thread_kill = false;
	OSTaskDel(_sound_mixer_thread_id);
}

void _sound_callback() {
	_sound_buffer_playing = 3;

	// Wait until there is a buffer to be played. There won't be any more of them when the sound is being closed.
	while(_sound_buffer_playnext >= 3) {
		if(_sound_closing) {
			mtaudio_buffer_set(NULL, 0, 2, _sound_buffer_volume, 48000);
			return;
		}
		OSTimeDly(1);
	}

	_sound_buffer_playing  = _sound_buffer_playnext;
	_sound_buffer_playnext = 3;

	if(_sound_buffer_used[_sound_buffer_playing] == 0) {
		mtaudio_buffer_set(NULL, 0, 2, _sound_buffer_volume, 48000);
		return;
	}

	mtaudio_buffer_set(_sound_buffer[_sound_buffer_playing], (_sound_buffer_used[_sound_buffer_playing] << 1), 2, _sound_buffer_volume, 48000);
}



bool sound_init() {
	if(_sound_ready)
		sound_term();

	uintptr_t i;
	for(i = 0; i < _sound_sources_count; i++)
		_sound_sources[i].used = false;
	_sound_buffer_playnext = 3;
	_sound_buffer_playing  = 3;
	_sound_closing         = false;

	_sound_sources_semaphore = OSSemCreate(1);
	if(_sound_sources_semaphore == NULL)
		return false;

	uint8_t tempError;
	if(!mtaudio_init(_sound_callback,48000)) {
		OSSemDel(_sound_sources_semaphore, OS_DEL_NO_PEND, &tempError);
		_sound_sources_semaphore = NULL;
		return false;
	}

	_sound_mixer_thread_stack_size = 1024;
	_sound_mixer_thread_stack = (OS_STK*)malloc(_sound_mixer_thread_stack_size * sizeof(OS_STK));
	if(_sound_mixer_thread_stack == NULL) {
		_sound_closing = true;
		mtaudio_term();
		OSSemDel(_sound_sources_semaphore, OS_DEL_NO_PEND, &tempError);
		_sound_sources_semaphore = NULL;
		return false;
	}

	uint8_t j;
	for(i = 6;; i++) {
		j = OSTaskCreate(_sound_mixer_thread, NULL, (void*)((uintptr_t)&_sound_mixer_thread_stack[_sound_mixer_thread_stack_size - 1] & ~7), i); // Aligned on 8 bytes.
		if(j == OS_NO_ERR)
			break;
		if(j >= OS_PRIO_INVALID) {
			free(_sound_mixer_thread_stack);
			_sound_mixer_thread_stack = NULL;
			_sound_closing = true;
			mtaudio_term();
			OSSemDel(_sound_sources_semaphore, OS_DEL_NO_PEND, &tempError);
			_sound_sources_semaphore = NULL;
			return false;
		}
	}
	_sound_mixer_thread_id = i;

	_sound_ready = true;
	if(!_sound_atexit && (atexit(sound_term) != 0))
		sound_term();
	_sound_atexit = true;
	return _sound_ready;
}

void sound_term() {
	if(!_sound_ready)
		return;
	_sound_ready = false;

	_sound_closing = true;
	_sound_mixer_thread_kill = true;
	while(_sound_mixer_thread_kill)
		OSTimeDly(1);

	free(_sound_mixer_thread_stack);
	_sound_mixer_thread_stack = NULL;

	mtaudio_term();
	uint8_t tempError;
	OSSemDel(_sound_sources_semaphore, OS_DEL_NO_PEND, &tempError);
	_sound_sources_semaphore = NULL;
}

uintptr_t sound_play(sound_t inSound, bool inLoop) {
	if(_sound_sources_semaphore == NULL)
		return 0;
	if(inSound.sample_count == 0)
		return 0;
	if(inSound.sample_data == NULL)
		return 0;
	if((inSound.sample_bits != 8) && (inSound.sample_bits != 16))
		return 0;
	if((inSound.sample_rate == 0) || (inSound.sample_rate > 192000))
		return 0;
	if((inSound.channels == 0) || (inSound.channels > 2))
		return 0;

	uint8_t tempError;
	OSSemPend(_sound_sources_semaphore, 0, &tempError);

	uintptr_t i, tempId = 0;
	for(i = 0; i < _sound_sources_count; i++) {
		if(!_sound_sources[i].used) {
			tempId = _sound_id_max++;
			_sound_sources[i].sample_data   = inSound.sample_data;
			_sound_sources[i].sample_count  = inSound.sample_count * inSound.channels; // The mixer counts values, not stereo pairs.
			_sound_sources[i].sample_offset = 0;
			_sound_sources[i].sample_fract  = 0;
			_sound_sources[i].sample_bits   = inSound.sample_bits;
			if((inSound.sample_bits == 16) && (inSound.sample_rate == 48000))
				_sound_sources[i].sample_step = 0;
			else
				_sound_sources[i].sample_step = (((inSound.sample_rate << 9) + 187) / 375); // sample_rate * 65536 / 48000
			_sound_sources[i].sound_id      = tempId;
			_sound_sources[i].stereo        = (inSound.channels == 2);
			_sound_sources[i].loop          = inLoop;
			_sound_sources[i].used          = true;
			break;
		}
	}

	OSSemPost(_sound_sources_semaphore);
	return tempId;
}

void sound_stop(uintptr_t inSound) {
	if((_sound_sources_semaphore == NULL) || (inSound >= _sound_id_max))
		return;

	uint8_t tempError;
	OSSemPend(_sound_sources_semaphore, 0, &tempError);

	uintptr_t i;
	for(i = 0; i < _sound_sources_count; i++) {
		if((inSound == 0) || (_sound_sources[i].sound_id == inSound))
			_sound_sources[i].used = false;
	}

	OSSemPost(_sound_sources_semaphore);
}



uintptr_t sound_volume_set(uintptr_t inVolume) {
	uintptr_t tempVol = min(inVolume, 100);
	_sound_buffer_volume = (((tempVol * 30) + 50) / 100);
	return tempVol;
}

uintptr_t sound_buffer_size_set(uintptr_t inSamples) {
	uintptr_t tempSize = (min(max(inSamples, 1024), 2048) & ~7);
	uint8_t   tempError;
	if(_sound_sources_semaphore != NULL)
		OSSemPend(_sound_sources_semaphore, 0, &tempError);
	_sound_buffer_size = (tempSize << 1);
	if(_sound_sources_semaphore != NULL)
		OSSemPost(_sound_sources_semaphore);
	return tempSize;
}
