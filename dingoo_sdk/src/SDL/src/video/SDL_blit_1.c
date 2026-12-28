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

#include "SDL_video.h"
#include "SDL_blit.h"
#include "SDL_sysvideo.h"
#include "SDL_endian.h"
#include <dingoo/mxu.h>

/* Functions to blit from 8-bit surfaces to other surfaces */

static void Blit1to1(SDL_BlitInfo *info)
{
#ifndef USE_DUFFS_LOOP
	int c;
#endif
	int width, height;
	Uint8 *src, *map, *dst;
	int srcskip, dstskip;

	/* Set up some basic variables */
	width = info->d_width;
	height = info->d_height;
	src = info->s_pixels;
	srcskip = info->s_skip;
	dst = info->d_pixels;
	dstskip = info->d_skip;
	map = info->table;

	while ( height-- ) {
#ifdef USE_DUFFS_LOOP
		DUFFS_LOOP(
			{
			  *dst = map[*src];
			}
			dst++;
			src++;
		, width);
#else
		for ( c=width; c; --c ) {
		        *dst = map[*src];
			dst++;
			src++;
		}
#endif
		src += srcskip;
		dst += dstskip;
	}
}
/* This is now endian dependent */
#if ( SDL_BYTEORDER == SDL_LIL_ENDIAN )
#define HI	1
#define LO	0
#else /* ( SDL_BYTEORDER == SDL_BIG_ENDIAN ) */
#define HI	0
#define LO	1
#endif
/* Converts 4 pixels */
#define BLIT_1TO2_FOUR(dst, src, map)	\
do {					\
	Uint32 a = (src)[0];		\
	Uint32 b = (src)[1];		\
	Uint32 c = (src)[2];		\
	Uint32 d = (src)[3];		\
	a = (map)[a];			\
	b = (map)[b];			\
	c = (map)[c];			\
	d = (map)[d];			\
	(dst)[0] = a;			\
	(dst)[1] = b;			\
	(dst)[2] = c;			\
	(dst)[3] = d;			\
} while(0)

static void Blit1to2(SDL_BlitInfo *info)
{
	int width = info->d_width;
	int height = info->d_height;
	Uint8 *src = info->s_pixels;
	int srcskip = info->s_skip;
	Uint16 *dst = (Uint16 *)info->d_pixels;
	int dstskip = info->d_skip / 2;
	const Uint16 *map = (Uint16 *)info->table;
	/* Read the next row from memory while one is converted, if there is one */
	int srcnext = width + srcskip;
	int dstnext = width + dstskip;
	int apart = __blocks_apart(src, height * srcnext, dst, height * dstnext * 2);

	while ( height-- ) {
		int n = width;
		int head = (-(uintptr_t)dst & (DCACHE_LINE_SIZE - 1)) / 2;
		if ( !height )
			srcnext = dstnext = 0;
		if ( apart && n - head >= 16 ) {
			/* Whole cache lines: no need to read what they hold */
			for ( n -= head; head >= 4; head -= 4, src += 4, dst += 4 )
				BLIT_1TO2_FOUR(dst, src, map);
			for ( ; head > 0; --head )
				*dst++ = map[*src++];
			for ( ; n >= 16; n -= 16, src += 16, dst += 16 ) {
				__dcache_line_prepare(dst);
				__dcache_line_fetch(src + srcnext);
				BLIT_1TO2_FOUR(dst, src, map);
				BLIT_1TO2_FOUR(dst + 4, src + 4, map);
				BLIT_1TO2_FOUR(dst + 8, src + 8, map);
				BLIT_1TO2_FOUR(dst + 12, src + 12, map);
			}
		}
		if ( n )
			__dcache_line_fetch(dst + dstnext);
		for ( ; n >= 8; n -= 8, src += 8, dst += 8 ) {
			__dcache_line_fetch(src + srcnext + 7);
			BLIT_1TO2_FOUR(dst, src, map);
			__dcache_line_fetch(dst + dstnext + 7);
			BLIT_1TO2_FOUR(dst + 4, src + 4, map);
		}
		if ( apart && n >= 4 ) {
			BLIT_1TO2_FOUR(dst, src, map);
			n -= 4;
			src += 4;
			dst += 4;
		}
		for ( ; n > 0; --n )
			*dst++ = map[*src++];
		src += srcskip;
		dst += dstskip;
	}
}

#ifdef MPU_JZ4740
/*
 * The same with the MXU, see <dingoo/mxu.h>.  It needs the colors in another
 * table, which is not worth making for a small surface.
 */
static __attribute__((noinline)) void Convert1to2WithMXU(SDL_BlitInfo *info)
{
	int width = info->d_width;
	int height = info->d_height;
	Uint8 *src = info->s_pixels;
	int srcskip = info->s_skip;
	Uint16 *dst = (Uint16 *)info->d_pixels;
	int dstskip = info->d_skip / 2;
	const Uint16 *map = (Uint16 *)info->table;
	Uint32 space[256 + DCACHE_LINE_SIZE/4];
	Uint32 *colors = (Uint32 *)(((uintptr_t)space + DCACHE_LINE_SIZE-1) & ~(DCACHE_LINE_SIZE-1));

	_mxu_convert_colors(colors, map);
	while ( height-- ) {
		/* The pixels before the first whole cache line, then these lines, and
		   the pixels after them */
		int n = (-(uintptr_t)dst & (DCACHE_LINE_SIZE-1)) / 2;
		int rest = width - n;
		for ( ;; ) {
			for ( ; n >= 4; n -= 4, src += 4, dst += 4 )
				BLIT_1TO2_FOUR(dst, src, map);
			for ( ; n > 0; --n )
				*dst++ = map[*src++];
			if ( !rest )
				break;
			/* The next row is read from memory while one is converted */
			_mxu_convert_clut8(dst, src, rest / 16, height ? width + srcskip : 0, colors);
			src += rest & ~15;
			dst += rest & ~15;
			n = rest & 15;
			rest = 0;
		}
		src += srcskip;
		dst += dstskip;
	}
}

static void Blit1to2MXU(SDL_BlitInfo *info)
{
	int width = info->d_width;
	int height = info->d_height;

	if ( width < 32 || width * height < 4096 ||
	     !__blocks_apart(info->s_pixels, height * (width + info->s_skip),
			     info->d_pixels, height * (width*2 + info->d_skip)) ) {
		Blit1to2(info);
	} else {
		Convert1to2WithMXU(info);
	}
}
#endif

static void Blit1to3(SDL_BlitInfo *info)
{
#ifndef USE_DUFFS_LOOP
	int c;
#endif
	int o;
	int width, height;
	Uint8 *src, *map, *dst;
	int srcskip, dstskip;

	/* Set up some basic variables */
	width = info->d_width;
	height = info->d_height;
	src = info->s_pixels;
	srcskip = info->s_skip;
	dst = info->d_pixels;
	dstskip = info->d_skip;
	map = info->table;

	while ( height-- ) {
#ifdef USE_DUFFS_LOOP
		DUFFS_LOOP(
			{
				o = *src * 4;
				dst[0] = map[o++];
				dst[1] = map[o++];
				dst[2] = map[o++];
			}
			src++;
			dst += 3;
		, width);
#else
		for ( c=width; c; --c ) {
			o = *src * 4;
			dst[0] = map[o++];
			dst[1] = map[o++];
			dst[2] = map[o++];
			src++;
			dst += 3;
		}
#endif /* USE_DUFFS_LOOP */
		src += srcskip;
		dst += dstskip;
	}
}
static void Blit1to4(SDL_BlitInfo *info)
{
#ifndef USE_DUFFS_LOOP
	int c;
#endif
	int width, height;
	Uint8 *src;
	Uint32 *map, *dst;
	int srcskip, dstskip;

	/* Set up some basic variables */
	width = info->d_width;
	height = info->d_height;
	src = info->s_pixels;
	srcskip = info->s_skip;
	dst = (Uint32 *)info->d_pixels;
	dstskip = info->d_skip/4;
	map = (Uint32 *)info->table;

	while ( height-- ) {
#ifdef USE_DUFFS_LOOP
		DUFFS_LOOP(
			*dst++ = map[*src++];
		, width);
#else
		for ( c=width/4; c; --c ) {
			*dst++ = map[*src++];
			*dst++ = map[*src++];
			*dst++ = map[*src++];
			*dst++ = map[*src++];
		}
		switch ( width & 3 ) {
			case 3:
				*dst++ = map[*src++];
			case 2:
				*dst++ = map[*src++];
			case 1:
				*dst++ = map[*src++];
		}
#endif /* USE_DUFFS_LOOP */
		src += srcskip;
		dst += dstskip;
	}
}

static void Blit1to1Key(SDL_BlitInfo *info)
{
	int width = info->d_width;
	int height = info->d_height;
	Uint8 *src = info->s_pixels;
	int srcskip = info->s_skip;
	Uint8 *dst = info->d_pixels;
	int dstskip = info->d_skip;
	Uint8 *palmap = info->table;
	Uint32 ckey = info->src->colorkey;
        
	if ( palmap ) {
		while ( height-- ) {
			DUFFS_LOOP(
			{
				if ( *src != ckey ) {
				  *dst = palmap[*src];
				}
				dst++;
				src++;
			},
			width);
			src += srcskip;
			dst += dstskip;
		}
	} else {
		while ( height-- ) {
			DUFFS_LOOP(
			{
				if ( *src != ckey ) {
				  *dst = *src;
				}
				dst++;
				src++;
			},
			width);
			src += srcskip;
			dst += dstskip;
		}
	}
}

/* Converts 4 pixels, except those of the transparent color */
#define BLIT_1TO2_KEY_FOUR(dst, src, map, ckey)	\
do {						\
	Uint32 a = (src)[0];			\
	Uint32 b = (src)[1];			\
	Uint32 c = (src)[2];			\
	Uint32 d = (src)[3];			\
	Uint32 e = (map)[a];			\
	Uint32 f = (map)[b];			\
	Uint32 g = (map)[c];			\
	Uint32 h = (map)[d];			\
	STORE_KEYED((dst)[0], a, e, ckey);	\
	STORE_KEYED((dst)[1], b, f, ckey);	\
	STORE_KEYED((dst)[2], c, g, ckey);	\
	STORE_KEYED((dst)[3], d, h, ckey);	\
} while(0)

static void Blit1to2Key(SDL_BlitInfo *info)
{
	int width = info->d_width;
	int height = info->d_height;
	Uint8 *src = info->s_pixels;
	int srcskip = info->s_skip;
	Uint16 *dstp = (Uint16 *)info->d_pixels;
	int dstskip = info->d_skip / 2;
	const Uint16 *palmap = (Uint16 *)info->table;
	Uint32 ckey = info->src->colorkey;

	int srcnext = width + srcskip, dstnext = width + dstskip;
	while ( height-- ) {
		int n = width;
		if ( !height )
			srcnext = dstnext = 0;
		for ( ; n >= 8; n -= 8, src += 8, dstp += 8 ) {
			__dcache_line_fetch(src + srcnext);
			BLIT_1TO2_KEY_FOUR(dstp, src, palmap, ckey);
			__dcache_line_fetch(dstp + dstnext);
			BLIT_1TO2_KEY_FOUR(dstp + 4, src + 4, palmap, ckey);
		}
		for ( ; n > 0; --n, ++src, ++dstp ) {
			Uint32 a = *src;
			if ( a != ckey )
				*dstp = palmap[a];
		}
		src += srcskip;
		dstp += dstskip;
	}
}

static void Blit1to3Key(SDL_BlitInfo *info)
{
	int width = info->d_width;
	int height = info->d_height;
	Uint8 *src = info->s_pixels;
	int srcskip = info->s_skip;
	Uint8 *dst = info->d_pixels;
	int dstskip = info->d_skip;
	Uint8 *palmap = info->table;
	Uint32 ckey = info->src->colorkey;
	int o;

	while ( height-- ) {
		DUFFS_LOOP(
		{
			if ( *src != ckey ) {
				o = *src * 4;
				dst[0] = palmap[o++];
				dst[1] = palmap[o++];
				dst[2] = palmap[o++];
			}
			src++;
			dst += 3;
		},
		width);
		src += srcskip;
		dst += dstskip;
	}
}

static void Blit1to4Key(SDL_BlitInfo *info)
{
	int width = info->d_width;
	int height = info->d_height;
	Uint8 *src = info->s_pixels;
	int srcskip = info->s_skip;
	Uint32 *dstp = (Uint32 *)info->d_pixels;
	int dstskip = info->d_skip;
	Uint32 *palmap = (Uint32 *)info->table;
	Uint32 ckey = info->src->colorkey;

	/* Set up some basic variables */
	dstskip /= 4;

	while ( height-- ) {
		DUFFS_LOOP(
		{
			if ( *src != ckey ) {
				*dstp = palmap[*src];
			}
			src++;
			dstp++;
		},
		width);
		src += srcskip;
		dstp += dstskip;
	}
}

/* Blending with the alpha of the surface, with or without a transparent color */
static void Blit1toNAlphaKey(SDL_BlitInfo *info)
{
	int height = info->d_height;
	Uint8 *src = info->s_pixels;
	Uint8 *dst = info->d_pixels;
	SDL_PixelFormat *dstfmt = info->dst;
	int dstbpp = dstfmt->BytesPerPixel;
	const SDL_Color *srcpal	= info->src->palette->colors;
	const int A = info->src->alpha;
	const int dA = dstfmt->Amask ? SDL_ALPHA_OPAQUE : 0;
	/* No pixel has this one if there is no transparent color */
	Uint32 ckey = (info->aux_data != NULL) ? info->src->colorkey : 256;

	while ( height-- ) {
		int n;
		for ( n = info->d_width; n > 0; --n, ++src, dst += dstbpp ) {
			if ( *src != ckey ) {
				Uint32 pixel;
				int sR = srcpal[*src].r;
				int sG = srcpal[*src].g;
				int sB = srcpal[*src].b;
				int dR, dG, dB;
				DISEMBLE_RGB(dst, dstbpp, dstfmt,
							pixel, dR, dG, dB);
				ALPHA_BLEND(sR, sG, sB, A, dR, dG, dB);
				ASSEMBLE_RGBA(dst, dstbpp, dstfmt, dR, dG, dB, dA);
			}
		}
		src += info->s_skip;
		dst += info->d_skip;
	}
}

/* The same with an RGB 5-6-5 screen */
static void Blit1to565AlphaKey(SDL_BlitInfo *info)
{
	int width = info->d_width;
	int height = info->d_height;
	Uint8 *src = info->s_pixels;
	int srcskip = info->s_skip;
	Uint16 *dst = (Uint16 *)info->d_pixels;
	int dstskip = info->d_skip / 2;
	const Uint8 *srcpal = (Uint8 *)info->src->palette->colors;
	const Uint32 A = info->src->alpha;
	/* No pixel has this one if there is no transparent color */
	Uint32 ckey = (info->aux_data != NULL) ? info->src->colorkey : 256;

	while ( height-- ) {
		int n;
		for ( n = width; n > 0; --n, ++src, ++dst ) {
			Uint32 pixel = *src;
			if ( pixel != ckey ) {
				pixel = __word_at(srcpal, pixel);
				*dst = SDL_Blend565(pixel, *dst, A, 1);
			}
		}
		src += srcskip;
		dst += dstskip;
	}
}

static SDL_loblit one_blit[] = {
	NULL, Blit1to1, Blit1to2, Blit1to3, Blit1to4
};

static SDL_loblit one_blitkey[] = {
        NULL, Blit1to1Key, Blit1to2Key, Blit1to3Key, Blit1to4Key
};

SDL_loblit SDL_CalculateBlit1(SDL_Surface *surface, int blit_index)
{
	int which;
	SDL_PixelFormat *dstfmt;

	dstfmt = surface->map->dst->format;
	if ( dstfmt->BitsPerPixel < 8 ) {
		which = 0;
	} else {
		which = dstfmt->BytesPerPixel;
	}
	switch(blit_index) {
	case 0:			/* copy */
#ifdef MPU_JZ4740
	    if ( which == 2 && mxu_usable() ) {
		return Blit1to2MXU;
	    }
#endif
	    return one_blit[which];

	case 1:			/* colorkey */
	    return one_blitkey[which];

	case 2:			/* alpha */
	case 3:			/* alpha + colorkey */
	    surface->map->sw_data->aux_data = (blit_index == 3) ? surface : NULL;
	    if ( IS_RGB565(dstfmt) ) {
		return Blit1to565AlphaKey;
	    }
	    /* Supporting 8bpp->8bpp alpha is doable but requires lots of
	       tables which consume space and takes time to precompute,
	       so is better left to the user */
	    return which >= 2 ? Blit1toNAlphaKey : NULL;

	}
	return NULL;
}
