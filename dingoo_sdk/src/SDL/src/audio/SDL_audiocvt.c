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

/* Functions for audio drivers to perform runtime conversion of audio format */

#include "SDL_audio.h"

#include <dingoo/cache.h>


/* A sample of any format, as a signed number */
static int SDL_GetSample(const Uint8 *data, Uint16 format)
{
	const int flip = (format & 0x8000) ? 0 : 0x8000;
	int sample;

	if ( (format & 0xFF) == 8 ) {
		return (Sint8)(data[0] ^ (flip >> 8));
	}
	if ( format & 0x1000 ) {
		sample = (data[0]<<8)|data[1];
	} else {
		sample = (data[1]<<8)|data[0];
	}
	return (Sint16)(sample ^ flip);
}
static void SDL_PutSample(Uint8 *data, Uint16 format, int sample)
{
	const int flip = (format & 0x8000) ? 0 : 0x8000;

	if ( (format & 0xFF) == 8 ) {
		data[0] = (Uint8)(sample ^ (flip >> 8));
	} else {
		sample ^= flip;
		data[(format & 0x1000) != 0] = (Uint8)sample;
		data[(format & 0x1000) == 0] = (Uint8)(sample >> 8);
	}
}

/* Change the number of channels.  Their order is front left, front right, rear
   left, rear right, center, low frequencies. */
static void SDL_ConvertChannels(SDL_AudioCVT *cvt, Uint16 format, int from, int to)
{
	const int size = (format & 0xFF)/8;
	const int frames = cvt->len_cvt/(from*size);
	Uint8 *src = cvt->buf;
	Uint8 *dst = cvt->buf;
	int src_step = from*size;
	int dst_step = to*size;
	int sample[6];
	int i = frames;
	int j;

#ifdef DEBUG_CONVERT
	fprintf(stderr, "Converting %d channels to %d\n", from, to);
#endif
	if ( to == 1 && format == AUDIO_S16SYS && ((uintptr_t)src & 1) == 0 ) {
		/* The most usual one */
		for ( ; i; --i, src+=4, dst+=2 ) {
			*(Sint16 *)dst = (((Sint16 *)src)[0] + ((Sint16 *)src)[1])/2;
		}
	}
	if ( to > from ) {
		/* A longer sound: from its end, in order not to overwrite the source */
		src += (frames-1)*src_step;
		dst += (frames-1)*dst_step;
		src_step = -src_step;
		dst_step = -dst_step;
	}
	for ( ; i; --i, src+=src_step, dst+=dst_step ) {
		for ( j=0; j<from; ++j ) {
			sample[j] = SDL_GetSample(src+j*size, format);
		}
		if ( to == 1 ) {
			sample[0] = (sample[0] + sample[1])/2;
		} else if ( from == 2 ) {
			/* pseudo-surround */
			sample[2] = (sample[1] - sample[0])/2;
			sample[3] = (sample[0] - sample[1])/2;
			sample[4] = sample[5] = (sample[0] + sample[1])/2;
		} else if ( from == 4 && to == 2 ) {
			sample[0] = (sample[0] + sample[2])/2;
			sample[1] = (sample[1] + sample[3])/2;
		} else if ( from == 4 ) {
			sample[4] = sample[5] = (sample[0] + sample[1])/2;
		}
		for ( j=0; j<to; ++j ) {
			SDL_PutSample(dst+j*size, format, sample[j]);
		}
	}
	cvt->len_cvt = frames*to*size;
	if ( cvt->filters[++cvt->filter_index] ) {
		cvt->filters[cvt->filter_index](cvt, format);
	}
}

/* Effectively mix right and left channels into a single channel */
void SDLCALL SDL_ConvertMono(SDL_AudioCVT *cvt, Uint16 format)
{
	SDL_ConvertChannels(cvt, format, 2, 1);
}

/* Mix the front and the rear of a quad stream */
static void SDLCALL SDL_ConvertQuad(SDL_AudioCVT *cvt, Uint16 format)
{
	SDL_ConvertChannels(cvt, format, 4, 2);
}

/* Add the last two channels of a 5.1 stream to a quad one */
static void SDLCALL SDL_ConvertQuadSurround(SDL_AudioCVT *cvt, Uint16 format)
{
	SDL_ConvertChannels(cvt, format, 4, 6);
}

/* Discard top 4 channels */
void SDLCALL SDL_ConvertStrip(SDL_AudioCVT *cvt, Uint16 format)
{
	SDL_ConvertChannels(cvt, format, 6, 2);
}

/* Discard top 2 channels of 6 */
void SDLCALL SDL_ConvertStrip_2(SDL_AudioCVT *cvt, Uint16 format)
{
	SDL_ConvertChannels(cvt, format, 6, 4);
}

/* Duplicate a stereo channel to a pseudo-5.1 stream */
void SDLCALL SDL_ConvertSurround(SDL_AudioCVT *cvt, Uint16 format)
{
	SDL_ConvertChannels(cvt, format, 2, 6);
}

/* Duplicate a stereo channel to a pseudo-4.0 stream */
void SDLCALL SDL_ConvertSurround_4(SDL_AudioCVT *cvt, Uint16 format)
{
	SDL_ConvertChannels(cvt, format, 2, 4);
}

/* Duplicate a mono channel to both stereo channels */
void SDLCALL SDL_ConvertStereo(SDL_AudioCVT *cvt, Uint16 format)
{
	int i;

#ifdef DEBUG_CONVERT
	fprintf(stderr, "Converting to stereo\n");
#endif
	if ( (format & 0xFF) == 16 ) {
		Uint16 *src, *dst;

		src = (Uint16 *)(cvt->buf+cvt->len_cvt);
		dst = (Uint16 *)(cvt->buf+cvt->len_cvt*2);
		i = cvt->len_cvt/2;
		if ( ((uintptr_t)dst & 3) == 0 ) {
			/* Both channels at a time, then whole cache lines: there is no need
			   to read what they hold.  What is left of the source is before them. */
			Uint32 *both = (Uint32 *)dst;
			while ( i && (i <= 8 || ((uintptr_t)both & (DCACHE_LINE_SIZE - 1))) ) {
				Uint32 sample = *--src;
				*--both = sample | (sample << 16);
				--i;
			}
			for ( ; i > 8; i -= 8 ) {
				Uint32 a = src[-1], b = src[-2], c = src[-3], d = src[-4];
				Uint32 e = src[-5], f = src[-6], g = src[-7], h = src[-8];
				src -= 8;
				both -= 8;
				__dcache_line_prepare(both);
				both[7] = a | (a << 16);
				both[6] = b | (b << 16);
				both[5] = c | (c << 16);
				both[4] = d | (d << 16);
				both[3] = e | (e << 16);
				both[2] = f | (f << 16);
				both[1] = g | (g << 16);
				both[0] = h | (h << 16);
			}
			for ( ; i; --i ) {
				Uint32 sample = *--src;
				*--both = sample | (sample << 16);
			}
		}
		for ( ; i; --i ) {
			Uint16 sample = *--src;
			dst -= 2;
			dst[0] = sample;
			dst[1] = sample;
		}
	} else {
		Uint8 *src, *dst;

		src = cvt->buf+cvt->len_cvt;
		dst = cvt->buf+cvt->len_cvt*2;
		for ( i=cvt->len_cvt; i; --i ) {
			dst -= 2;
			src -= 1;
			dst[0] = src[0];
			dst[1] = src[0];
		}
	}
	cvt->len_cvt *= 2;
	if ( cvt->filters[++cvt->filter_index] ) {
		cvt->filters[cvt->filter_index](cvt, format);
	}
}


/* Convert 8-bit to 16-bit - LSB */
void SDLCALL SDL_Convert16LSB(SDL_AudioCVT *cvt, Uint16 format)
{
	int i;
	Uint8 *src, *dst;

#ifdef DEBUG_CONVERT
	fprintf(stderr, "Converting to 16-bit LSB\n");
#endif
	src = cvt->buf+cvt->len_cvt;
	dst = cvt->buf+cvt->len_cvt*2;
	i = cvt->len_cvt;
#if SDL_BYTEORDER == SDL_LIL_ENDIAN
	if ( ((uintptr_t)dst & 1) == 0 ) {
		Uint16 *sample = (Uint16 *)dst;
		for ( ; i; --i ) {
			*--sample = *--src << 8;
		}
	}
#endif
	for ( ; i; --i ) {
		src -= 1;
		dst -= 2;
		dst[1] = *src;
		dst[0] = 0;
	}
	format = ((format & ~0x0008) | AUDIO_U16LSB);
	cvt->len_cvt *= 2;
	if ( cvt->filters[++cvt->filter_index] ) {
		cvt->filters[cvt->filter_index](cvt, format);
	}
}
/* Convert 8-bit to 16-bit - MSB */
void SDLCALL SDL_Convert16MSB(SDL_AudioCVT *cvt, Uint16 format)
{
	int i;
	Uint8 *src, *dst;

#ifdef DEBUG_CONVERT
	fprintf(stderr, "Converting to 16-bit MSB\n");
#endif
	src = cvt->buf+cvt->len_cvt;
	dst = cvt->buf+cvt->len_cvt*2;
	for ( i=cvt->len_cvt; i; --i ) {
		src -= 1;
		dst -= 2;
		dst[0] = *src;
		dst[1] = 0;
	}
	format = ((format & ~0x0008) | AUDIO_U16MSB);
	cvt->len_cvt *= 2;
	if ( cvt->filters[++cvt->filter_index] ) {
		cvt->filters[cvt->filter_index](cvt, format);
	}
}

/* Convert 16-bit to 8-bit */
void SDLCALL SDL_Convert8(SDL_AudioCVT *cvt, Uint16 format)
{
	int i;
	Uint8 *src, *dst;

#ifdef DEBUG_CONVERT
	fprintf(stderr, "Converting to 8-bit\n");
#endif
	src = cvt->buf;
	dst = cvt->buf;
	if ( (format & 0x1000) != 0x1000 ) { /* Little endian */
		++src;
	}
	for ( i=cvt->len_cvt/2; i; --i ) {
		*dst = *src;
		src += 2;
		dst += 1;
	}
	format = ((format & ~0x1010) | AUDIO_U8);
	cvt->len_cvt /= 2;
	if ( cvt->filters[++cvt->filter_index] ) {
		cvt->filters[cvt->filter_index](cvt, format);
	}
}

/* Toggle signed/unsigned */
void SDLCALL SDL_ConvertSign(SDL_AudioCVT *cvt, Uint16 format)
{
	int i;
	Uint8 *data;
	union {
		Uint8 bytes[4];
		Uint32 word;
	} flip;

#ifdef DEBUG_CONVERT
	fprintf(stderr, "Converting audio signedness\n");
#endif
	/* The highest bit of each sample, four bytes at a time */
	flip.word = 0;
	for ( i=(format & 0x1000) ? 0 : (format & 0xFF)/8-1; i<4; i+=(format & 0xFF)/8 ) {
		flip.bytes[i] = 0x80;
	}
	data = cvt->buf;
	i = 0;
	if ( ((uintptr_t)data & 3) == 0 ) {
		for ( ; i<=cvt->len_cvt-4; i+=4 ) {
			*(Uint32 *)(data+i) ^= flip.word;
		}
	}
	for ( ; i<cvt->len_cvt; ++i ) {
		data[i] ^= flip.bytes[i&3];
	}
	format = (format ^ 0x8000);
	if ( cvt->filters[++cvt->filter_index] ) {
		cvt->filters[cvt->filter_index](cvt, format);
	}
}

/* Toggle endianness */
void SDLCALL SDL_ConvertEndian(SDL_AudioCVT *cvt, Uint16 format)
{
	int i;
	Uint8 *data, tmp;

#ifdef DEBUG_CONVERT
	fprintf(stderr, "Converting audio endianness\n");
#endif
	data = cvt->buf;
	for ( i=cvt->len_cvt/2; i; --i ) {
		tmp = data[0];
		data[0] = data[1];
		data[1] = tmp;
		data += 2;
	}
	format = (format ^ 0x1000);
	if ( cvt->filters[++cvt->filter_index] ) {
		cvt->filters[cvt->filter_index](cvt, format);
	}
}



/* Convert rate up by multiple of 2: each frame twice */
static void SDL_DoubleRate(SDL_AudioCVT *cvt, Uint16 format, int channels)
{
	const int size = channels*((format & 0xFF)/8);	/* of a frame */
	Uint8 *src = cvt->buf+cvt->len_cvt;
	Uint8 *dst = cvt->buf+cvt->len_cvt*2;
	int i = cvt->len_cvt/size;
	int j;

#ifdef DEBUG_CONVERT
	fprintf(stderr, "Converting audio rate * 2\n");
#endif
	if ( size == 4 && (((uintptr_t)src | (uintptr_t)dst) & 3) == 0 ) {
		for ( ; i; --i ) {
			Uint32 samples = *(Uint32 *)(src -= 4);
			dst -= 8;
			((Uint32 *)dst)[0] = samples;
			((Uint32 *)dst)[1] = samples;
		}
	}
	for ( ; i; --i ) {
		src -= size;
		dst -= 2*size;
		for ( j=size-1; j>=0; --j ) {
			dst[j+size] = dst[j] = src[j];
		}
	}
	cvt->len_cvt *= 2;
	if ( cvt->filters[++cvt->filter_index] ) {
		cvt->filters[cvt->filter_index](cvt, format);
	}
}
void SDLCALL SDL_RateMUL2_c2(SDL_AudioCVT *cvt, Uint16 format)
{
	SDL_DoubleRate(cvt, format, 2);
}
void SDLCALL SDL_RateMUL2_c4(SDL_AudioCVT *cvt, Uint16 format)
{
	SDL_DoubleRate(cvt, format, 4);
}
void SDLCALL SDL_RateMUL2_c6(SDL_AudioCVT *cvt, Uint16 format)
{
	SDL_DoubleRate(cvt, format, 6);
}

/* Convert rate down by multiple of 2: one frame out of two stays */
static void SDL_HalveRate(SDL_AudioCVT *cvt, Uint16 format, int channels)
{
	const int size = channels*((format & 0xFF)/8);	/* of a frame */
	const int frames = cvt->len_cvt/(size*2);
	Uint8 *src = cvt->buf;
	Uint8 *dst = cvt->buf;
	int i, j;

#ifdef DEBUG_CONVERT
	fprintf(stderr, "Converting audio rate / 2\n");
#endif
	if ( size == 4 && ((uintptr_t)src & 3) == 0 ) {
		for ( i=frames; i; --i, src+=8, dst+=4 ) {
			*(Uint32 *)dst = *(Uint32 *)src;
		}
	} else if ( size == 2 && ((uintptr_t)src & 1) == 0 ) {
		for ( i=frames; i; --i, src+=4, dst+=2 ) {
			*(Uint16 *)dst = *(Uint16 *)src;
		}
	} else {
		for ( i=frames; i; --i, src+=size ) {
			for ( j=size; j; --j ) {
				*dst++ = *src++;
			}
		}
	}
	/* Only whole frames */
	cvt->len_cvt = frames*size;
	if ( cvt->filters[++cvt->filter_index] ) {
		cvt->filters[cvt->filter_index](cvt, format);
	}
}
void SDLCALL SDL_RateDIV2(SDL_AudioCVT *cvt, Uint16 format)
{
	SDL_HalveRate(cvt, format, 1);
}
void SDLCALL SDL_RateDIV2_c2(SDL_AudioCVT *cvt, Uint16 format)
{
	SDL_HalveRate(cvt, format, 2);
}
void SDLCALL SDL_RateDIV2_c4(SDL_AudioCVT *cvt, Uint16 format)
{
	SDL_HalveRate(cvt, format, 4);
}
void SDLCALL SDL_RateDIV2_c6(SDL_AudioCVT *cvt, Uint16 format)
{
	SDL_HalveRate(cvt, format, 6);
}

int SDL_ConvertAudio(SDL_AudioCVT *cvt)
{
	/* Make sure there's data to convert */
	if ( cvt->buf == NULL ) {
		SDL_SetError("No buffer allocated for conversion");
		return(-1);
	}
	/* Return okay if no conversion is necessary */
	cvt->len_cvt = cvt->len;
	if ( cvt->filters[0] == NULL ) {
		return(0);
	}

	/* Set up the conversion and go! */
	cvt->filter_index = 0;
	cvt->filters[0](cvt, cvt->src_format);
	return(0);
}

/* Adds a filter, which makes the sound `times` times longer, and `parts` times
   shorter.  The buffer of the caller must hold the sound after each of them. */
static int SDL_AddFilter(SDL_AudioCVT *cvt,
	void (SDLCALL *filter)(SDL_AudioCVT *cvt, Uint16 format), int times, int parts)
{
	/* The last filter has to be NULL */
	if ( cvt->filter_index >= (int)SDL_arraysize(cvt->filters)-1 ) {
		SDL_SetError("Unsupported sound rate");
		return(-1);
	}
	cvt->filters[cvt->filter_index++] = filter;
	cvt->len_ratio = cvt->len_ratio*times/parts;
	while ( cvt->len_mult < cvt->len_ratio ) {
		++cvt->len_mult;
	}
	return(0);
}

/* Adds the filters that change the rate of a sound with this many channels */
static int SDL_BuildRateCVT(SDL_AudioCVT *cvt, int channels, Uint32 src_rate, Uint32 dst_rate)
{
	void (SDLCALL *rate_cvt)(SDL_AudioCVT *cvt, Uint16 format);
	int lower = (src_rate > dst_rate);
	Uint32 hi_rate = lower ? src_rate : dst_rate;
	Uint32 lo_rate = lower ? dst_rate : src_rate;

	switch (channels) {
		/* twice each sample, like a mono sound that becomes stereo */
		case 1: rate_cvt = lower ? SDL_RateDIV2 : SDL_ConvertStereo; break;
		case 2: rate_cvt = lower ? SDL_RateDIV2_c2 : SDL_RateMUL2_c2; break;
		case 4: rate_cvt = lower ? SDL_RateDIV2_c4 : SDL_RateMUL2_c4; break;
		case 6: rate_cvt = lower ? SDL_RateDIV2_c6 : SDL_RateMUL2_c6; break;
		default: return(-1);
	}
	/* If hi_rate = lo_rate*2^x then conversion is easy.  Otherwise, punt and
	   hope the rate distortion isn't great: another ratio would give buffers of
	   a size that may not be acceptable for the audio driver. */
	for ( ; ((lo_rate*2)/100) <= (hi_rate/100); lo_rate *= 2 ) {
		if ( SDL_AddFilter(cvt, rate_cvt, lower ? 1 : 2, lower ? 2 : 1) < 0 ) {
			return(-1);
		}
	}
	return(0);
}

/* Adds the filters that change the number of channels of a sound */
static int SDL_BuildChannelCVT(SDL_AudioCVT *cvt, int from, int to)
{
	void (SDLCALL *channel_cvt)(SDL_AudioCVT *cvt, Uint16 format);
	int next;

	for ( ; from != to; from = next ) {
		/* A mono sound becomes stereo first, and becomes mono last */
		next = (from == 1 || (from > 2 && to == 1)) ? 2 : to;
		switch ((from<<8) | next) {
			case 0x102: channel_cvt = SDL_ConvertStereo; break;
			case 0x201: channel_cvt = SDL_ConvertMono; break;
			case 0x204: channel_cvt = SDL_ConvertSurround_4; break;
			case 0x206: channel_cvt = SDL_ConvertSurround; break;
			case 0x402: channel_cvt = SDL_ConvertQuad; break;
			case 0x406: channel_cvt = SDL_ConvertQuadSurround; break;
			case 0x602: channel_cvt = SDL_ConvertStrip; break;
			case 0x604: channel_cvt = SDL_ConvertStrip_2; break;
			default:
				SDL_SetError("Unsupported number of channels");
				return(-1);
		}
		if ( SDL_AddFilter(cvt, channel_cvt, next, from) < 0 ) {
			return(-1);
		}
	}
	return(0);
}

/* The filters only know samples of 8 and 16 bits: any other size would stop them
   with a division by zero, or make them loop for ever */
static int SDL_KnownFormat(Uint16 format)
{
	return((format & 0xFF) == 8 || (format & 0xFF) == 16);
}

/* Creates a set of audio filters to convert from one format to another. 
   Returns -1 if the format conversion is not supported, or 1 if the
   audio filter is set up.
*/
  
int SDL_BuildAudioCVT(SDL_AudioCVT *cvt,
	Uint16 src_format, Uint8 src_channels, int src_rate,
	Uint16 dst_format, Uint8 dst_channels, int dst_rate)
{
/*printf("Build format %04x->%04x, channels %u->%u, rate %d->%d\n",
		src_format, dst_format, src_channels, dst_channels, src_rate, dst_rate);*/
	/* Start off with no conversion necessary */
	cvt->needed = 0;
	cvt->filter_index = 0;
	cvt->filters[0] = NULL;
	cvt->len_mult = 1;
	cvt->len_ratio = 1.0;
	cvt->rate_incr = 0.0;

	if ( !SDL_KnownFormat(src_format) || !SDL_KnownFormat(dst_format) ) {
		SDL_SetError("Unsupported audio format");
		return(-1);
	}

	/* First filters:  A lower rate, which leaves less work to the others and
	   often avoids a larger buffer */
	if ( (src_rate/100) > (dst_rate/100) &&
	     SDL_BuildRateCVT(cvt, src_channels, src_rate, dst_rate) < 0 ) {
		return(-1);
	}

	/* Next filter:  Endian conversion from src to dst */
	if ( (src_format & 0x1000) != (dst_format & 0x1000)
	     && ((src_format & 0xff) == 16) && ((dst_format & 0xff) == 16)
	     && SDL_AddFilter(cvt, SDL_ConvertEndian, 1, 1) < 0 ) {
		return(-1);
	}
	
	/* Next filter:  Sign conversion -- signed/unsigned */
	if ( (src_format & 0x8000) != (dst_format & 0x8000)
	     && SDL_AddFilter(cvt, SDL_ConvertSign, 1, 1) < 0 ) {
		return(-1);
	}

	/* Next filter:  Convert 16 bit <--> 8 bit PCM */
	if ( (src_format & 0xFF) != (dst_format & 0xFF) ) {
		int added = 0;
		switch (dst_format&0x10FF) {
			case AUDIO_U8:
				added = SDL_AddFilter(cvt, SDL_Convert8, 1, 2);
				break;
			case AUDIO_U16LSB:
				added = SDL_AddFilter(cvt, SDL_Convert16LSB, 2, 1);
				break;
			case AUDIO_U16MSB:
				added = SDL_AddFilter(cvt, SDL_Convert16MSB, 2, 1);
				break;
		}
		if ( added < 0 ) {
			return(-1);
		}
	}

	/* Next filters:  Mono/Stereo conversion */
	if ( SDL_BuildChannelCVT(cvt, src_channels, dst_channels) < 0 ) {
		return(-1);
	}

	/* Last filters:  A higher rate */
	if ( (src_rate/100) < (dst_rate/100) &&
	     SDL_BuildRateCVT(cvt, dst_channels, src_rate, dst_rate) < 0 ) {
		return(-1);
	}

	/* Set up the filter information */
	if ( cvt->filter_index != 0 ) {
		cvt->needed = 1;
		cvt->src_format = src_format;
		cvt->dst_format = dst_format;
		cvt->len = 0;
		cvt->buf = NULL;
		cvt->filters[cvt->filter_index] = NULL;
	}
	return(cvt->needed);
}
