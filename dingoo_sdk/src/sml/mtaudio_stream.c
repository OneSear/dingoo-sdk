#include <sml/mtaudio.h>

#include <stdlib.h>
#include <string.h>

#include <dingoo/ucos2.h>
#include <dingoo/audio.h>

// The blocks wait in slots of 1/45 s, which the task of mtaudio.c hands to the firmware one by one, straight from here. The firmware
// has two buffers only: a slot is always written at once, since two short ones would leave it without sound too soon.

#define _AHEAD_MAX 16
#define _PART_MAX  16384 // Samples converted at once: their position holds in 32 bits.

extern volatile bool _audio_pause; // In mtaudio.c.
extern bool          _audio_short;

static int16_t*          _stream_slots    = NULL; // NULL while the stream is closed.
static uint32_t          _stream_channels = 2;
static uint32_t          _stream_output;              // The rate at which the console plays.
static uint32_t          _stream_size;                // The size of a slot, in samples.
static uint32_t          _stream_ahead;               // The number of slots.
static uint16_t          _stream_count[_AHEAD_MAX];   // The number of samples in each of them.
static uint32_t          _stream_filled;              // The number of samples in the one which is being filled.
static volatile uint32_t _stream_write;               // How many slots were filled since the beginning, and how many
static volatile uint32_t _stream_read;                // the firmware has taken.
static volatile uint32_t _stream_volume   = 30;
static OS_EVENT*         _stream_event    = NULL;     // Posted when a slot is free, if the program waits for it.
static volatile bool     _stream_waits;
static bool              _stream_atexit   = false;

static uint32_t          _stream_step;                // From a sample of the output to the next one, in 1/65536 of a source sample.
static uint32_t          _stream_pos;                 // The next sample of the output: 0 is _stream_last, 65536 the next source sample.
static int16_t           _stream_last[2];

// What the task of the sound uses:
static bool     _stream_taken;                        // waveout_write() was given a slot.
static uint32_t _stream_rest;                         // The number of samples that the firmware still has, about.
static uint32_t _stream_alone;                        // How many times a slot was left alone, see below.



// Called by the task of mtaudio.c, once waveout_write() has returned, or 10 ms after it got nothing from here.
static void _stream_callback(void) {
	if(_stream_taken) {
		_stream_taken = false;
		_stream_read++;
		if(_stream_waits)
			OSSemPost(_stream_event);
	} else
		_stream_rest -= ((_stream_rest < (_stream_output / 100)) ? _stream_rest : (_stream_output / 100));

	// When the sound has broken off, it starts again with two slots, or the next image that lasts too long would break it off again.
	// A slot which stays alone is played after 50 ms.
	uint32_t tempLeft = (_stream_write - _stream_read);
	if((tempLeft == 0) || ((tempLeft == 1) && (_stream_rest == 0) && (_stream_alone < 5))) {
		_stream_alone = ((tempLeft == 0) ? 0 : (_stream_alone + 1));
		mtaudio_buffer_set(NULL, 0, _stream_channels, _stream_volume, _stream_output);
		return;
	}

	uint32_t tempSlot  = (_stream_read % _stream_ahead);
	uint32_t tempCount = _stream_count[tempSlot];
	_stream_taken = true;
	_stream_alone = 0;
	_stream_rest  = (((_stream_rest < _stream_size) ? _stream_rest : _stream_size) + tempCount);
	mtaudio_buffer_set(&_stream_slots[tempSlot * _stream_size * _stream_channels], (tempCount * _stream_channels * sizeof(int16_t)),
		_stream_channels, _stream_volume, _stream_output);
	_audio_short = true; // waveout_write() sleeps until a buffer of the firmware ends, and wakes up at that very moment.
}

// Ends the slot which is being filled, and waits until there is another one. Returns false if there is still none.
static bool _stream_next(void) {
	_stream_count[_stream_write % _stream_ahead] = _stream_filled;
	_stream_filled = 0;
	_stream_write++;

	// A buffer of the firmware lasts 22 ms at most: after one second, the sound is not played any more.
	uint32_t i;
	uint8_t  tempError;
	_stream_waits = true;
	for(i = 0; ((_stream_write - _stream_read) >= _stream_ahead) && !_audio_pause && (i < 10); i++)
		OSSemPend(_stream_event, 10, &tempError);
	_stream_waits = false;
	return ((_stream_write - _stream_read) < _stream_ahead);
}

// Linear interpolation. inPos is counted from the first sample.
static uint32_t _stream_convert(int16_t* outSamples, uint32_t inCount, const int16_t* inSamples, uint32_t inPos, uint32_t inStep, uint32_t inChannels) {
	const int16_t* tempEnd = &outSamples[inCount * inChannels];
	if(inChannels == 1) {
		while(outSamples != tempEnd) {
			const int16_t* tempIn   = &inSamples[inPos >> 16];
			int32_t        tempFrac = ((inPos >> 1) & 0x7FFF);
			int32_t        tempA    = tempIn[0];
			inPos += inStep;
			*outSamples++ = (tempA + (((tempIn[1] - tempA) * tempFrac) >> 15));
		}
	} else {
		while(outSamples != tempEnd) {
			const int16_t* tempIn   = &inSamples[(inPos >> 16) * 2];
			int32_t        tempFrac = ((inPos >> 1) & 0x7FFF);
			int32_t        tempA    = tempIn[0];
			int32_t        tempB    = tempIn[1];
			int32_t        tempC    = (((tempIn[2] - tempA) * tempFrac) >> 15);
			int32_t        tempD    = (((tempIn[3] - tempB) * tempFrac) >> 15);
			inPos += inStep;
			outSamples[0] = (tempA + tempC);
			outSamples[1] = (tempB + tempD);
			outSamples   += 2;
		}
	}
	return inPos;
}



bool mtaudio_stream_init(uint32_t inRate, uint32_t inChannels, uint32_t inAhead) {
	mtaudio_stream_term();
	if((inRate < 1000) || (inRate > 200000) || (inChannels == 0) || (inChannels > 2) || (inAhead < 2) || (inAhead > _AHEAD_MAX))
		return false;

	_stream_output   = waveout_nearest_rate(inRate);
	_stream_channels = inChannels;
	_stream_ahead    = inAhead;
	_stream_size     = (_stream_output / 45);
	_stream_filled   = 0;
	_stream_write    = 0;
	_stream_read     = 0;
	_stream_waits    = false;
	_stream_taken    = false;
	_stream_rest     = 0;
	_stream_alone    = 0;
	_stream_pos      = 65536;
	mtaudio_stream_rate(inRate);

	_stream_event = OSSemCreate(0);
	if(_stream_event == NULL)
		return false;
	_stream_slots = (int16_t*)malloc(_stream_ahead * _stream_size * _stream_channels * sizeof(int16_t));
	if(_stream_slots != NULL) {
		mtaudio_term();
		mtaudio_buffer_set(NULL, 0, _stream_channels, _stream_volume, _stream_output); // mtaudio_init() opens the output with this.
		if(mtaudio_init(_stream_callback, _stream_output)) {
			if(!_stream_atexit && (atexit(mtaudio_stream_term) != 0))
				mtaudio_stream_term();
			_stream_atexit = true;
			return (_stream_slots != NULL);
		}
	}
	mtaudio_stream_term();
	return false;
}

void mtaudio_stream_term(void) {
	uint8_t tempError;
	if(_stream_event == NULL)
		return;
	if(_stream_slots != NULL)
		mtaudio_term();
	OSSemDel(_stream_event, OS_DEL_ALWAYS, &tempError);
	_stream_event = NULL;
	free(_stream_slots);
	_stream_slots = NULL;
}

void mtaudio_stream_write(const int16_t* inSamples, uint32_t inCount) {
	if((_stream_slots == NULL) || _audio_pause || ((_stream_write - _stream_read) >= _stream_ahead))
		return;

	while(inCount != 0) {
		uint32_t tempPart = ((inCount < _PART_MAX) ? inCount : _PART_MAX);
		uint32_t tempMake, tempRoom, tempDone;
		if(_stream_step == 65536) {
			for(tempDone = 0; tempDone < tempPart; tempDone += tempMake) {
				int16_t* tempOut = &_stream_slots[(((_stream_write % _stream_ahead) * _stream_size) + _stream_filled) * _stream_channels];
				tempRoom = (_stream_size - _stream_filled);
				tempMake = (((tempPart - tempDone) < tempRoom) ? (tempPart - tempDone) : tempRoom);
				memcpy(tempOut, &inSamples[tempDone * _stream_channels], (tempMake * _stream_channels * sizeof(int16_t)));
				_stream_filled += tempMake;
				if((_stream_filled == _stream_size) && !_stream_next())
					return;
			}
			_stream_pos = 65536;
		} else {
			// Before the first new sample, the interpolation needs the last one of the previous block.
			int16_t tempPair[4];
			memcpy(tempPair, _stream_last, (_stream_channels * sizeof(int16_t)));
			memcpy(&tempPair[_stream_channels], inSamples, (_stream_channels * sizeof(int16_t)));
			while(_stream_pos < (tempPart << 16)) {
				int16_t* tempOut   = &_stream_slots[(((_stream_write % _stream_ahead) * _stream_size) + _stream_filled) * _stream_channels];
				bool     tempFirst = (_stream_pos < 65536);
				tempRoom = (_stream_size - _stream_filled);
				tempMake = ((((tempFirst ? 65536 : (tempPart << 16)) - 1 - _stream_pos) / _stream_step) + 1);
				if(tempMake > tempRoom)
					tempMake = tempRoom;
				if(tempFirst)
					_stream_pos = _stream_convert(tempOut, tempMake, tempPair, _stream_pos, _stream_step, _stream_channels);
				else
					_stream_pos = (_stream_convert(tempOut, tempMake, inSamples, (_stream_pos - 65536), _stream_step, _stream_channels) + 65536);
				_stream_filled += tempMake;
				if((_stream_filled == _stream_size) && !_stream_next())
					return;
			}
			_stream_pos -= (tempPart << 16);
		}
		inSamples += (tempPart * _stream_channels);
		inCount   -= tempPart;
		memcpy(_stream_last, &inSamples[-(int32_t)_stream_channels], (_stream_channels * sizeof(int16_t)));
	}

	if(_stream_filled >= (_stream_output / 100))
		_stream_next();
}

uint32_t mtaudio_stream_left(void) {
	return (_stream_write - _stream_read);
}

void mtaudio_stream_rate(uint32_t inRate) {
	if((_stream_output == 0) || (inRate < 1000) || (inRate > 200000))
		return;
	_stream_step = (((inRate / _stream_output) << 16) + ((((inRate % _stream_output) << 16) + (_stream_output / 2)) / _stream_output));
}

void mtaudio_stream_volume(uint32_t inVolume) {
	_stream_volume = ((inVolume > 30) ? 30 : inVolume);
}
