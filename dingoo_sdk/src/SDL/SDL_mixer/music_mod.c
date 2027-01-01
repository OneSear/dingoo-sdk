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

/* $Id: music_mod.c 4211 2008-12-08 00:27:32Z slouken $ */

#ifdef MOD_MUSIC

/* This file supports MOD tracker music streams */

#include "SDL_mixer.h"
#include "music_player.h"

#define MIKMOD_WITHOUT_HQMIXER	/* never used here */
#include "mikmod.h"

/* MikMod takes about 39 KB as soon as it is initialized, and most of the
   programs do not play any MOD: this only happens with their first song */
static int mikmod_started = 0;
static int mikmod_ready = 0;	/* The audio is open: MikMod has its settings */

static int MOD_start(void)
{
	if ( !mikmod_ready ) {
		Mix_SetError("Audio device hasn't been opened");
		return -1;
	}
	if ( !mikmod_started ) {
		/* All the voices are allocated here: a change of their number
		   while loading a song would cut the one being played */
		if ( MikMod_Init(NULL) || MikMod_SetNumVoices(64, 0) ) {
			Mix_SetError("%s", MikMod_strerror(MikMod_errno));
			return -1;
		}
		mikmod_started = 1;
	}
	return 0;
}

/* Initialize the MOD player, with the given mixer settings
   This function returns 0, or -1 if there was an error.
 */
static int MOD_init(SDL_AudioSpec *mixerfmt)
{
	CHAR *list;

	/* Set the MikMod music format: the console always plays 16 signed bits
	   (lsb), one or two channels, like MikMod */
	if ( mixerfmt->format != AUDIO_S16SYS || mixerfmt->channels > 2 ) {
		Mix_SetError("Unknown hardware audio format");
		return -1;
	}
	md_mode = DMODE_16BITS;
	if ( mixerfmt->channels > 1 ) {
		md_mode |= DMODE_STEREO;
	}
	md_mixfreq = mixerfmt->freq;
	md_device  = 0;
	md_volume  = 96;
	md_musicvolume = 128;
	md_sndfxvolume = 128;
	md_pansep  = 128;
	md_reverb  = 0;
	md_mode    |= DMODE_INTERP|DMODE_SOFT_MUSIC|DMODE_SURROUND;

	list = MikMod_InfoDriver();
	if ( list )
	  free(list);
	else
	  MikMod_RegisterDriver(&drv_nos);

	list = MikMod_InfoLoader();
	if ( list )
	  free(list);
	else
	  MikMod_RegisterAllLoaders();

	mikmod_ready = 1;
	return 0;
}

/* Uninitialize the music players */
static void MOD_exit(void)
{
	mikmod_ready = 0;
	if ( mikmod_started ) {
		MikMod_Exit();
		mikmod_started = 0;
	}
}

/* Set the volume for a MOD stream */
static void MOD_setvolume(void *music, int volume)
{
	Player_SetVolume((SWORD)volume);
}

typedef struct
{
	MREADER mr;
	long offset;
	int eof;	/* as feof(): a read went past the end of the file */
	SDL_RWops *rw;
} LMM_MREADER;

static BOOL LMM_Seek(struct MREADER *mr,long to,int dir)
{
	LMM_MREADER* lmmmr = (LMM_MREADER*)mr;
	if ( dir == SEEK_SET ) {
		to += lmmmr->offset;
	}
	lmmmr->eof = 0;
	return (SDL_RWseek(lmmmr->rw, to, dir) < lmmmr->offset);
}
static long LMM_Tell(struct MREADER *mr)
{
	LMM_MREADER* lmmmr = (LMM_MREADER*)mr;
	return SDL_RWtell(lmmmr->rw) - lmmmr->offset;
}
static BOOL LMM_Read(struct MREADER *mr,void *buf,size_t sz)
{
	LMM_MREADER* lmmmr = (LMM_MREADER*)mr;
	if ( sz && !SDL_RWread(lmmmr->rw, buf, sz, 1) ) {
		lmmmr->eof = 1;
		return 0;
	}
	return 1;
}
static int LMM_Get(struct MREADER *mr)
{
	unsigned char c;
	LMM_MREADER* lmmmr = (LMM_MREADER*)mr;
	if ( SDL_RWread(lmmmr->rw, &c, 1, 1) ) {
		return c;
	}
	lmmmr->eof = 1;
	return EOF;
}
static BOOL LMM_Eof(struct MREADER *mr)
{
	return ((LMM_MREADER*)mr)->eof;
}
static MODULE *MikMod_LoadSongRW(SDL_RWops *rw, int maxchan)
{
	LMM_MREADER lmmmr = {
		{ LMM_Seek, LMM_Tell, LMM_Read, LMM_Get, LMM_Eof },
		0,
		0,
		0
	};
	lmmmr.offset = SDL_RWtell(rw);
        lmmmr.rw = rw;
	return Player_LoadGeneric((MREADER*)&lmmmr, maxchan, 0);
}

/* Load a MOD stream from an SDL_RWops object */
static void *MOD_new_RW(SDL_RWops *rw)
{
	MODULE *module;

	if ( MOD_start() < 0 ) {
		return NULL;
	}

	module = MikMod_LoadSongRW(rw,0);
	if (!module) {
		Mix_SetError("%s", MikMod_strerror(MikMod_errno));
		return NULL;
	}

	/* Stop implicit looping, fade out and other flags. */
	module->extspd  = 1;
	module->panflag = 1;
	module->wrap    = 0;
	module->loop    = 0;
	return module;
}

/* Start playback of a given MOD stream */
static void MOD_play(void *music)
{
	/* The song may be older than the last call to Mix_OpenAudio() */
	if ( MOD_start() == 0 ) {
		Player_Start((MODULE *)music);
	}
}

/* Return non-zero if a stream is currently playing */
static int MOD_playing(void *music)
{
	return Player_Active();
}

/* Play some of a stream previously started with MOD_play() */
static int MOD_playAudio(void *music, Uint8 *stream, int len)
{
	VC_WriteBytes((SBYTE *)stream, len);
	return 0;
}

/* Stop playback of a stream previously started with MOD_play() */
static void MOD_stop(void *music)
{
	Player_Stop();
}

/* Close the given MOD stream */
static void MOD_delete(void *music)
{
	Player_Free((MODULE *)music);
}

/* Jump (seek) to a given position (time is in seconds) */
static void MOD_jump_to_time(void *music, double time)
{
	Player_SetPosition((UWORD)time);
}

const Mix_MusicPlayer *_Mix_MODPlayer(void)
{
	static const Mix_MusicPlayer player = {
		"MIKMOD", MUS_MOD, 1,
		MOD_init, MOD_exit,
		MOD_new_RW, MOD_delete,
		MOD_play, MOD_stop, MOD_playing,
		MOD_playAudio, MOD_setvolume, MOD_jump_to_time,
		NULL
	};
	return(&player);
}

#endif /* MOD_MUSIC */
