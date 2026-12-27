/*
    SDL - Simple DirectMedia Layer
    Copyright (C) 1997-2009 Sam Lantinga

    This library is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

    This library is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
    Lesser General Public License for more details.

    You should have received a copy of the GNU Lesser General Public
    License along with this library; if not, write to the Free Software
    Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA

    Sam Lantinga
    slouken@libsdl.org
*/
#include "SDL_config.h"

/* Allow access to a raw mixing buffer */

#include "SDL_timer.h"
#include "SDL_audio.h"
#include "../SDL_audio_c.h"
#include "SDL_dingooaudio.h"
#include "dingoo_sound.h"


/* Audio driver functions */
static int DINGOO_OpenAudio(_THIS, SDL_AudioSpec *spec);
static void DINGOO_WaitAudio(_THIS);
static void DINGOO_PlayAudio(_THIS);
static Uint8 *DINGOO_GetAudioBuf(_THIS);
static void DINGOO_CloseAudio(_THIS);
static void DINGOO_LockAudio(_THIS);
static void DINGOO_UnlockAudio(_THIS);

static SDL_AudioDevice *sdl_dingoo_audiodevice; 

/* Audio driver bootstrap functions */

static int Audio_Available(void)
{
	return(1);
}

static void Audio_DeleteDevice(SDL_AudioDevice *device)
{
	SDL_free(device->hidden);
	SDL_free(device);
}

static SDL_AudioDevice *Audio_CreateDevice(int devindex)
{
	SDL_AudioDevice *this;

	/* Initialize all variables that we clean on shutdown */
	this = (SDL_AudioDevice *)SDL_malloc(sizeof(SDL_AudioDevice));
	if ( this ) {
		SDL_memset(this, 0, (sizeof *this));
		this->hidden = (struct SDL_PrivateAudioData *)
				SDL_malloc((sizeof *this->hidden));
	}
	if ( (this == NULL) || (this->hidden == NULL) ) {
		SDL_OutOfMemory();
		if ( this ) {
			SDL_free(this);
		}
		return(0);
	}
	SDL_memset(this->hidden, 0, (sizeof *this->hidden));

	/* Set the function pointers */
	this->OpenAudio = DINGOO_OpenAudio;
	this->WaitAudio = DINGOO_WaitAudio;
	this->PlayAudio = DINGOO_PlayAudio;
	this->GetAudioBuf = DINGOO_GetAudioBuf;	
	this->CloseAudio = DINGOO_CloseAudio;
	this->LockAudio   = DINGOO_LockAudio;
    this->UnlockAudio = DINGOO_UnlockAudio;

	this->free = Audio_DeleteDevice;

	return this;
}

AudioBootStrap DINGOO_bootstrap = {
	"dingoo", "Dingoo WaveOut",
	Audio_Available, Audio_CreateDevice
};

/* The application may lock the audio several times. The callback does not have to: FillSound() did it. */
static void DINGOO_LockAudio(_THIS)
{
	Uint8 tempError;
	if ( audio_sem == NULL || dingooSoundInCallback() )
		return;
	if ( lock_count == 0 )
		OSSemPend(audio_sem, 0, &tempError);
	lock_count++;
}

static void DINGOO_UnlockAudio(_THIS)
{
	if ( audio_sem == NULL || dingooSoundInCallback() || lock_count == 0 )
		return;
	if ( --lock_count == 0 )
		OSSemPost(audio_sem);
}

/* Ask the application for its sound */
static void CallBack(_THIS, Uint8 *stream, int len)
{
	Uint8 tempError;

	OSSemPend(audio_sem, 0, &tempError);
	(*this->spec.callback)(this->spec.userdata, stream, len);
	OSSemPost(audio_sem);
}

/* The Dingoo callback for handling the audio buffer */
static void FillSound(void *stream, uint32_t len)
{
	SDL_AudioDevice *this = (SDL_AudioDevice *)sdl_dingoo_audiodevice;
	SDL_AudioCVT *convert = &this->convert;
	Uint8 *buf = convert->buf;
	uint32_t size;
	/* Only do something if audio is enabled */
	int silent = ! this->enabled || this->paused;

	if ( silent || ! convert->needed ) {
		/* Silence the buffer, since it's ours */
		SDL_memset(stream, this->spec.silence, len);
		if ( ! silent )
			CallBack(this, (Uint8 *)stream, len);
		return;
	}

	/* Convert the sound at its place if there is enough room */
	if ( (uint32_t)(convert->len * convert->len_mult) <= len )
		convert->buf = (Uint8 *)stream;
	SDL_memset(convert->buf, (convert->src_format == AUDIO_U8) ? 0x80 : 0,
		convert->len);
	CallBack(this, convert->buf, convert->len);
	SDL_ConvertAudio(convert);
	size = convert->len_cvt;
	if ( convert->buf != stream )
		SDL_memcpy(stream, convert->buf, size);
	if ( size < len )
		SDL_memset((Uint8 *)stream + size, this->spec.silence, len - size);
	convert->buf = buf;
}

/* Dummy functions -- we don't use thread-based audio */
void DINGOO_WaitAudio(_THIS)
{
	return;
}
void DINGOO_PlayAudio(_THIS)
{
	return;
}
Uint8 *DINGOO_GetAudioBuf(_THIS)
{
	return(NULL);
}

void DINGOO_CloseAudio(_THIS)
{
	Uint8 tempError;
	if ( lock_count > 0 ) {
		/* Otherwise the Update task, which may be waiting for the lock, would never end */
		lock_count = 0;
		OSSemPost(audio_sem);
	}
	dingooSoundClose();
	audio_sem = OSSemDel(audio_sem, OS_DEL_ALWAYS, &tempError);
}

int DINGOO_OpenAudio(_THIS, SDL_AudioSpec *spec)
{
	int valid_datatype = 0;
	waveout_args waveformat;
	memset(&waveformat, 0, sizeof(waveformat));
	Uint16 test_format = SDL_FirstAudioFormat(spec->format);

	while ((!valid_datatype) && (test_format)) {
        valid_datatype = 1;
        spec->format = test_format;
        switch (test_format) {

            //case AUDIO_U8:
            //    waveformat.format = 8;
            //    break;

            case AUDIO_S16LSB:
                waveformat.format = 16;
                break;

            default:
                valid_datatype = 0;
                test_format = SDL_NextAudioFormat();
                break;
        }
    }

	if (!valid_datatype) { /* shouldn't happen, but just in case... */
        SDL_SetError("Unsupported audio format");
        return (-1);
    }

	if (spec->channels > 2)
        spec->channels = 2;  /* no more than stereo on the Dingoo. */

	/* The firmware plays any other rate at 8000 Hz, without an error. SDL converts the sound of the application when the
	   rate is twice or half the one it asked for, or tells it the rate if it asks to know. */
	spec->freq = waveout_nearest_rate(spec->freq);
	waveformat.sample_rate = spec->freq;
	waveformat.channel = spec->channels;
	waveformat.volume = 30;

	/* The callback is called every 10 ms: two of the three buffers must last at least as long */
	while (spec->samples * 200 < spec->freq)
		spec->samples *= 2;

	/* Update the fragment size as size in bytes */
	SDL_CalculateAudioSpec(spec);

	audio_sem = OSSemCreate(1);
	if (audio_sem == NULL)
	{
		SDL_SetError("Unable to start Dingoo Sound (audio_sem == NULL)");
		return(-1);
	}

	if (dingooSoundInit(waveformat, spec->size, FillSound) < 0)
	{
		SDL_SetError("Unable to start Dingoo Sound (init failed)");
		Uint8 tempError;
		audio_sem = OSSemDel(audio_sem, OS_DEL_ALWAYS, &tempError);
		return(-1);
	}
	sdl_dingoo_audiodevice = this;

	dingooSoundPause(false);

	/* Ready to go! */
	return(1);
}
