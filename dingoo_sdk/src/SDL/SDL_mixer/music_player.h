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

/* What mixer.c and music.c know about a kind of music */

#ifndef _MUSIC_PLAYER_H_
#define _MUSIC_PLAYER_H_

typedef struct _Mix_MusicPlayer {
	const char *name;	/* given by Mix_GetMusicDecoder() */
	Mix_MusicType type;
	int in_memory;		/* the file is not needed any more once loaded */

	/* Take the settings of the mixer: 0, or -1 if there was an error */
	int (*open)(SDL_AudioSpec *mixer);
	void (*close)(void);	/* may be NULL */

	/* Load a song, and give NULL if there was an error.  The file is not
	   closed with it. */
	void *(*load)(SDL_RWops *rw);
	void (*free)(void *song);

	/* The audio task calls these ones too */
	void (*start)(void *song);
	void (*stop)(void *song);
	int (*active)(void *song);	/* not zero until the end of the song */
	int (*play)(void *song, Uint8 *stream, int len); /* what is not filled */
	void (*volume)(void *song, int volume);	/* of a song that has started */
	void (*seek)(void *song, double time);	/* may be NULL */

	/* Load a file as a sound of Mix_LoadWAV(), may be NULL */
	SDL_AudioSpec *(*load_chunk)(SDL_RWops *src, int freesrc,
		SDL_AudioSpec *spec, Uint8 **audio_buf, Uint32 *audio_len);
} Mix_MusicPlayer;

/* Each of these may give NULL: see MIX_WITHOUT_MOD in SDL_mixer.h */
extern const Mix_MusicPlayer *_Mix_WAVPlayer(void);
extern const Mix_MusicPlayer *_Mix_MODPlayer(void);
extern const Mix_MusicPlayer *_Mix_OGGPlayer(void);

#endif /* _MUSIC_PLAYER_H_ */
