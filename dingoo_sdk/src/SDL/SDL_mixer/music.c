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

/* $Id: music.c 5247 2009-11-14 20:44:30Z slouken $ */

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "SDL_audio.h"
#include "SDL_timer.h"

#include "SDL_mixer.h"

#include "music_player.h"

int volatile music_active = 1;
static int music_loops = 0;
static Mix_Music * volatile music_playing = NULL;
static int music_volume = MIX_MAX_VOLUME;

struct _Mix_Music {
	const Mix_MusicPlayer *player;
	void *song;
	SDL_RWops *src;		/* closed with the music, or NULL if it isn't ours */
	Mix_Fading fading;
	int fade_step;
	int fade_steps;
};

/* Used to calculate fading steps */
static int ms_per_step;

/* The kinds of music that this program can play: some of them give NULL if it
   does without them */
static const Mix_MusicPlayer *(*const players[])(void) = {
	_Mix_WAVPlayer, _Mix_MODPlayer, _Mix_OGGPlayer
};
#define NUM_PLAYERS ((int)(sizeof(players)/sizeof(players[0])))

/* rcg06042009 report available decoders at runtime. */
static const char **music_decoders = NULL;
static int num_decoders = 0;

int Mix_GetNumMusicDecoders(void)
{
	return(num_decoders);
}

const char *Mix_GetMusicDecoder(int index)
{
	if ((index < 0) || (index >= num_decoders)) {
		return NULL;
	}
	return(music_decoders[index]);
}

static void add_music_decoder(const char *decoder)
{
	void *ptr = realloc(music_decoders, (num_decoders + 1) * sizeof (const char **));
	if (ptr == NULL) {
		return;  /* oh well, go on without it. */
	}
	music_decoders = (const char **) ptr;
	music_decoders[num_decoders++] = decoder;
}

/* Local low-level functions prototypes */
static int  music_internal_play(Mix_Music *music, double position);
static int  music_internal_position(double position);
static int  music_internal_playing();
static void music_internal_halt(void);


/* Support for hooking when the music has finished */
static void (*music_finished_hook)(void) = NULL;

void Mix_HookMusicFinished(void (*music_finished)(void))
{
	SDL_LockAudio();
	music_finished_hook = music_finished;
	SDL_UnlockAudio();
}


/* The music is over: start it again if it has to loop, halt it otherwise. */
/* Returns 0 if there is nothing left to play: the finished hook may have */
/* started another music. */
static int music_loop_or_halt(void)
{
	/* Restart music if it has to loop at a high level */
	if (music_loops && --music_loops)
	{
		Mix_Fading current_fade = music_playing->fading;
		music_internal_play(music_playing, 0.0);
		music_playing->fading = current_fade;
		return 1;
	}
	music_internal_halt();
	if (music_finished_hook)
		music_finished_hook();
	return (music_playing != NULL);
}

/* Mixing function */
void music_mixer(void *udata, Uint8 *stream, int len)
{
	int just_started = 0;	/* and nothing came out of it yet */
	int nothing = 0;	/* came out of it: it is over, or can't be read */

	/* What follows a music that ends here, its next loop or the one that
	   the finished hook starts, begins at once in the rest of the buffer */
	while ( len > 0 && music_playing && music_active ) {
		int left;

		/* Before the fading: a new start gives the music its full volume */
		if ( nothing || !music_internal_playing() ) {
			int failed = just_started;
			if ( failed )
				music_loops = 0; /* it would fail again */
			if ( !music_loop_or_halt() || failed )
				return;
			just_started = 1;
		}

		/* Handle fading */
		if ( music_playing->fading != MIX_NO_FADING ) {
			if ( music_playing->fade_step++ < music_playing->fade_steps ) {
				int volume;
				int fade_step = music_playing->fade_step;
				int fade_steps = music_playing->fade_steps;

				if ( music_playing->fading == MIX_FADING_OUT ) {
					volume = (music_volume * (fade_steps-fade_step)) / fade_steps;
				} else { /* Fading in */
					volume = (music_volume * fade_step) / fade_steps;
				}
				music_playing->player->volume(music_playing->song, volume);
			} else {
				if ( music_playing->fading == MIX_FADING_OUT ) {
					music_internal_halt();
					if ( music_finished_hook ) {
						music_finished_hook();
					}
					return;
				}
				music_playing->fading = MIX_NO_FADING;
			}
		}

		left = music_playing->player->play(music_playing->song, stream, len);
		nothing = (left == len);
		if ( !nothing ) {
			just_started = 0;
		}
		stream += len - left;
		len = left;
	}
}

/* Initialize the music players with a certain desired audio format */
int open_music(SDL_AudioSpec *mixer)
{
	int i;

	for ( i=0; i<NUM_PLAYERS; ++i ) {
		const Mix_MusicPlayer *player = players[i]();
		if ( player && player->open(mixer) == 0 ) {
			add_music_decoder(player->name);
		}
	}

	music_playing = NULL;
	Mix_VolumeMusic(SDL_MIX_MAXVOLUME);

	/* Calculate the number of ms for each callback */
	ms_per_step = mixer->samples * 1000 / mixer->freq;

	return(0);
}

/* Portable case-insensitive string compare function */
int MIX_string_equals(const char *str1, const char *str2)
{
	while ( *str1 && *str2 ) {
		if ( toupper((unsigned char)*str1) !=
		     toupper((unsigned char)*str2) )
			break;
		++str1;
		++str2;
	}
	return (!*str1 && !*str2);
}

/* What the first 12 bytes of a file say it is.  There is no way to check
   that a file is really a MOD: the ones that are left are given to MikMod,
   which does it by itself.
 */
static Mix_MusicType detect_music_type(const Uint8 *magic)
{
	/* The first bytes of a MOD are its name: check both parts */
	if ( (memcmp(magic, "RIFF", 4) == 0 && memcmp(magic+8, "WAVE", 4) == 0) ||
	     (memcmp(magic, "FORM", 4) == 0 && memcmp(magic+8, "AIFF", 4) == 0) ) {
		return(MUS_WAV);
	}
	if ( memcmp(magic, "OggS", 4) == 0 ) {
		return(MUS_OGG);
	}
	if ( memcmp(magic, "fLaC", 4) == 0 ) {
		return(MUS_FLAC);
	}
	if ( memcmp(magic, "MThd", 4) == 0 ||
	     (memcmp(magic, "RIFF", 4) == 0 && memcmp(magic+8, "RMID", 4) == 0) ) {
		return(MUS_MID);
	}
	if ( (magic[0] == 0xFF && (magic[1] & 0xF0) == 0xF0) ||
	     memcmp(magic, "ID3", 3) == 0 ) {
		return(MUS_MP3);
	}
	return(MUS_MOD);
}

/* Load a music file */
Mix_Music *Mix_LoadMUS(const char *file)
{
	SDL_RWops *rw = SDL_RWFromFile(file, "rb");

	if ( rw == NULL ) {
		Mix_SetError("Couldn't open '%s'", file);
		return(NULL);
	}
	return(Mix_LoadMUSType_RW(rw, MUS_NONE, 1));
}

Mix_Music *Mix_LoadMUS_RW(SDL_RWops *rw)
{
	return(Mix_LoadMUSType_RW(rw, MUS_NONE, 0));
}

/* Load a music from an SDL_RWops, which is closed with the music, or right
   now if it can't be loaded, when 'freesrc' is not zero.
 */
Mix_Music *Mix_LoadMUSType_RW(SDL_RWops *rw, Mix_MusicType type, int freesrc)
{
	const Mix_MusicPlayer *player = NULL;
	Mix_Music *music;
	int i;

	if ( rw == NULL ) {
		Mix_SetError("RWops pointer is NULL");
		return(NULL);
	}

	/* Figure out what kind of file this is */
	if ( type == MUS_NONE ) {
		Uint8 magic[12];
		int start = SDL_RWtell(rw);

		if ( SDL_RWread(rw, magic, 1, sizeof(magic)) != sizeof(magic) ) {
			Mix_SetError("Couldn't read from RWops");
			if ( freesrc ) {
				SDL_RWclose(rw);
			}
			return(NULL);
		}
		SDL_RWseek(rw, start, RW_SEEK_SET);
		type = detect_music_type(magic);
	}

	/* Allocate memory for the music structure */
	music = (Mix_Music *)calloc(1, sizeof(Mix_Music));
	if ( music == NULL ) {
		Mix_SetError("Out of memory");
		if ( freesrc ) {
			SDL_RWclose(rw);
		}
		return(NULL);
	}
	if ( freesrc ) {
		music->src = rw;
	}

	for ( i=0; i<NUM_PLAYERS; ++i ) {
		player = players[i]();
		if ( player && player->type == type ) {
			break;
		}
	}
	if ( i < NUM_PLAYERS ) {
		music->player = player;
		music->song = player->load(rw);
	} else {
		Mix_SetError("Unrecognized music format");
	}
	if ( music->src && (! music->song || player->in_memory) ) {
		SDL_RWclose(music->src);
		music->src = NULL;
	}
	if ( ! music->song ) {
		free(music);
		music = NULL;
	}
	return(music);
}

/* Free a music chunk previously loaded */
void Mix_FreeMusic(Mix_Music *music)
{
	if ( music ) {
		/* Stop the music if it's currently playing */
		SDL_LockAudio();
		if ( music == music_playing ) {
			/* Wait for any fade out to finish (it never does when paused) */
			while ( music_active && music->fading == MIX_FADING_OUT ) {
				SDL_UnlockAudio();
				SDL_Delay(100);
				SDL_LockAudio();
			}
			if ( music == music_playing ) {
				music_internal_halt();
			}
		}
		SDL_UnlockAudio();
		music->player->free(music->song);
		if ( music->src ) {
			SDL_RWclose(music->src);
		}
		free(music);
	}
}

/* Find out the music format of a mixer music, or the currently playing
   music, if 'music' is NULL.
*/
Mix_MusicType Mix_GetMusicType(const Mix_Music *music)
{
	Mix_MusicType type = MUS_NONE;

	if ( music ) {
		type = music->player->type;
	} else {
		SDL_LockAudio();
		if ( music_playing ) {
			type = music_playing->player->type;
		}
		SDL_UnlockAudio();
	}
	return(type);
}

/* Play a music chunk.  Returns 0, or -1 if there was an error.
 */
static int music_internal_play(Mix_Music *music, double position)
{
	/* Note the music we're playing */
	if ( music_playing ) {
		music_internal_halt();
	}
	music_playing = music;

	/* Set up for playback, and set the initial volume */
	music->player->start(music->song);
	music->player->volume(music->song,
		(music->fading == MIX_FADING_IN) ? 0 : music_volume);

	/* Set the playback position, note any errors if an offset is used */
	if ( music_internal_position(position) < 0 && position > 0.0 ) {
		Mix_SetError("Position not implemented for music type");
		/* we're not playing any music anymore */
		music_internal_halt();
		return(-1);
	}
	return(0);
}
int Mix_FadeInMusicPos(Mix_Music *music, int loops, int ms, double position)
{
	int retval;

	if ( ms_per_step == 0 ) {
		Mix_SetError("Audio device hasn't been opened");
		return(-1);
	}

	/* Don't play null pointers :-) */
	if ( music == NULL ) {
		Mix_SetError("music parameter was NULL");
		return(-1);
	}

	/* If the current music is fading out, wait for the fade to complete */
	SDL_LockAudio();
	while ( music_active && music_playing && (music_playing->fading == MIX_FADING_OUT) ) {
		SDL_UnlockAudio();
		SDL_Delay(100);
		SDL_LockAudio();
	}

	/* Halted before the setup: it may be the same music, which would lose its fading */
	if ( music_playing ) {
		music_internal_halt();
	}

	/* Setup the data */
	if ( ms > 0 ) {
		music->fading = MIX_FADING_IN;
	} else {
		music->fading = MIX_NO_FADING;
	}
	music->fade_step = 0;
	music->fade_steps = (ms + ms_per_step - 1)/ms_per_step;

	/* Play the puppy */
	music_active = 1;
	music_loops = loops;
	retval = music_internal_play(music, position);
	SDL_UnlockAudio();

	return(retval);
}
int Mix_FadeInMusic(Mix_Music *music, int loops, int ms)
{
	return Mix_FadeInMusicPos(music, loops, ms, 0.0);
}
int Mix_PlayMusic(Mix_Music *music, int loops)
{
	return Mix_FadeInMusicPos(music, loops, 0, 0.0);
}

/* Set the playing music position */
static int music_internal_position(double position)
{
	if ( ! music_playing->player->seek ) {
		/* TODO: Implement this for other music backends */
		return(-1);
	}
	music_playing->player->seek(music_playing->song, (position > 0.0) ? position : 0.0);
	return(0);
}
int Mix_SetMusicPosition(double position)
{
	int retval;

	SDL_LockAudio();
	if ( music_playing ) {
		retval = music_internal_position(position);
		if ( retval < 0 ) {
			Mix_SetError("Position not implemented for music type");
		}
	} else {
		Mix_SetError("Music isn't playing");
		retval = -1;
	}
	SDL_UnlockAudio();

	return(retval);
}

/* Set the music volume */
int Mix_VolumeMusic(int volume)
{
	int prev_volume;

	prev_volume = music_volume;
	if ( volume < 0 ) {
		return prev_volume;
	}
	if ( volume > SDL_MIX_MAXVOLUME ) {
		volume = SDL_MIX_MAXVOLUME;
	}
	music_volume = volume;
	SDL_LockAudio();
	if ( music_playing ) {
		music_playing->player->volume(music_playing->song, music_volume);
	}
	SDL_UnlockAudio();
	return(prev_volume);
}

/* Halt playing of music */
static void music_internal_halt(void)
{
	music_playing->player->stop(music_playing->song);
	music_playing->fading = MIX_NO_FADING;
	music_playing = NULL;
}
int Mix_HaltMusic(void)
{
	SDL_LockAudio();
	if ( music_playing ) {
		music_internal_halt();
	}
	SDL_UnlockAudio();

	return(0);
}

/* Progressively stop the music */
int Mix_FadeOutMusic(int ms)
{
	int retval = 0;

	if (ms <= 0) {  /* just halt immediately. */
		Mix_HaltMusic();
		return 1;
	}

	SDL_LockAudio();
	if ( music_playing) {
                int fade_steps = (ms + ms_per_step - 1)/ms_per_step;
                if ( music_playing->fading == MIX_NO_FADING ) {
	        	music_playing->fade_step = 0;
                } else {
                        int step;
                        int old_fade_steps = music_playing->fade_steps;
                        if ( music_playing->fading == MIX_FADING_OUT ) {
                                step = music_playing->fade_step;
                        } else {
                                step = old_fade_steps
                                        - music_playing->fade_step + 1;
                        }
                        music_playing->fade_step = (step * fade_steps)
                                / old_fade_steps;
                }
		music_playing->fading = MIX_FADING_OUT;
		music_playing->fade_steps = fade_steps;
		retval = 1;
	}
	SDL_UnlockAudio();

	return(retval);
}

Mix_Fading Mix_FadingMusic(void)
{
	Mix_Fading fading = MIX_NO_FADING;

	SDL_LockAudio();
	if ( music_playing ) {
		fading = music_playing->fading;
	}
	SDL_UnlockAudio();

	return(fading);
}

/* Pause/Resume the music stream */
void Mix_PauseMusic(void)
{
	music_active = 0;
}

void Mix_ResumeMusic(void)
{
	music_active = 1;
}

void Mix_RewindMusic(void)
{
	Mix_SetMusicPosition(0.0);
}

int Mix_PausedMusic(void)
{
	return (music_active == 0);
}

/* Check the status of the music */
static int music_internal_playing()
{
	return(music_playing->player->active(music_playing->song));
}
int Mix_PlayingMusic(void)
{
	int playing = 0;

	SDL_LockAudio();
	if ( music_playing ) {
		/* A music that is about to start again is not over */
		playing = music_internal_playing() ||
			  (music_loops != 0 && music_loops != 1);
	}
	SDL_UnlockAudio();

	return(playing);
}

/* Set the external music playback command: there is no other program here */
int Mix_SetMusicCMD(const char *command)
{
	Mix_HaltMusic();
	if ( command ) {
		Mix_SetError("External music players are not supported");
		return(-1);
	}
	return(0);
}

int Mix_SetSynchroValue(int i)
{
	/* Not supported by any players at this time */
	return(-1);
}

int Mix_GetSynchroValue(void)
{
	/* Not supported by any players at this time */
	return(-1);
}


/* Uninitialize the music players */
void close_music(void)
{
	int i;

	Mix_HaltMusic();
	for ( i=0; i<NUM_PLAYERS; ++i ) {
		const Mix_MusicPlayer *player = players[i]();
		if ( player && player->close ) {
			player->close();
		}
	}

	/* rcg06042009 report available decoders at runtime. */
	free(music_decoders);
	music_decoders = NULL;
	num_decoders = 0;

	ms_per_step = 0;
}
