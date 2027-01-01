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

/* $Id: wavestream.c 5214 2009-11-08 17:11:09Z slouken $ */

/* This file supports streaming WAV files, without volume adjustment */

#include <stdlib.h>
#include <string.h>

#include "SDL_audio.h"
#include "SDL_mutex.h"
#include "SDL_rwops.h"
#include "SDL_endian.h"

#include "SDL_mixer.h"
#include "music_player.h"

#include <sml/adpcm.h>

/*
    Taken with permission from SDL_wave.h, part of the SDL library,
    available at: http://www.libsdl.org/
    and placed under the same license as this mixer library.
*/

/* WAVE files are little-endian */

/*******************************************/
/* Define values for Microsoft WAVE format */
/*******************************************/
#define RIFF		0x46464952		/* "RIFF" */
#define WAVE		0x45564157		/* "WAVE" */
#define FACT		0x74636166		/* "fact" */
#define LIST		0x5453494c		/* "LIST" */
#define FMT		0x20746D66		/* "fmt " */
#define DATA		0x61746164		/* "data" */
#define PCM_CODE	1
#define ADPCM_CODE	2
#define IMA_ADPCM_CODE	0x11
#define WAVE_MONO	1
#define WAVE_STEREO	2
#define MAX_CHUNK	0x0FFFFFFF	/* a longer chunk: damaged file */

/* Normally, these three chunks come consecutively in a WAVE file */
typedef struct WaveFMT {
/* Not saved in the chunk we read:
	Uint32	FMTchunk;
	Uint32	fmtlen;
*/
	Uint16	encoding;	
	Uint16	channels;		/* 1 = mono, 2 = stereo */
	Uint32	frequency;		/* One of 11025, 22050, or 44100 Hz */
	Uint32	byterate;		/* Average bytes per second */
	Uint16	blockalign;		/* Bytes per sample block */
	Uint16	bitspersample;		/* One of 8, 12, 16, or 4 for ADPCM */
} WaveFMT;

/*********************************************/
/* Define values for AIFF (IFF audio) format */
/*********************************************/
#define FORM		0x4d524f46		/* "FORM" */
#define AIFF		0x46464941		/* "AIFF" */
#define SSND		0x444e5353		/* "SSND" */
#define COMM		0x4d4d4f43		/* "COMM" */


typedef struct {
	SDL_RWops *rw;
	long  start;
	long  stop;
	Uint32 left;			/* bytes to read from the file, unless compressed */
	int samplesize;			/* bytes in a sample of all the channels, once decoded */
	struct WAVAdpcm *adpcm;		/* NULL if the file isn't compressed */
	SDL_AudioCVT cvt;
	int block;			/* bytes to convert at once */
	Uint8 *ready;			/* what is converted, and not played yet */
	int ready_size;
} WAVStream;

/* A song that isn't in the format of the mixer is converted by parts of this
   size at most, which stay in the cache.  The mixer may want any number of
   samples, and the song may end anywhere: what it doesn't take is kept.
 */
#define BLOCK_SIZE	4096

/* IMA ADPCM files are read a block at a time, and decoded right where the
   samples are needed.  The counts are in samples, of all the channels at once.
 */
struct WAVAdpcm {
	Sint32 table[ADPCM_TABLE_SIZE];
	adpcm_channel_t state[2];
	int channels;
	int blocksize;		/* bytes in a block of the file */
	Uint32 samples;		/* length of the song */
	Uint32 left;		/* what is left to play */
	Uint32 unread;		/* bytes to read from the file */
	int used, ready;	/* bytes of the block: decoded, and read */
	int kept;		/* samples at the end of extra[]: decoded, not played */
	Sint16 extra[8*2];
	Uint8 block[1];		/* the last member, longer than that */
};

/* This is the format of the audio mixer data */
static SDL_AudioSpec mixer;
static int wavestream_volume = MIX_MAX_VOLUME;

/* Functions to load the WAV/AIFF stream, after its magic header.  They give 0,
   or -1 if there was an error.
 */
static int LoadWAVStream (SDL_RWops *rw, SDL_AudioSpec *spec, WAVStream *wave);
static int LoadAIFFStream (SDL_RWops *rw, SDL_AudioSpec *spec, WAVStream *wave);

/* Initialize the WAVStream player, with the given mixer settings
   This function returns 0, or -1 if there was an error.
 */
static int WAVStream_Init(SDL_AudioSpec *mixerfmt)
{
	mixer = *mixerfmt;
	return(0);
}

static void WAVStream_SetVolume(void *song, int volume)
{
	wavestream_volume = volume;
}

/* Prepare the conversion of a song to the format of the mixer */
static int PrepareSong(WAVStream *wave, SDL_AudioSpec *spec)
{
	SDL_AudioCVT *cvt = &wave->cvt;
	int samples;

	wave->samplesize = spec->channels*(spec->format & 0xFF)/8;
	if ( SDL_BuildAudioCVT(cvt, spec->format, spec->channels, spec->freq,
			mixer.format, mixer.channels, mixer.freq) < 0 ) {
		return(-1);
	}
	if ( cvt->needed ) {
		samples = BLOCK_SIZE/(cvt->len_mult*wave->samplesize);
		if ( samples >= 16 ) {
			samples -= samples%16;	/* a lower rate divides them */
		} else if ( samples == 0 ) {
			samples = 1;
		}
		wave->block = samples*wave->samplesize;
		cvt->buf = (Uint8 *)malloc(wave->block*cvt->len_mult);
		if ( cvt->buf == NULL ) {
			SDL_OutOfMemory();
			return(-1);
		}
	}
	return(0);
}

/* Load a WAV stream from the given file */
static void *WAVStream_LoadSong_RW(SDL_RWops *rw)
{
	WAVStream *wave;
	SDL_AudioSpec wavespec;
	Uint32 header[3];
	int status = -1;

	if ( ! mixer.format ) {
		Mix_SetError("WAV music output not started");
		return(NULL);
	}
	wave = (WAVStream *)malloc(sizeof *wave);
	if ( wave ) {
		memset(wave, 0, (sizeof *wave));
		wave->rw = rw;
		/* Check the magic header */
		if ( SDL_RWread(rw, header, sizeof(header), 1) != 1 ) {
			Mix_SetError("Couldn't read the header of the file");
		} else
		if ( header[0] == SDL_SwapLE32(RIFF) &&
		     header[2] == SDL_SwapLE32(WAVE) ) {
			status = LoadWAVStream(rw, &wavespec, wave);
		} else
		if ( header[0] == SDL_SwapLE32(FORM) &&
		     header[2] == SDL_SwapLE32(AIFF) ) {
			status = LoadAIFFStream(rw, &wavespec, wave);
		} else {
			Mix_SetError("Unknown WAVE format");
		}
		if ( status == 0 ) {
			status = PrepareSong(wave, &wavespec);
		}
		if ( status < 0 ) {
			free(wave->adpcm);
			free(wave);
			return(NULL);
		}
	}
	return(wave);
}

/* Start playback of a given WAV stream */
static void WAVStream_Start(void *song)
{
	WAVStream *wave = (WAVStream *)song;

	SDL_RWseek (wave->rw, wave->start, RW_SEEK_SET);
	wave->left = wave->stop - wave->start;
	wave->ready_size = 0;
	if ( wave->adpcm ) {
		wave->adpcm->left = wave->adpcm->samples;
		wave->adpcm->unread = wave->stop - wave->start;
		wave->adpcm->used = wave->adpcm->ready = 0;
		wave->adpcm->kept = 0;
	}
}

/* Decode the next samples of an IMA ADPCM file, and give how many there are */
static int ReadADPCM(SDL_RWops *src, struct WAVAdpcm *adpcm, Sint16 *data, int samples)
{
	int channels = adpcm->channels;
	int group = (channels == 2) ? 8 : 2;	/* samples decoded at once */
	int done = 0;

	if ( (Uint32)samples > adpcm->left ) {
		samples = adpcm->left;
	}
	while ( done < samples ) {
		int count = samples - done;

		if ( adpcm->kept ) {
			if ( count > adpcm->kept ) {
				count = adpcm->kept;
			}
			memcpy(data, &adpcm->extra[(group - adpcm->kept)*channels],
						count*channels*sizeof(*data));
			adpcm->kept -= count;
		} else if ( adpcm->used + group*channels/2 > adpcm->ready ) {
			/* The next block, which begins with one sample */
			int size = adpcm->blocksize;
			if ( (Uint32)size > adpcm->unread ) {
				size = adpcm->unread;
			}
			adpcm->unread -= size;
			adpcm->ready = SDL_RWread(src, adpcm->block, 1, size);
			adpcm->used = 4*channels;
			if ( adpcm->ready < adpcm->used ) {
				adpcm->left = done;	/* the file can't be read any more */
				adpcm->ready = 0;
				break;
			}
			adpcm_block_begin(adpcm->state, data, adpcm->block, channels);
			count = 1;
		} else {
			/* As many as possible right into the data */
			Sint16 *dest = data;
			int size = (adpcm->ready - adpcm->used)*2/channels;
			if ( size > count ) {
				size = count;
			}
			count = size - size%group;
			if ( count == 0 ) {
				dest = adpcm->extra;
				adpcm->kept = group;
			}
			size = (count ? count : group)*channels/2;
			adpcm_decode(adpcm->table, adpcm->state, dest,
					&adpcm->block[adpcm->used], size, channels);
			adpcm->used += size;
		}
		data += count*channels;
		done += count;
	}
	adpcm->left -= done;
	return(done);
}

/* Read the next bytes of a song, once decoded: fewer than that if it ends there,
   or if the file can't be read any more */
static int ReadSong(WAVStream *wave, Uint8 *data, int len)
{
	int got;

	if ( wave->adpcm ) {
		return(ReadADPCM(wave->rw, wave->adpcm, (Sint16 *)data,
				len/wave->samplesize)*wave->samplesize);
	}
	if ( (Uint32)len > wave->left ) {
		len = wave->left;
	}
	got = SDL_RWread(wave->rw, data, 1, len);
	if ( got < len ) {
		wave->left = 0;
		return((got > 0) ? got - got%wave->samplesize : 0);
	}
	wave->left -= len;
	return(len);
}

/* Reads and mixes the song by parts, which stay in the cache and take little
   of the stack.  Returns the number of bytes read. */
static int MixSong(WAVStream *wave, Uint8 *stream, int len)
{
	Uint32 part[4096/sizeof(Uint32)];
	int done = 0, wanted, got;

	do {
		wanted = len - done;
		if ( wanted > (int)sizeof(part) ) {
			wanted = sizeof(part);
		}
		got = ReadSong(wave, (Uint8 *)part, wanted);
		if ( got > 0 ) {
			SDL_MixAudio(stream+done, (Uint8 *)part, got, wavestream_volume);
			done += got;
		}
	} while ( got == wanted && done < len );
	return(done);
}

/* Play some of a stream previously started with WAVStream_Start(), and give
   how many bytes are left: all of them if the file can't be read any more */
int WAVStream_PlaySome(void *song, Uint8 *stream, int len)
{
	WAVStream *wave = (WAVStream *)song;
	SDL_AudioCVT *cvt = &wave->cvt;
	/* The music comes first: at full volume, there is nothing to mix it with */
	int alone = (wavestream_volume == MIX_MAX_VOLUME);

	if ( ! cvt->needed ) {
		return(len - (alone ? ReadSong(wave, stream, len) :
		                      MixSong(wave, stream, len)));
	}
	while ( len > 0 ) {
		int size = wave->ready_size;

		if ( size == 0 ) {
			cvt->len = ReadSong(wave, cvt->buf, wave->block);
			if ( cvt->len == 0 ) {
				break;
			}
			SDL_ConvertAudio(cvt);
			wave->ready = cvt->buf;
			wave->ready_size = cvt->len_cvt;
			continue;
		}
		if ( size > len ) {
			size = len;
		}
		if ( alone ) {
			memcpy(stream, wave->ready, size);
		} else {
			SDL_MixAudio(stream, wave->ready, size, wavestream_volume);
		}
		wave->ready += size;
		wave->ready_size -= size;
		stream += size;
		len -= size;
	}
	return(len);
}

/* Stop playback of a stream previously started with WAVStream_Start() */
static void WAVStream_Stop(void *song)
{
}

/* Close the given WAV stream */
static void WAVStream_FreeSong(void *song)
{
	WAVStream *wave = (WAVStream *)song;

	/* Clean up associated data */
	free(wave->cvt.buf);
	free(wave->adpcm);
	free(wave);
}

/* Return non-zero if a stream is currently playing */
static int WAVStream_Active(void *song)
{
	WAVStream *wave = (WAVStream *)song;

	return(wave->ready_size != 0 ||
	       (wave->adpcm ? wave->adpcm->left : wave->left) != 0);
}

const Mix_MusicPlayer *_Mix_WAVPlayer(void)
{
	static const Mix_MusicPlayer player = {
		"WAVE", MUS_WAV, 0,
		WAVStream_Init, NULL,
		WAVStream_LoadSong_RW, WAVStream_FreeSong,
		WAVStream_Start, WAVStream_Stop, WAVStream_Active,
		WAVStream_PlaySome, WAVStream_SetVolume, NULL,
		NULL
	};
	return(&player);
}

/* Look for a chunk of a WAVE file and stop at the beginning of its data.
   The number of samples comes from the "fact" chunk, if there is one before.
 */
static int FindChunk(SDL_RWops *src, Uint32 magic, Uint32 *length, Uint32 *samples)
{
	Uint32 header[2];

	while ( SDL_RWread(src, header, sizeof(header), 1) == 1 ) {
		Uint32 skip;

		*length = SDL_SwapLE32(header[1]);
		if ( SDL_SwapLE32(header[0]) == magic ) {
			return(0);
		}
		if ( *length > MAX_CHUNK ) {
			break;
		}
		/* A padding byte follows the chunks of odd length */
		skip = *length + (*length & 1);
		if ( SDL_SwapLE32(header[0]) == FACT && skip >= 4 ) {
			*samples = SDL_ReadLE32(src);
			skip -= 4;
		}
		if ( SDL_RWseek(src, skip, RW_SEEK_CUR) < 0 ) {
			break;
		}
	}
	Mix_SetError("Couldn't find the format or the data of the WAVE file");
	return(-1);
}

/* Give the end of the audio data, after a whole sample: the file may have been cut */
static long FindEnd(SDL_RWops *src, long start, Uint32 length, int samplesize)
{
	long available;

	SDL_RWseek(src, 0, RW_SEEK_END);
	available = SDL_RWtell(src) - start;
	if ( available < 0 ) {
		available = 0;
	}
	if ( length > (Uint32)available ) {
		length = available;
	}
	return(start + length - length % samplesize);
}

/* Prepare the decoder of a song, which may end before its last block does */
static struct WAVAdpcm *NewADPCM(Uint32 length, int blocksize, int channels, Uint32 samples)
{
	struct WAVAdpcm *adpcm;
	Uint32 most;

	most = adpcm_sample_count(length, blocksize, channels);
	if ( most == 0 ) {
		Mix_SetError("Unknown IMA ADPCM data format");
		return(NULL);
	}
	adpcm = (struct WAVAdpcm *)malloc(sizeof(*adpcm) + blocksize);
	if ( adpcm == NULL ) {
		SDL_OutOfMemory();
		return(NULL);
	}
	adpcm_table_init(adpcm->table);
	adpcm->channels = channels;
	adpcm->blocksize = blocksize;
	adpcm->samples = (samples && samples < most) ? samples : most;
	return(adpcm);
}

static int LoadWAVStream (SDL_RWops *src, SDL_AudioSpec *spec, WAVStream *wave)
{
	int is_adpcm = 0;
	int bits;
	Uint32 length;
	Uint32 samples = 0;

	/* FMT chunk */
	WaveFMT format;

	/* Read the audio data format chunk */
	if ( FindChunk(src, FMT, &length, &samples) < 0 ) {
		return(-1);
	}
	if ( length < sizeof(format) || length > MAX_CHUNK ||
	     SDL_RWread(src, &format, sizeof(format), 1) != 1 ) {
		Mix_SetError("Couldn't read the format of the WAVE file");
		return(-1);
	}
	SDL_RWseek(src, length - sizeof(format) + (length & 1), RW_SEEK_CUR);

	/* Decode the audio data format */
	switch (SDL_SwapLE16(format.encoding)) {
		case PCM_CODE:
			/* We can understand this */
			break;
		case IMA_ADPCM_CODE:
			is_adpcm = 1;
			break;
		default:
			Mix_SetError("Unknown WAVE data format");
			return(-1);
	}
	memset(spec, 0, (sizeof *spec));
	spec->freq = SDL_SwapLE32(format.frequency);
	bits = SDL_SwapLE16(format.bitspersample);
	if ( is_adpcm ) {
		bits = (bits == 4) ? 16 : 0;	/* once decoded */
	}
	switch (bits) {
		case 8:
			spec->format = AUDIO_U8;
			break;
		case 16:
			spec->format = AUDIO_S16;
			break;
		default:
			Mix_SetError("Unknown PCM data format");
			return(-1);
	}
	spec->channels = (Uint8) SDL_SwapLE16(format.channels);
	if ( spec->channels == 0 ) {
		Mix_SetError("Unknown PCM data format");
		return(-1);
	}
	spec->samples = 4096;		/* Good default buffer size */

	/* Set the file offset to the DATA chunk data */
	if ( FindChunk(src, DATA, &length, &samples) < 0 ) {
		return(-1);
	}
	wave->start = SDL_RWtell(src);
	wave->stop = FindEnd(src, wave->start, length,
			is_adpcm ? 1 : spec->channels * ((spec->format & 0xFF) / 8));
	if ( is_adpcm ) {
		wave->adpcm = NewADPCM(wave->stop - wave->start,
				SDL_SwapLE16(format.blockalign), spec->channels, samples);
		if ( wave->adpcm == NULL ) {
			return(-1);
		}
	}
	return(0);
}

/* I couldn't get SANE_to_double() to work, so I stole this from libsndfile.
 * I don't pretend to fully understand it.
 */

static Uint32 SANE_to_Uint32 (Uint8 *sanebuf)
{
	/* Negative number? */
	if (sanebuf[0] & 0x80)
		return 0;

	/* Less than 1? */
	if (sanebuf[0] <= 0x3F)
		return 1;

	/* Way too big? */
	if (sanebuf[0] > 0x40)
		return 0x4000000;

	/* Still too big? */
	if (sanebuf[0] == 0x40 && sanebuf[1] > 0x1C)
		return 800000000;

	return ((sanebuf[2] << 23) | (sanebuf[3] << 15) | (sanebuf[4] << 7)
		| (sanebuf[5] >> 1)) >> (29 - sanebuf[1]);
}

static int LoadAIFFStream (SDL_RWops *src, SDL_AudioSpec *spec, WAVStream *wave)
{
	int found_SSND;
	int found_COMM;

	Uint32 header[2];
	Uint32 chunk_type;
	Uint32 chunk_length;
	long next_chunk;

	/* SSND chunk        */
	Uint32 offset;
	Uint32 blocksize;
	/* COMM format chunk */
	Uint16 channels = 0;
	Uint32 numsamples = 0;
	Uint16 samplesize = 0;
	Uint8 sane_freq[10];
	Uint32 frequency = 0;

	/* From what I understand of the specification, chunks may appear in
         * any order, and we should just ignore unknown ones.
	 *
	 * TODO: Better sanity-checking. E.g. what happens if the AIFF file
	 *       contains compressed sound data?
         */

	found_SSND = 0;
	found_COMM = 0;

	do {
	    if (SDL_RWread(src, header, sizeof(header), 1) != 1)
		break;
	    chunk_type		= SDL_SwapLE32(header[0]);
	    chunk_length	= SDL_SwapBE32(header[1]);
	    /* A padding byte follows the chunks of odd length */
	    next_chunk		= SDL_RWtell(src) + chunk_length + (chunk_length & 1);

	    /* Paranoia to avoid infinite loops */
	    if (chunk_length == 0)
		break;

            switch (chunk_type) {
		case SSND:
		    found_SSND		= 1;
		    offset		= SDL_ReadBE32(src);
		    blocksize		= SDL_ReadBE32(src);
		    wave->start		= SDL_RWtell(src) + offset;
		    break;

		case COMM:
		    found_COMM		= 1;

		    /* Read the audio data format chunk */
		    channels		= SDL_ReadBE16(src);
		    numsamples		= SDL_ReadBE32(src);
		    samplesize		= SDL_ReadBE16(src);
		    if (SDL_RWread(src, sane_freq, sizeof(sane_freq), 1) == 1)
			frequency	= SANE_to_Uint32(sane_freq);
		    break;

		default:
		    break;
	    }
	} while ((!found_SSND || !found_COMM) && chunk_length <= MAX_CHUNK
		 && SDL_RWseek(src, next_chunk, RW_SEEK_SET) != -1);

	if (!found_SSND) {
	    Mix_SetError("Bad AIFF file (no SSND chunk)");
	    return(-1);
	}
		    
	if (!found_COMM) {
	    Mix_SetError("Bad AIFF file (no COMM chunk)");
	    return(-1);
	}

	/* Decode the audio data format */
	memset(spec, 0, (sizeof *spec));
	spec->freq = frequency;
	switch (samplesize) {
		case 8:
			spec->format = AUDIO_S8;
			break;
		case 16:
			spec->format = AUDIO_S16MSB;
			break;
		default:
			Mix_SetError("Unknown samplesize in data format");
			return(-1);
	}
	spec->channels = (Uint8) channels;
	if (spec->channels == 0) {
		Mix_SetError("Bad AIFF file (no channel)");
		return(-1);
	}
	spec->samples = 4096;		/* Good default buffer size */

	samplesize = samplesize / 8 * spec->channels;
	wave->stop = FindEnd(src, wave->start, numsamples * samplesize, samplesize);
	return(0);
}

