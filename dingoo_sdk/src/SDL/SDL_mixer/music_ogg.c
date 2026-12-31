/*
    SDL_mixer:  An audio mixer library based on the SDL library
    Copyright (C) 1997-2009 Sam Lantinga

    This library is free software; you can redistribute it and/or
    modify it under the terms of the GNU Library General Public
    License as published by the Free Software Foundation; either
    version 2 of the License, or (at your option) any later version.

    This library is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
    Library General Public License for more details.

    You should have received a copy of the GNU Library General Public
    License along with this library; if not, write to the Free
    Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

    Sam Lantinga
    slouken@libsdl.org
*/

/* $Id: music_ogg.c 5211 2009-11-08 16:35:36Z slouken $ */

#ifdef OGG_MUSIC

/* This file supports Ogg Vorbis music streams */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "SDL_mixer.h"
#include "dynamic_ogg.h"
#include "music_ogg.h"

/* This is the format of the audio mixer data */
static SDL_AudioSpec mixer;

/* Initialize the Ogg Vorbis player, with the given mixer settings
   This function returns 0, or -1 if there was an error.
 */
int OGG_init(SDL_AudioSpec *mixerfmt)
{
	mixer = *mixerfmt;
	return(0);
}

/* Set the volume for an OGG stream */
void OGG_setvolume(OGG_music *music, int volume)
{
	music->volume = volume;
}

static size_t sdl_read_func(void *ptr, size_t size, size_t nmemb, void *datasource)
{
    return SDL_RWread((SDL_RWops*)datasource, ptr, size, nmemb);
}

static int sdl_seek_func(void *datasource, ogg_int64_t offset, int whence)
{
    return SDL_RWseek((SDL_RWops*)datasource, (int)offset, whence);
}

static long sdl_tell_func(void *datasource)
{
    return SDL_RWtell((SDL_RWops*)datasource);
}

/* Load an OGG stream from an SDL_RWops object */
OGG_music *OGG_new_RW(SDL_RWops *rw)
{
	OGG_music *music;
	ov_callbacks callbacks;

	callbacks.read_func = sdl_read_func;
	callbacks.seek_func = sdl_seek_func;
	callbacks.close_func = NULL;
	callbacks.tell_func = sdl_tell_func;

	music = (OGG_music *)malloc(sizeof *music);
	if ( music ) {
		/* Initialize the music structure */
		memset(music, 0, (sizeof *music));
		OGG_stop(music);
		OGG_setvolume(music, MIX_MAX_VOLUME);
		music->section = -1;

		if ( !Mix_Init(MIX_INIT_OGG) ) {
			free(music);
			return(NULL);
		}
		if ( vorbis.ov_open_callbacks(rw, &music->vf, NULL, 0, callbacks) < 0 ) {
			free(music);
			SDL_SetError("Not an Ogg Vorbis audio stream");
			return(NULL);
		}
	} else {
		SDL_OutOfMemory();
	}
	return(music);
}

/* Start playback of a given OGG stream */
void OGG_play(OGG_music *music)
{
	music->playing = 1;
}

/* Return non-zero if a stream is currently playing */
int OGG_playing(OGG_music *music)
{
	return(music->playing);
}

/* The most data that is decoded at once, in bytes */
#define OGG_BLOCK	4096

static int OGG_setbuffer(OGG_music *music, Uint8 *old, int size)
{
	Uint8 *buf = (Uint8 *)realloc(old, size);

	music->cvt.buf = buf ? buf : old;
	if ( ! buf ) {
		SDL_SetError("Out of memory");
		music->playing = 0;
	}
	return(buf != NULL);
}

/* Read some Ogg stream data and convert it for output.  It is decoded where it
   is converted: this runs in the audio task, which has little stack. */
static void OGG_getsome(OGG_music *music)
{
	int section;
	int len;
	SDL_AudioCVT *cvt = &music->cvt;

	if ( ! cvt->buf && ! OGG_setbuffer(music, NULL, OGG_BLOCK) ) {
		return;
	}
#ifdef OGG_USE_TREMOR
	len = vorbis.ov_read(&music->vf, (char *)cvt->buf, OGG_BLOCK, &section);
#else
	len = vorbis.ov_read(&music->vf, (char *)cvt->buf, OGG_BLOCK, 0, 2, 1, &section);
#endif
	if ( len <= 0 ) {
		/* A damaged part is skipped; any other error would last for ever */
		if ( len != OV_HOLE ) {
			music->playing = 0;
		}
		return;
	}
	if ( section != music->section ) {
		Uint8 *buf = cvt->buf;	/* SDL_BuildAudioCVT() forgets it */
		vorbis_info *vi;

		vi = vorbis.ov_info(&music->vf, -1);
		SDL_BuildAudioCVT(cvt, AUDIO_S16, vi->channels, vi->rate,
		                       mixer.format,mixer.channels,mixer.freq);
		if ( ! OGG_setbuffer(music, buf, OGG_BLOCK*cvt->len_mult) ) {
			music->section = -1;
			return;
		}
		music->section = section;
	}
	if ( cvt->needed ) {
		cvt->len = len;
		SDL_ConvertAudio(cvt);
	} else {
		cvt->len_cvt = len;
	}
	music->len_available = cvt->len_cvt;
	music->snd_available = cvt->buf;
}

/* Play some of a stream previously started with OGG_play() */
int OGG_playAudio(OGG_music *music, Uint8 *snd, int len)
{
	int mixable;

	while ( (len > 0) && music->playing ) {
		if ( ! music->len_available ) {
			OGG_getsome(music);
		}
		mixable = len;
		if ( mixable > music->len_available ) {
			mixable = music->len_available;
		}
		if ( music->volume == MIX_MAX_VOLUME ) {
			memcpy(snd, music->snd_available, mixable);
		} else {
			SDL_MixAudio(snd, music->snd_available, mixable,
			                              music->volume);
		}
		music->len_available -= mixable;
		music->snd_available += mixable;
		len -= mixable;
		snd += mixable;
	}
	
	return len;
}

/* Stop playback of a stream previously started with OGG_play() */
void OGG_stop(OGG_music *music)
{
	music->playing = 0;
}

/* Close the given OGG stream */
void OGG_delete(OGG_music *music)
{
	if ( music ) {
		if ( music->cvt.buf ) {
			free(music->cvt.buf);
		}
		vorbis.ov_clear(&music->vf);
		free(music);
	}
}

/* Jump (seek) to a given position (time is in seconds) */
void OGG_jump_to_time(OGG_music *music, double time)
{
#ifdef OGG_USE_TREMOR
       vorbis.ov_time_seek( &music->vf, (ogg_int64_t)(time * 1000.0) );
#else
       vorbis.ov_time_seek( &music->vf, time );
#endif
       music->len_available = 0;	/* decoded before the jump */
}

#endif /* OGG_MUSIC */
