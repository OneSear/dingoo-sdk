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

/* Microsoft WAVE file loading routines */

#include "SDL_audio.h"
#include "SDL_wave.h"


static int ReadChunk(SDL_RWops *src, Chunk *chunk, Uint32 magic);

/* The numbers of a WAVE file are little-endian */
#define GET16(p)	((p)[0] | ((p)[1] << 8))

/* Limit a sample to 16 bits */
#define CLAMP16(sample)						\
	if ( sample != (Sint16)sample ) {			\
		sample = (sample >> 31) ^ 32767;		\
	}

/* Decode one channel of a block of MS ADPCM */
static void MS_ADPCM_decode(Sint16 *out, const Uint8 *in, int channels,
				int channel, int samples, const Sint16 *coeffs)
{
	static const Sint16 adaptive[] = {
		230, 230, 230, 230, 307, 409, 512, 614,
		768, 614, 512, 409, 307, 230, 230, 230
	};
	/* The values of all the channels follow one another in the header */
	int predictor = in[channel];
	int delta = GET16(in + channels + 2*channel);
	int sample1 = (Sint16)GET16(in + 3*channels + 2*channel);
	int sample2 = (Sint16)GET16(in + 5*channels + 2*channel);
	int coeff1, coeff2;

	if ( predictor > 6 ) {	/* The file is damaged */
		predictor = 0;
	}
	coeff1 = coeffs[2*predictor];
	coeff2 = coeffs[2*predictor+1];

	/* Store the two initial samples we start with */
	out += channel;
	*out = SDL_SwapLE16(sample2);
	out += channels;
	*out = SDL_SwapLE16(sample1);
	out += channels;

	/* The first sample of each byte is in its high bits */
	in += 7*channels;
	for ( samples -= 2; samples > 0; --samples ) {
		int nybble = (in[channel>>1] >> (~channel&1)*4) & 0x0F;
		int step = delta * adaptive[nybble];
		int sample = sample1*coeff1 + sample2*coeff2;

		channel += channels;
		sample2 = sample1;
		sample1 = sample/256 + delta*((nybble^8)-8);
		CLAMP16(sample1)
		*out = SDL_SwapLE16(sample1);
		out += channels;
		delta = (Uint16)(step >> 8);
		if ( step < 16*256 ) delta = 16;
	}
}

/* Decode one channel of a block of IMA ADPCM */
static void IMA_ADPCM_decode(Sint16 *out, const Uint8 *in, int channels,
			int channel, int samples, const Sint16 *coeffs)
{
	static const Sint8 indices[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
	static const Sint16 steps[89] = {
		7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
		34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130,
		143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408,
		449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282,
		1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
		3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630,
		9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
		22385, 24623, 27086, 29794, 32767
	};
	int sample, index, step;

	(void)coeffs;	/* only for MS ADPCM */

	/* The header has the initial sample we start with */
	in += 4*channel;
	sample = (Sint16)GET16(in);
	index = (Sint8)in[2];
	if ( index < 0 ) index = 0;	/* The file is damaged */
	if ( index > 88 ) index = 88;
	step = steps[index];
	out += channel;
	*out = SDL_SwapLE16(sample);
	out += channels;

	/* Then there are 4 bytes for each channel in turn, that is 8 samples */
	for ( --samples; samples > 0; samples -= 8 ) {
		int left = (samples < 8) ? samples : 8;
		Uint32 bits;

		in += 4*channels;
		bits = GET16(in) | ((Uint32)GET16(in + 2) << 16);
		for ( ; left; --left ) {
			/* BIT(n) has all its bits equal to the bit n */
#define BIT(n)	((Sint32)(bits << (31-(n))) >> 31)
			int sign = BIT(3);
			int delta = (step >> 3) + (step & BIT(2)) +
				((step >> 1) & BIT(1)) + ((step >> 2) & BIT(0));

			index += indices[bits & 7];
			if ( (unsigned)index > 88 ) {
				index = (index < 0) ? 0 : 88;
			}
			step = steps[index];
			bits >>= 4;
			sample += (delta ^ sign) - sign;
			CLAMP16(sample)
			*out = SDL_SwapLE16(sample);
			out += channels;
		}
	}
}

/* Replace samples of 4 bits by samples of 16 bits */
static int ADPCM_decode(const Chunk *format, Uint8 **audio_buf,
						Uint32 *audio_len)
{
	const Uint8 *info = format->data;
	int is_ms = (GET16(info) == MS_ADPCM_CODE);
	int channels = GET16(info + 2);
	int blockalign = GET16(info + 12);
	int samples, most;	/* in a block, for each channel */
	int channel, blocks, i;
	Sint16 coeffs[14];
	Uint8 *encoded = *audio_buf, *in;
	Sint16 *decoded, *out;
	void (*decode)(Sint16 *, const Uint8 *, int, int, int, const Sint16 *);

	/* After the usual format, there are the size of what follows and the
	   number of samples in a block, then the coefficients of MS ADPCM */
	if ( format->length < (is_ms ? 50 : 20) ) {
		SDL_SetError("WAVE format chunk is too short");
		return(-1);
	}
	samples = GET16(info + 18);
	if ( is_ms ) {
		if ( GET16(info + 20) != 7 ) {
			SDL_SetError("Unknown set of MS_ADPCM coefficients");
			return(-1);
		}
		for ( i=0; i<14; ++i ) {
			coeffs[i] = GET16(info + 22 + 2*i);
		}
	}
	if ( channels < 1 || channels > 2 ) {
		SDL_SetError("ADPCM decoder can only handle 2 channels");
		return(-1);
	}
	most = 0;
	if ( blockalign >= (is_ms ? 7 : 4)*channels ) {
		if ( is_ms ) {
			most = 2 + (blockalign - 7*channels)*2/channels;
		} else {
			most = 1 + (blockalign/(4*channels) - 1)*8;
		}
	}
	if ( samples < (is_ms ? 2 : 1) || samples > most ) {
		SDL_SetError("Wrong size of ADPCM blocks");
		return(-1);
	}

	/* Allocate the proper sized output buffer */
	blocks = *audio_len/blockalign;
	*audio_len = blocks*samples*channels*sizeof(Sint16);
	decoded = (Sint16 *)SDL_malloc(*audio_len ? *audio_len : 1);
	if ( decoded == NULL ) {
		SDL_Error(SDL_ENOMEM);
		return(-1);
	}

	/* Get ready... Go! */
	decode = is_ms ? MS_ADPCM_decode : IMA_ADPCM_decode;
	in = encoded;
	out = decoded;
	for ( ; blocks; --blocks ) {
		for ( channel=0; channel<channels; ++channel ) {
			decode(out, in, channels, channel, samples, coeffs);
		}
		in += blockalign;
		out += samples*channels;
	}
	SDL_free(encoded);
	*audio_buf = (Uint8 *)decoded;
	return(0);
}

SDL_AudioSpec * SDL_LoadWAV_RW (SDL_RWops *src, int freesrc,
		SDL_AudioSpec *spec, Uint8 **audio_buf, Uint32 *audio_len)
{
	int was_error;
	Chunk chunk;
	int lenread;
	int ADPCM_encoded;
	Chunk format_chunk;
	int samplesize;

	/* WAV magic header */
	Uint32 RIFFchunk;
	Uint32 wavelen = 0;
	Uint32 WAVEmagic;
	int start = 0;

	/* FMT chunk */
	WaveFMT *format = NULL;

	/* Make sure we are passed a valid data source */
	was_error = 0;
	if ( src == NULL ) {
		was_error = 1;
		goto done;
	}
		
	/* Check the magic header */
	RIFFchunk	= SDL_ReadLE32(src);
	wavelen		= SDL_ReadLE32(src);
	if ( wavelen == WAVE ) { /* The RIFFchunk has already been read */
		WAVEmagic = wavelen;
		wavelen   = RIFFchunk;
		RIFFchunk = RIFF;
	} else {
		WAVEmagic = SDL_ReadLE32(src);
	}
	if ( (RIFFchunk != RIFF) || (WAVEmagic != WAVE) ) {
		SDL_SetError("Unrecognized file type (not WAVE)");
		was_error = 1;
		goto done;
	}
	start = SDL_RWtell(src) - sizeof(Uint32); /* wavelen includes WAVE */

	/* Read the audio data format chunk */
	if ( ReadChunk(src, &format_chunk, FMT) < 0 ) {
		was_error = 1;
		goto done;
	}

	/* Decode the audio data format */
	format = (WaveFMT *)format_chunk.data;
	if ( format_chunk.length < 16 ) {
		SDL_SetError("WAVE format chunk is too short");
		was_error = 1;
		goto done;
	}
	ADPCM_encoded = 0;
	switch (SDL_SwapLE16(format->encoding)) {
		case PCM_CODE:
			/* We can understand this */
			break;
		case MS_ADPCM_CODE:
		case IMA_ADPCM_CODE:
			/* Try to understand this */
			ADPCM_encoded = 1;
			break;
		case MP3_CODE:
			SDL_SetError("MPEG Layer 3 data not supported",
					SDL_SwapLE16(format->encoding));
			was_error = 1;
			goto done;
		default:
			SDL_SetError("Unknown WAVE data format: 0x%.4x",
					SDL_SwapLE16(format->encoding));
			was_error = 1;
			goto done;
	}
	SDL_memset(spec, 0, (sizeof *spec));
	spec->freq = SDL_SwapLE32(format->frequency);
	switch (SDL_SwapLE16(format->bitspersample)) {
		case 4:
			if ( ADPCM_encoded ) {
				spec->format = AUDIO_S16;
			} else {
				was_error = 1;
			}
			break;
		case 8:
			spec->format = AUDIO_U8;
			break;
		case 16:
			spec->format = AUDIO_S16;
			break;
		default:
			was_error = 1;
			break;
	}
	if ( was_error ) {
		SDL_SetError("Unknown %d-bit PCM data format",
			SDL_SwapLE16(format->bitspersample));
		goto done;
	}
	spec->channels = (Uint8)SDL_SwapLE16(format->channels);
	spec->samples = 4096;		/* Good default buffer size */

	/* Read the audio data chunk */
	*audio_buf = NULL;
	lenread = ReadChunk(src, &chunk, DATA);
	if ( lenread < 0 ) {
		was_error = 1;
		goto done;
	}
	*audio_len = lenread;
	*audio_buf = chunk.data;

	if ( ADPCM_encoded ) {
		if ( ADPCM_decode(&format_chunk, audio_buf, audio_len) < 0 ) {
			SDL_free(*audio_buf);
			*audio_buf = NULL;
			was_error = 1;
			goto done;
		}
	}

	/* Don't return a buffer that isn't a multiple of samplesize */
	samplesize = ((spec->format & 0xFF)/8)*spec->channels;
	*audio_len = samplesize ? *audio_len - *audio_len % samplesize : 0;

done:
	if ( format != NULL ) {
		SDL_free(format);
	}
	if ( src ) {
		if ( freesrc ) {
			SDL_RWclose(src);
		} else if ( start > 0 ) {
			/* seek to the end of the file (given by the RIFF chunk) */
			int left = wavelen - (SDL_RWtell(src) - start);
			if ( left > 0 ) {
				SDL_RWseek(src, left, RW_SEEK_CUR);
			}
		}
	}
	if ( was_error ) {
		spec = NULL;
	}
	return(spec);
}

/* Since the WAV memory is allocated in the shared library, it must also
   be freed here.  (Necessary under Win32, VC++)
 */
void SDL_FreeWAV(Uint8 *audio_buf)
{
	if ( audio_buf != NULL ) {
		SDL_free(audio_buf);
	}
}

/* Reads the next chunk with this identifier, and skips the others */
static int ReadChunk(SDL_RWops *src, Chunk *chunk, Uint32 magic)
{
	Uint32 header[2], left, n;
	Uint8 skipped[256];
	int here;

	chunk->data = NULL;
	for ( ; ; ) {
		if ( SDL_RWread(src, header, sizeof(header), 1) != 1 ) {
			SDL_Error(SDL_EFREAD);
			return(-1);
		}
		chunk->magic	= SDL_SwapLE32(header[0]);
		chunk->length	= SDL_SwapLE32(header[1]);
		if ( chunk->magic == magic ) {
			break;
		}
		/* A chunk with an odd length is followed by a padding byte */
		for ( left = (chunk->length+1)&~1; left > 0; left -= n ) {
			n = (left < sizeof(skipped)) ? left : sizeof(skipped);
			if ( SDL_RWread(src, skipped, n, 1) != 1 ) {
				SDL_Error(SDL_EFREAD);
				return(-1);
			}
		}
	}

	/* The file is shorter than announced if it was cut or written to a pipe */
	here = SDL_RWtell(src);
	if ( here >= 0 ) {
		left = SDL_RWseek(src, 0, RW_SEEK_END) - here;
		if ( chunk->length > left ) {
			chunk->length = left;
		}
		SDL_RWseek(src, here, RW_SEEK_SET);
	}

	chunk->data = (Uint8 *)SDL_malloc(chunk->length ? chunk->length : 1);
	if ( chunk->data == NULL ) {
		SDL_Error(SDL_ENOMEM);
		return(-1);
	}
	if ( chunk->length && SDL_RWread(src, chunk->data, chunk->length, 1) != 1 ) {
		SDL_Error(SDL_EFREAD);
		SDL_free(chunk->data);
		chunk->data = NULL;
		return(-1);
	}
	if ( chunk->length & 1 ) {
		SDL_RWread(src, skipped, 1, 1);
	}
	return(chunk->length);
}
