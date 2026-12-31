#include <sml/mtaudio.h>

#include <stdlib.h>

#include <dingoo/ucos2.h>
#include <dingoo/audio.h>



bool          _audio_ready             = false;
bool          _audio_atexit            = false;
waveout_inst* _audio_inst              = NULL;
uint8_t       _audio_thread_id         = 255;
uintptr_t     _audio_thread_stack_size = 0;
OS_STK*       _audio_thread_stack      = NULL;
volatile bool _audio_thread_kill       = false;

void*    _audio_buffer          = NULL;
uint32_t _audio_buffer_size     = 0;

uint8_t  _audio_buffer_channels = 2;
uint8_t  _audio_buffer_volume   = 30;

uint32_t _audio_buffer_rate     = 48000;
uint8_t  _audio_buffer_bits     = AFMT_S16_LE;

volatile bool _audio_pause      = false;
bool          _audio_short      = false; // The buffer lasts less than 20 ms.

void (*_audio_callback)() = NULL;



// Opens the output from the task of the sound. When the battery is low, waveout_open() draws the warning of the firmware, and may
// even switch the console off: this takes up to 22 KB of stack. The task has 4 KB, so it gets another stack for that time.
#ifdef MPU_JZ4740
#define _AUDIO_OPEN_STACK 24576

extern int _start_on_stack(int (*inFunction)(char*), char* inArgument, void* inTop); // In dingoo.S.

static int _audio_open_on_stack(char* inArgs) {
	_audio_inst = waveout_open((waveout_args*)inArgs);
	return 0;
}
#endif

static void _audio_open(waveout_args* inArgs) {
#ifdef MPU_JZ4740
	uint8_t* tempStack = (uint8_t*)malloc(_AUDIO_OPEN_STACK);
	if(tempStack != NULL) {
		_start_on_stack(_audio_open_on_stack, (char*)inArgs, (void*)((uintptr_t)(tempStack + _AUDIO_OPEN_STACK) & ~(uintptr_t)7));
		free(tempStack);
		return;
	}
#endif
	_audio_inst = waveout_open(inArgs);
}



void _audio_thread(void* inDummy) {
	while(!_audio_thread_kill) {
		// The firmware plays a buffer while another one waits. This task looks at each tick of the system whether one of
		// them is free, and calls the callback up to 10 ms later: soon enough when a buffer lasts 20 ms. Shorter ones are
		// written without looking: waveout_write() sleeps until there is room and wakes up at that very moment. The
		// callback is then called one buffer earlier.
#ifdef MPU_CC1800
		if(_audio_pause) {
#else
		if(_audio_pause || (!_audio_short && !waveout_can_write())) {
#endif
			OSTimeDly(1);
			continue;
		}
		_audio_callback();
		if((_audio_buffer == NULL) || (_audio_inst == NULL)) {
			OSTimeDly(1);
			continue;
		}
		waveout_write(_audio_inst, _audio_buffer, _audio_buffer_size);
	}
	_audio_thread_kill = false;
	OSTaskDel(_audio_thread_id);
}



bool mtaudio_init(void* inCallback,uint32_t inRate) {
	if(_audio_ready)
		mtaudio_term();

	// Before anything else: there is then nothing to undo if it fails.
	if(!_audio_atexit && (atexit(mtaudio_term) != 0))
		return false;
	_audio_atexit = true;

	_audio_thread_stack_size = 1024;
	_audio_thread_stack = (OS_STK*)malloc(_audio_thread_stack_size * sizeof(OS_STK));
	if(_audio_thread_stack == NULL)
		return false;

	inRate = waveout_nearest_rate(inRate);
	waveout_args tempArgs = { inRate, _audio_buffer_bits, _audio_buffer_channels, _audio_buffer_volume };

	_audio_inst = waveout_open(&tempArgs);
	if(_audio_inst == NULL) {
		free(_audio_thread_stack);
		_audio_thread_stack = NULL;
		return false;
	}
	_audio_buffer_rate = inRate;

	_audio_callback = inCallback;
	_audio_ready    = true; // The task calls the callback at once, which may open the output again with another format.
	uint8_t i, j;
	for(i = 5;; i++) {
		j = os_task_create(_audio_thread, NULL, _audio_thread_stack, _audio_thread_stack_size, i);
		if(j == OS_NO_ERR)
			break;
		if(j >= OS_PRIO_INVALID) {
			_audio_ready = false;
			waveout_close(_audio_inst);
			_audio_inst = NULL;
			free(_audio_thread_stack);
			_audio_thread_stack = NULL;
			return false;
		}
	}
	_audio_thread_id = i;

	return true;
}

void mtaudio_term() {
	if(!_audio_ready)
		return;

	_audio_thread_kill = true;
	while(_audio_thread_kill)
		OSTimeDly(1);

	free(_audio_thread_stack);
	_audio_thread_stack = NULL;

	if(_audio_inst != NULL)
		waveout_close(_audio_inst);
	_audio_inst = NULL;

	_audio_callback = NULL;
	_audio_pause = false;
	_audio_ready = false;
}


void mtaudio_buffer_set(void* inBuffer, uintptr_t inSize, uint8_t inChannels, uint8_t inVolume, uint32_t inRate) {
	_audio_buffer      = NULL;
	_audio_buffer_size = 0;

	if((inChannels == 0) || (inChannels > 2))
		return;

	if(inVolume > 30)
		inVolume = 30;
	inRate = waveout_nearest_rate(inRate);

	if(!_audio_ready) {
		// The sound output isn't open: mtaudio_init() opens it with these settings, except for the rate, which it is given.
		_audio_buffer_channels = inChannels;
		_audio_buffer_volume   = inVolume;
	} else if ((_audio_inst == NULL) || (inChannels != _audio_buffer_channels) || (inRate != _audio_buffer_rate))  {
		if(_audio_inst != NULL) // NULL if the firmware could not open it again, last time.
			waveout_close(_audio_inst);
    waveout_args tempArgs = { inRate, _audio_buffer_bits, inChannels, inVolume };
		_audio_open(&tempArgs);
		if(_audio_inst == NULL) {
      tempArgs.sample_rate = _audio_buffer_rate;
			tempArgs.channel = _audio_buffer_channels;
			tempArgs.volume  = _audio_buffer_volume;
			_audio_open(&tempArgs);
			return;
		}
    _audio_buffer_rate = inRate;
		_audio_buffer_channels = inChannels;
		_audio_buffer_volume   = inVolume;
	} else if(inVolume != _audio_buffer_volume) {
#ifdef MPU_CC1800
		SYSSetVolume(inVolume);
#else
		waveout_set_volume(inVolume);
#endif
		_audio_buffer_volume = inVolume;
	}

	_audio_buffer      = inBuffer;
	_audio_buffer_size = inSize;
	_audio_short       = ((inSize * 25) < (_audio_buffer_rate * _audio_buffer_channels));
}


void mtaudio_pause(bool pause) {
  _audio_pause = pause;
}
