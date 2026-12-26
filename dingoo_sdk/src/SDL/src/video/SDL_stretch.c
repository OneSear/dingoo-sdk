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

/* This a stretch blit implementation based on ideas given to me by
   Tomasz Cejner - thanks! :)

   April 27, 2000 - Sam Lantinga
*/

#include "SDL_video.h"
#include "SDL_blit.h"

/* This isn't ready for general consumption yet - it should be folded
   into the general blitting mechanism.
*/

#if ((defined(_MFC_VER) && defined(_M_IX86)/* && !defined(_WIN32_WCE) still needed? */) || \
     defined(__WATCOMC__) || \
     (defined(__GNUC__) && defined(__i386__))) && SDL_ASSEMBLY_ROUTINES
/* There's a bug with gcc 4.4.1 and -O2 where srcp doesn't get the correct
 * value after the first scanline.  FIXME? */
/*#define USE_ASM_STRETCH*/
#endif

#ifdef USE_ASM_STRETCH

#ifdef HAVE_MPROTECT
#include <sys/types.h>
#include <sys/mman.h>
#endif
#ifdef __GNUC__
#define PAGE_ALIGNED __attribute__((__aligned__(4096)))
#else
#define PAGE_ALIGNED
#endif

#if defined(_M_IX86) || defined(i386)
#define PREFIX16	0x66
#define STORE_BYTE	0xAA
#define STORE_WORD	0xAB
#define LOAD_BYTE	0xAC
#define LOAD_WORD	0xAD
#define RETURN		0xC3
#else
#error Need assembly opcodes for this architecture
#endif

static unsigned char copy_row[4096] PAGE_ALIGNED;

static int generate_rowbytes(int src_w, int dst_w, int bpp)
{
	static struct {
		int bpp;
		int src_w;
		int dst_w;
		int status;
	} last;

	int i;
	int pos, inc;
	unsigned char *eip;
	unsigned char load, store;

	/* See if we need to regenerate the copy buffer */
	if ( (src_w == last.src_w) &&
	     (dst_w == last.dst_w) && (bpp == last.bpp) ) {
		return(last.status);
	}
	last.bpp = bpp;
	last.src_w = src_w;
	last.dst_w = dst_w;
	last.status = -1;

	switch (bpp) {
	    case 1:
		load = LOAD_BYTE;
		store = STORE_BYTE;
		break;
	    case 2:
	    case 4:
		load = LOAD_WORD;
		store = STORE_WORD;
		break;
	    default:
		SDL_SetError("ASM stretch of %d bytes isn't supported\n", bpp);
		return(-1);
	}
#ifdef HAVE_MPROTECT
	/* Make the code writeable */
	if ( mprotect(copy_row, sizeof(copy_row), PROT_READ|PROT_WRITE) < 0 ) {
		SDL_SetError("Couldn't make copy buffer writeable");
		return(-1);
	}
#endif
	pos = 0x10000;
	inc = (src_w << 16) / dst_w;
	eip = copy_row;
	for ( i=0; i<dst_w; ++i ) {
		while ( pos >= 0x10000L ) {
			if ( bpp == 2 ) {
				*eip++ = PREFIX16;
			}
			*eip++ = load;
			pos -= 0x10000L;
		}
		if ( bpp == 2 ) {
			*eip++ = PREFIX16;
		}
		*eip++ = store;
		pos += inc;
	}
	*eip++ = RETURN;

	/* Verify that we didn't overflow (too late!!!) */
	if ( eip > (copy_row+sizeof(copy_row)) ) {
		SDL_SetError("Copy buffer overflow");
		return(-1);
	}
#ifdef HAVE_MPROTECT
	/* Make the code executable but not writeable */
	if ( mprotect(copy_row, sizeof(copy_row), PROT_READ|PROT_EXEC) < 0 ) {
		SDL_SetError("Couldn't make copy buffer executable");
		return(-1);
	}
#endif
	last.status = 0;
	return(0);
}

#endif /* USE_ASM_STRETCH */

/* The pixel i of a row is the pixel (i * inc) >> 16 of the source */
#define DEFINE_COPY_ROW(name, type)			\
static void name(const type *src, int src_w, type *dst, int dst_w)	\
{							\
	Uint32 pos = 0, inc = (src_w << 16) / dst_w;	\
							\
	for ( ; dst_w>0; --dst_w ) {			\
		*dst++ = src[pos >> 16];		\
		pos += inc;				\
	}						\
}
typedef struct { Uint8 b[3]; } pixel24;
DEFINE_COPY_ROW(copy_row3, pixel24)
DEFINE_COPY_ROW(copy_row4, Uint32)

/* Copies the start of a row that is not in the source, and returns how many
   pixels. The ratios of the usual screens (160, 240 and 256 to 320) repeat a few
   pixels. The row of the source 'next' bytes further is read ahead. */
#define DEFINE_COPY_START(name, type)			\
static int name(const type *src, Uint32 inc, type *dst, int dst_w, int next)	\
{							\
	const type *from;				\
	type *start = dst, *end = dst + dst_w;		\
	Uint32 pos, a, b, c, d, e, f, g, h;		\
	Uint8 *line = (Uint8 *)(((uintptr_t)dst + DCACHE_LINE_SIZE-1) & -DCACHE_LINE_SIZE);	\
							\
	/* No need to read the lines of the cache that the row covers */	\
	for ( ; line+DCACHE_LINE_SIZE <= (Uint8 *)end; line+=DCACHE_LINE_SIZE )	\
		__dcache_line_prepare(line);		\
							\
	if ( inc == 0x8000 ) {				\
		for ( ; end-dst >= 8; src+=4, dst+=8 ) {	\
			__dcache_line_fetch((Uint8 *)src + next);	\
			a = src[0]; b = src[1]; c = src[2]; d = src[3];	\
			dst[0] = a; dst[1] = a; dst[2] = b; dst[3] = b;	\
			dst[4] = c; dst[5] = c; dst[6] = d; dst[7] = d;	\
		}					\
	} else if ( inc == 0xC000 ) {			\
		for ( ; end-dst >= 8; src+=6, dst+=8 ) {	\
			__dcache_line_fetch((Uint8 *)src + next);	\
			a = src[0]; b = src[1]; c = src[2];	\
			d = src[3]; e = src[4]; f = src[5];	\
			dst[0] = a; dst[1] = a; dst[2] = b; dst[3] = c;	\
			dst[4] = d; dst[5] = d; dst[6] = e; dst[7] = f;	\
		}					\
	} else if ( (inc == 0xCCCC) && (dst_w <= 0x4000) ) {	\
		/* A bit less than 4/5: the pixel 5*n is still 4*n-1 */	\
		for ( *dst++ = *src; end-dst >= 10; src+=8, dst+=10 ) {	\
			__dcache_line_fetch((Uint8 *)src + next);	\
			a = src[0]; b = src[1]; c = src[2]; d = src[3];	\
			e = src[4]; f = src[5]; g = src[6]; h = src[7];	\
			dst[0] = a; dst[1] = b; dst[2] = c; dst[3] = d; dst[4] = d;	\
			dst[5] = e; dst[6] = f; dst[7] = g; dst[8] = h; dst[9] = h;	\
		}					\
	} else {					\
		for ( pos=0; end-dst >= 4; dst+=4 ) {	\
			from = &src[pos >> 16]; pos += inc;	\
			__dcache_line_fetch((Uint8 *)from + next);	\
			a = *from;			\
			b = src[pos >> 16]; pos += inc;	\
			c = src[pos >> 16]; pos += inc;	\
			d = src[pos >> 16]; pos += inc;	\
			dst[0] = a; dst[1] = b; dst[2] = c; dst[3] = d;	\
		}					\
	}						\
	return(dst - start);				\
}
DEFINE_COPY_START(copy_start1, Uint8)
DEFINE_COPY_START(copy_start2, Uint16)

/* The small pixels are written by words. The processor is little endian. */
static void copy_row1(const Uint8 *src, int src_w, Uint8 *dst, int dst_w, int apart, int next)
{
	Uint32 pos, inc = (src_w << 16) / dst_w;
	int done = apart ? copy_start1(src, inc, dst, dst_w, next) : 0;

	pos = done * inc;
	dst += done;
	dst_w -= done;
	for ( ; dst_w>0 && ((uintptr_t)dst&3); --dst_w ) {
		*dst++ = src[pos >> 16];
		pos += inc;
	}
	for ( ; dst_w>=4; dst_w-=4 ) {
		Uint32 pixels;
		pixels = src[pos >> 16];
		pos += inc;
		pixels |= src[pos >> 16] << 8;
		pos += inc;
		pixels |= src[pos >> 16] << 16;
		pos += inc;
		pixels |= src[pos >> 16] << 24;
		pos += inc;
		*(Uint32 *)dst = pixels;
		dst += 4;
	}
	for ( ; dst_w>0; --dst_w ) {
		*dst++ = src[pos >> 16];
		pos += inc;
	}
}
static void copy_row2(const Uint16 *src, int src_w, Uint16 *dst, int dst_w, int apart, int next)
{
	Uint32 pixels, pos, inc = (src_w << 16) / dst_w;
	const Uint16 *end;
	int done = apart ? copy_start2(src, inc, dst, dst_w, next) : 0;

	pos = done * inc;
	dst += done;
	dst_w -= done;
	if ( ((uintptr_t)dst&2) && dst_w ) {
		*dst++ = src[pos >> 16];
		pos += inc;
		--dst_w;
	}
	end = dst + (dst_w&~1);
	if ( (inc == 0x8000) && (pos == 0) ) {	/* Twice as wide */
		for ( ; dst!=end; dst+=2 ) {
			pixels = *src++;
			*(Uint32 *)dst = pixels | (pixels << 16);
		}
	}
	for ( ; dst!=end; dst+=2 ) {
		pixels = src[pos >> 16];
		pos += inc;
		pixels |= src[pos >> 16] << 16;
		pos += inc;
		*(Uint32 *)dst = pixels;
	}
	if ( dst_w&1 ) {
		*dst = src[pos >> 16];
	}
}

/* Perform a stretch blit between two surfaces of the same format.
   NOTE:  This function is not safe to call from multiple threads!
*/
int SDL_SoftStretch(SDL_Surface *src, SDL_Rect *srcrect,
                    SDL_Surface *dst, SDL_Rect *dstrect)
{
	int src_locked;
	int dst_locked;
	int pos, inc;
	int dst_width;
	int dst_maxrow;
	int src_row, dst_row;
	Uint8 *srcp = NULL;
	Uint8 *dstp;
	SDL_Rect full_src;
	SDL_Rect full_dst;
#ifdef USE_ASM_STRETCH
	SDL_bool use_asm = SDL_TRUE;
#ifdef __GNUC__
	int u1, u2;
#endif
#endif /* USE_ASM_STRETCH */
	const int bpp = dst->format->BytesPerPixel;
	int same_row;
	int apart, next;

	if ( src->format->BitsPerPixel != dst->format->BitsPerPixel ) {
		SDL_SetError("Only works with same format surfaces");
		return(-1);
	}

	/* Verify the blit rectangles */
	if ( srcrect ) {
		if ( (srcrect->x < 0) || (srcrect->y < 0) ||
		     ((srcrect->x+srcrect->w) > src->w) ||
		     ((srcrect->y+srcrect->h) > src->h) ) {
			SDL_SetError("Invalid source blit rectangle");
			return(-1);
		}
	} else {
		full_src.x = 0;
		full_src.y = 0;
		full_src.w = src->w;
		full_src.h = src->h;
		srcrect = &full_src;
	}
	if ( dstrect ) {
		if ( (dstrect->x < 0) || (dstrect->y < 0) ||
		     ((dstrect->x+dstrect->w) > dst->w) ||
		     ((dstrect->y+dstrect->h) > dst->h) ) {
			SDL_SetError("Invalid destination blit rectangle");
			return(-1);
		}
	} else {
		full_dst.x = 0;
		full_dst.y = 0;
		full_dst.w = dst->w;
		full_dst.h = dst->h;
		dstrect = &full_dst;
	}

	/* Lock the destination if it's in hardware */
	dst_locked = 0;
	if ( SDL_MUSTLOCK(dst) ) {
		if ( SDL_LockSurface(dst) < 0 ) {
			SDL_SetError("Unable to lock destination surface");
			return(-1);
		}
		dst_locked = 1;
	}
	/* Lock the source if it's in hardware */
	src_locked = 0;
	if ( SDL_MUSTLOCK(src) ) {
		if ( SDL_LockSurface(src) < 0 ) {
			if ( dst_locked ) {
				SDL_UnlockSurface(dst);
			}
			SDL_SetError("Unable to lock source surface");
			return(-1);
		}
		src_locked = 1;
	}

	/* Nothing to do, and no division by zero below */
	if ( !srcrect->w || !srcrect->h || !dstrect->w || !dstrect->h ) {
		goto done;
	}

	/* Set up the data... */
	pos = 0x10000;
	inc = (srcrect->h << 16) / dstrect->h;
	src_row = srcrect->y;
	dst_row = dstrect->y;
	dst_width = dstrect->w*bpp;
	apart = __blocks_apart(src->pixels, src->h*src->pitch,
	                       dst->pixels, dst->h*dst->pitch);

#ifdef USE_ASM_STRETCH
	/* Write the opcodes for this stretch */
	if ( (bpp == 3) ||
	     (generate_rowbytes(srcrect->w, dstrect->w, bpp) < 0) ) {
		use_asm = SDL_FALSE;
	}
#endif

	/* Perform the stretch blit */
	for ( dst_maxrow = dst_row+dstrect->h; dst_row<dst_maxrow; ++dst_row ) {
		dstp = (Uint8 *)dst->pixels + (dst_row*dst->pitch)
		                            + (dstrect->x*bpp);
		same_row = 1;
		while ( pos >= 0x10000L ) {
			srcp = (Uint8 *)src->pixels + (src_row*src->pitch)
			                            + (srcrect->x*bpp);
			++src_row;
			pos -= 0x10000L;
			same_row = 0;
		}
		next = (pos+inc < 0x20000) ? 1 : (pos+inc) >> 16;
		if ( src_row+next > srcrect->y+srcrect->h ) {
			next = 0;
		}
		if ( same_row ) {
			SDL_memcpy(dstp, dstp - dst->pitch, dst_width);
		} else if ( srcrect->w == dstrect->w ) {
			SDL_memcpy(dstp, srcp, dst_width);
		} else
#ifdef USE_ASM_STRETCH
		if (use_asm) {
#ifdef __GNUC__
			__asm__ __volatile__ (
			"call *%4"
			: "=&D" (u1), "=&S" (u2)
			: "0" (dstp), "1" (srcp), "r" (copy_row)
			: "memory" );
#elif defined(_MSC_VER) || defined(__WATCOMC__)
		{ void *code = copy_row;
			__asm {
				push edi
				push esi
	
				mov edi, dstp
				mov esi, srcp
				call dword ptr code

				pop esi
				pop edi
			}
		}
#else
#error Need inline assembly for this compiler
#endif
		} else
#endif
		switch (bpp) {
		    case 1:
			copy_row1(srcp, srcrect->w, dstp, dstrect->w,
			          apart, next*src->pitch);
			break;
		    case 2:
			copy_row2((Uint16 *)srcp, srcrect->w,
			          (Uint16 *)dstp, dstrect->w,
			          apart, next*src->pitch);
			break;
		    case 3:
			copy_row3((pixel24 *)srcp, srcrect->w,
			          (pixel24 *)dstp, dstrect->w);
			break;
		    case 4:
			copy_row4((Uint32 *)srcp, srcrect->w,
			          (Uint32 *)dstp, dstrect->w);
			break;
		}
		pos += inc;
	}

done:
	/* We need to unlock the surfaces if they're locked */
	if ( dst_locked ) {
		SDL_UnlockSurface(dst);
	}
	if ( src_locked ) {
		SDL_UnlockSurface(src);
	}
	return(0);
}

