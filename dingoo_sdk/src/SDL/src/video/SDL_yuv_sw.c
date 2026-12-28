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

/* This is the software implementation of the YUV video overlay support */

/* This code was derived from code carrying the following copyright notices:

 * Copyright (c) 1995 The Regents of the University of California.
 * All rights reserved.
 * 
 * Permission to use, copy, modify, and distribute this software and its
 * documentation for any purpose, without fee, and without written agreement is
 * hereby granted, provided that the above copyright notice and the following
 * two paragraphs appear in all copies of this software.
 * 
 * IN NO EVENT SHALL THE UNIVERSITY OF CALIFORNIA BE LIABLE TO ANY PARTY FOR
 * DIRECT, INDIRECT, SPECIAL, INCIDENTAL, OR CONSEQUENTIAL DAMAGES ARISING OUT
 * OF THE USE OF THIS SOFTWARE AND ITS DOCUMENTATION, EVEN IF THE UNIVERSITY OF
 * CALIFORNIA HAS BEEN ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 * 
 * THE UNIVERSITY OF CALIFORNIA SPECIFICALLY DISCLAIMS ANY WARRANTIES,
 * INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY
 * AND FITNESS FOR A PARTICULAR PURPOSE.  THE SOFTWARE PROVIDED HEREUNDER IS
 * ON AN "AS IS" BASIS, AND THE UNIVERSITY OF CALIFORNIA HAS NO OBLIGATION TO
 * PROVIDE MAINTENANCE, SUPPORT, UPDATES, ENHANCEMENTS, OR MODIFICATIONS.

 * Copyright (c) 1995 Erik Corry
 * All rights reserved.
 * 
 * Permission to use, copy, modify, and distribute this software and its
 * documentation for any purpose, without fee, and without written agreement is
 * hereby granted, provided that the above copyright notice and the following
 * two paragraphs appear in all copies of this software.
 * 
 * IN NO EVENT SHALL ERIK CORRY BE LIABLE TO ANY PARTY FOR DIRECT, INDIRECT,
 * SPECIAL, INCIDENTAL, OR CONSEQUENTIAL DAMAGES ARISING OUT OF THE USE OF
 * THIS SOFTWARE AND ITS DOCUMENTATION, EVEN IF ERIK CORRY HAS BEEN ADVISED
 * OF THE POSSIBILITY OF SUCH DAMAGE.
 * 
 * ERIK CORRY SPECIFICALLY DISCLAIMS ANY WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A
 * PARTICULAR PURPOSE.  THE SOFTWARE PROVIDED HEREUNDER IS ON AN "AS IS"
 * BASIS, AND ERIK CORRY HAS NO OBLIGATION TO PROVIDE MAINTENANCE, SUPPORT,
 * UPDATES, ENHANCEMENTS, OR MODIFICATIONS.

 * Portions of this software Copyright (c) 1995 Brown University.
 * All rights reserved.
 * 
 * Permission to use, copy, modify, and distribute this software and its
 * documentation for any purpose, without fee, and without written agreement
 * is hereby granted, provided that the above copyright notice and the
 * following two paragraphs appear in all copies of this software.
 * 
 * IN NO EVENT SHALL BROWN UNIVERSITY BE LIABLE TO ANY PARTY FOR
 * DIRECT, INDIRECT, SPECIAL, INCIDENTAL, OR CONSEQUENTIAL DAMAGES ARISING OUT
 * OF THE USE OF THIS SOFTWARE AND ITS DOCUMENTATION, EVEN IF BROWN
 * UNIVERSITY HAS BEEN ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 * 
 * BROWN UNIVERSITY SPECIFICALLY DISCLAIMS ANY WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A
 * PARTICULAR PURPOSE.  THE SOFTWARE PROVIDED HEREUNDER IS ON AN "AS IS"
 * BASIS, AND BROWN UNIVERSITY HAS NO OBLIGATION TO PROVIDE MAINTENANCE,
 * SUPPORT, UPDATES, ENHANCEMENTS, OR MODIFICATIONS.
 */

#include <dingoo/cache.h>
#include <dingoo/mxu.h>

#include "SDL_video.h"
#include "SDL_stretch_c.h"
#include "SDL_yuvfuncs.h"
#include "SDL_yuv_sw_c.h"

/* The functions used to manipulate software video overlays */
static struct private_yuvhwfuncs sw_yuvfuncs = {
	SDL_LockYUV_SW,
	SDL_UnlockYUV_SW,
	SDL_DisplayYUV_SW,
	SDL_FreeYUV_SW
};

/* Each component of a pixel is read in its own table, at the luminance of
   the pixel plus what the chrominance adds to this component. For each value
   of Cr and Cb, this has the address of the value for a luminance of 0. The
   address for green is the sum of both. */
typedef struct {
	const Uint8 *red;	/* From Cr */
	const Uint8 *green;	/* From Cr */
	int green_cb;		/* From Cb, in bytes */
	const Uint8 *blue;	/* From Cb */
} yuv_chroma;

/* What to convert */
typedef struct {
	const Uint8 *lum;
	const Uint8 *cr;
	const Uint8 *cb;
	int rows;
	int cols;
	int pitch;	/* Of the luminance, in bytes */
	int planar;	/* 2x2 pixels share a color, instead of 2x1 */
	const Uint32 *mxu;	/* Table of the overlay for the MXU, or NULL */
} yuv_source;

/* RGB conversion lookup tables */
struct private_yuvhwdata {
	SDL_Surface *stretch;
	SDL_Surface *display;
	Uint8 *pixels;
	yuv_chroma *chroma;
	Uint8 *rgb_2_pix;
	Uint32 *mxu;
	void (*Display1X)(const yuv_chroma *chroma, const yuv_source *src,
	                  Uint8 *out, int pitch);
	void (*Display2X)(const yuv_chroma *chroma, const yuv_source *src,
	                  Uint8 *out, int pitch);

	/* These are just so we don't have to allocate them separately */
	Uint16 pitches[3];
	Uint8 *planes[3];
};


/* The colorspace conversion functions */

/* The planes follow each other, and so do their rows: this many bytes ahead,
   the next pixels are read from memory while others are converted. */
#define YUV_AHEAD	64

/* Finds the color that the next pixels share */
#define YUV_COLOR(cr, cb)						\
	do {								\
		const yuv_chroma *from_cr = &chroma[cr];		\
		const yuv_chroma *from_cb = &chroma[cb];		\
		red = from_cr->red;					\
		blue = from_cb->blue;					\
		green = from_cr->green + from_cb->green_cb;		\
	} while ( 0 )

/* The pixel with this color and this luminance */
#define YUV_PIXEL(l, type)						\
	(((const type *)red)[l] | ((const type *)green)[l] | ((const type *)blue)[l])

/* 16-bit pixels. YUV_4_PIXELS() converts block n of a planar overlay: a and
   b in a row, c and d below. YUV_2_PIXELS() converts block n of a packed one:
   a and b. A value read from memory can only be used 4 cycles later: this
   assembly does something else meanwhile, which the compiler hardly does. */
#if defined(__mips__)

#define YUV_4_PIXELS(n)							\
	do {								\
		Uint32 e, f, g, h, i, j, k, l, m;			\
		__asm__(						\
			"lbu	%4, %18(%15)\n\t"			\
			"lbu	%5, %18(%16)\n\t"			\
			"lbu	%8, %19(%13)\n\t"			\
			"lbu	%9, %20(%13)\n\t"			\
			"sll	%4, %4, 4\n\t"				\
			"sll	%5, %5, 4\n\t"				\
			"addu	%4, %4, %17\n\t"			\
			"addu	%5, %5, %17\n\t"			\
			"lw	%3, 0(%4)\n\t"				\
			"lw	%7, 4(%4)\n\t"				\
			"lw	%6, 8(%5)\n\t"				\
			"lw	%12, 12(%5)\n\t"			\
			"lbu	%10, %19(%14)\n\t"			\
			"lbu	%11, %20(%14)\n\t"			\
			"addu	%7, %7, %6\n\t"				\
			"sll	%8, %8, 1\n\t"				\
			"sll	%9, %9, 1\n\t"				\
			"sll	%10, %10, 1\n\t"			\
			"sll	%11, %11, 1\n\t"			\
			"addu	%0, %3, %8\n\t"				\
			"addu	%1, %3, %9\n\t"				\
			"addu	%2, %3, %10\n\t"			\
			"addu	%3, %3, %11\n\t"			\
			"lhu	%0, 0(%0)\n\t"				\
			"lhu	%1, 0(%1)\n\t"				\
			"lhu	%2, 0(%2)\n\t"				\
			"lhu	%3, 0(%3)\n\t"				\
			"addu	%4, %7, %8\n\t"				\
			"addu	%5, %7, %9\n\t"				\
			"addu	%6, %7, %10\n\t"			\
			"addu	%7, %7, %11\n\t"			\
			"lhu	%4, 0(%4)\n\t"				\
			"lhu	%5, 0(%5)\n\t"				\
			"lhu	%6, 0(%6)\n\t"				\
			"lhu	%7, 0(%7)\n\t"				\
			"addu	%8, %12, %8\n\t"			\
			"addu	%9, %12, %9\n\t"			\
			"addu	%10, %12, %10\n\t"			\
			"addu	%11, %12, %11\n\t"			\
			"lhu	%8, 0(%8)\n\t"				\
			"lhu	%9, 0(%9)\n\t"				\
			"lhu	%10, 0(%10)\n\t"			\
			"lhu	%11, 0(%11)\n\t"			\
			"or	%0, %0, %4\n\t"				\
			"or	%1, %1, %5\n\t"				\
			"or	%2, %2, %6\n\t"				\
			"or	%3, %3, %7\n\t"				\
			"or	%0, %0, %8\n\t"				\
			"or	%1, %1, %9\n\t"				\
			"or	%2, %2, %10\n\t"			\
			"or	%3, %3, %11"				\
			: "=&r"(a), "=&r"(b), "=&r"(c), "=&r"(d),	\
			  "=&r"(e), "=&r"(f), "=&r"(g), "=&r"(h),	\
			  "=&r"(i), "=&r"(j), "=&r"(k), "=&r"(l), "=&r"(m) \
			: "r"(lum), "r"(lum2), "r"(cr), "r"(cb), "r"(chroma), \
			  "i"(n), "i"(2*(n)), "i"(2*(n)+1)		\
			: "memory");					\
	} while ( 0 )

#define YUV_2_PIXELS(n)							\
	do {								\
		Uint32 e, f, g, h, i, j;				\
		__asm__(						\
			"lbu	%2, %12(%9)\n\t"			\
			"lbu	%3, %12(%10)\n\t"			\
			"lbu	%6, %12(%8)\n\t"			\
			"lbu	%7, %13(%8)\n\t"			\
			"sll	%2, %2, 4\n\t"				\
			"sll	%3, %3, 4\n\t"				\
			"addu	%2, %2, %11\n\t"			\
			"addu	%3, %3, %11\n\t"			\
			"lw	%0, 0(%2)\n\t"				\
			"lw	%4, 4(%2)\n\t"				\
			"lw	%2, 8(%3)\n\t"				\
			"lw	%5, 12(%3)\n\t"				\
			"sll	%6, %6, 1\n\t"				\
			"sll	%7, %7, 1\n\t"				\
			"addu	%4, %4, %2\n\t"				\
			"addu	%1, %0, %7\n\t"				\
			"addu	%0, %0, %6\n\t"				\
			"lhu	%1, 0(%1)\n\t"				\
			"lhu	%0, 0(%0)\n\t"				\
			"addu	%2, %4, %7\n\t"				\
			"addu	%4, %4, %6\n\t"				\
			"lhu	%2, 0(%2)\n\t"				\
			"lhu	%4, 0(%4)\n\t"				\
			"addu	%3, %5, %7\n\t"				\
			"addu	%5, %5, %6\n\t"				\
			"lhu	%3, 0(%3)\n\t"				\
			"lhu	%5, 0(%5)\n\t"				\
			"or	%1, %1, %2\n\t"				\
			"or	%0, %0, %4\n\t"				\
			"or	%1, %1, %3\n\t"				\
			"or	%0, %0, %5"				\
			: "=&r"(a), "=&r"(b), "=&r"(e), "=&r"(f),	\
			  "=&r"(g), "=&r"(h), "=&r"(i), "=&r"(j)	\
			: "r"(lum), "r"(cr), "r"(cb), "r"(chroma),	\
			  "i"(4*(n)), "i"(4*(n)+2)			\
			: "memory");					\
	} while ( 0 )

#else

#define YUV_4_PIXELS(n)							\
	do {								\
		const Uint8 *red, *green, *blue;			\
		YUV_COLOR(cr[n], cb[n]);				\
		a = YUV_PIXEL(lum[2*(n)], Uint16);			\
		b = YUV_PIXEL(lum[2*(n)+1], Uint16);			\
		c = YUV_PIXEL(lum2[2*(n)], Uint16);			\
		d = YUV_PIXEL(lum2[2*(n)+1], Uint16);			\
	} while ( 0 )

#define YUV_2_PIXELS(n)							\
	do {								\
		const Uint8 *red, *green, *blue;			\
		YUV_COLOR(cr[4*(n)], cb[4*(n)]);			\
		a = YUV_PIXEL(lum[4*(n)], Uint16);			\
		b = YUV_PIXEL(lum[4*(n)+2], Uint16);			\
	} while ( 0 )

#endif

/* All the pixels of a row are about to be written: the cache lines that it
   covers entirely do not have to be read from memory. */
static __inline__ void YUV_PrepareRow(void *row, int bytes)
{
	int head = (int)(-(uintptr_t)row & (DCACHE_LINE_SIZE - 1));
	Uint8 *line = (Uint8 *)row + head;

	for ( bytes -= head; bytes >= DCACHE_LINE_SIZE; bytes -= DCACHE_LINE_SIZE ) {
		__dcache_line_prepare(line);
		line += DCACHE_LINE_SIZE;
	}
}

/* The same for the next 'bytes' of a row only, with 'left' bytes to write in all:
   preparing all the lines at once waits for the ones that they replace to be
   written, one after the other. */
static __inline__ void YUV_PrepareLine(void *row, int bytes, int left)
{
	int head = (int)(-(uintptr_t)row & (DCACHE_LINE_SIZE - 1));

	if ( head < bytes && left - head >= DCACHE_LINE_SIZE )
		__dcache_line_prepare((Uint8 *)row + head);
}

#if defined(MPU_JZ4740) && !defined(NO_MXU)
/* See SDL_yuv_mxu.S */
extern void SDL_ConvertYUVRowsMXU(Uint16 *row1, Uint16 *row2,
                                  const Uint8 *lum, const Uint8 *lum2,
                                  const Uint8 *cr, const Uint8 *cb,
                                  int blocks, const Uint32 *chroma);
#endif

static void Color16DitherYV12Mod1X(const yuv_chroma *chroma,
                                   const yuv_source *src, Uint8 *out, int pitch)
{
	const Uint8 *lum = src->lum;
	const Uint8 *cr = src->cr;
	const Uint8 *cb = src->cb;
	int cols = src->cols/2;
	int x, y;

	for ( y = src->rows/2; y > 0; --y ) {
		const Uint8 *lum2 = lum + src->pitch;
		Uint16 *row1 = (Uint16 *)out;
		Uint16 *row2 = (Uint16 *)(out + pitch);
		Uint32 a, b, c, d;

#define YUV_BLOCK(n)							\
		YUV_4_PIXELS(n);					\
		row1[2*(n)] = a;					\
		row1[2*(n)+1] = b;					\
		row2[2*(n)] = c;					\
		row2[2*(n)+1] = d

		x = cols;
#if defined(MPU_JZ4740) && !defined(NO_MXU)
		if ( (x >= 8) && src->mxu &&
		     ((((uintptr_t)lum | (uintptr_t)lum2 | (uintptr_t)row1 | (uintptr_t)row2) & 3) == 0) ) {
			SDL_ConvertYUVRowsMXU(row1, row2, lum, lum2, cr, cb, x/8, src->mxu);
			x &= ~7;
			lum += 2*x;
			lum2 += 2*x;
			cr += x;
			cb += x;
			row1 += 2*x;
			row2 += 2*x;
			x = cols - x;
		}
#endif
		YUV_PrepareRow(row1, 4*x);
		YUV_PrepareRow(row2, 4*x);
		for ( ; x >= 4; x -= 4 ) {
			__dcache_line_fetch(lum + YUV_AHEAD);
			YUV_BLOCK(0);
			__dcache_line_fetch(lum2 + YUV_AHEAD);
			YUV_BLOCK(1);
			__dcache_line_fetch(cr + YUV_AHEAD);
			YUV_BLOCK(2);
			__dcache_line_fetch(cb + YUV_AHEAD);
			YUV_BLOCK(3);
			lum += 8;
			lum2 += 8;
			cr += 4;
			cb += 4;
			row1 += 8;
			row2 += 8;
		}
		for ( ; x > 0; --x ) {
			YUV_BLOCK(0);
			lum += 2;
			lum2 += 2;
			++cr;
			++cb;
			row1 += 2;
			row2 += 2;
		}
#undef YUV_BLOCK
		lum += 2*(src->pitch - cols);
		out += 2*pitch;
	}
}

/* The same, twice as large */
static void Color16DitherYV12Mod2X(const yuv_chroma *chroma,
                                   const yuv_source *src, Uint8 *out, int pitch)
{
	const Uint8 *lum = src->lum;
	const Uint8 *cr = src->cr;
	const Uint8 *cb = src->cb;
	int cols = src->cols/2;
	int x, y;

	for ( y = src->rows/2; y > 0; --y ) {
		const Uint8 *lum2 = lum + src->pitch;
		Uint16 *row1 = (Uint16 *)out;
		Uint16 *row2 = (Uint16 *)(out + pitch);
		Uint16 *row3 = (Uint16 *)(out + 2*pitch);
		Uint16 *row4 = (Uint16 *)(out + 3*pitch);
		Uint32 a, b, c, d;

#define YUV_BLOCK(n)							\
		YUV_4_PIXELS(n);					\
		row1[4*(n)] = a;					\
		row1[4*(n)+1] = a;					\
		row1[4*(n)+2] = b;					\
		row1[4*(n)+3] = b;					\
		row2[4*(n)] = a;					\
		row2[4*(n)+1] = a;					\
		row2[4*(n)+2] = b;					\
		row2[4*(n)+3] = b;					\
		row3[4*(n)] = c;					\
		row3[4*(n)+1] = c;					\
		row3[4*(n)+2] = d;					\
		row3[4*(n)+3] = d;					\
		row4[4*(n)] = c;					\
		row4[4*(n)+1] = c;					\
		row4[4*(n)+2] = d;					\
		row4[4*(n)+3] = d

		for ( x = cols; x >= 4; x -= 4 ) {
			YUV_PrepareLine(row1, 32, 8*x);
			YUV_PrepareLine(row2, 32, 8*x);
			YUV_PrepareLine(row3, 32, 8*x);
			YUV_PrepareLine(row4, 32, 8*x);
			__dcache_line_fetch(lum + YUV_AHEAD);
			YUV_BLOCK(0);
			__dcache_line_fetch(lum2 + YUV_AHEAD);
			YUV_BLOCK(1);
			__dcache_line_fetch(cr + YUV_AHEAD);
			YUV_BLOCK(2);
			__dcache_line_fetch(cb + YUV_AHEAD);
			YUV_BLOCK(3);
			lum += 8;
			lum2 += 8;
			cr += 4;
			cb += 4;
			row1 += 16;
			row2 += 16;
			row3 += 16;
			row4 += 16;
		}
		for ( ; x > 0; --x ) {
			YUV_BLOCK(0);
			lum += 2;
			lum2 += 2;
			++cr;
			++cb;
			row1 += 4;
			row2 += 4;
			row3 += 4;
			row4 += 4;
		}
#undef YUV_BLOCK
		lum += 2*(src->pitch - cols);
		out += 4*pitch;
	}
}

static void Color16DitherYUY2Mod1X(const yuv_chroma *chroma,
                                   const yuv_source *src, Uint8 *out, int pitch)
{
	const Uint8 *lum = src->lum;
	const Uint8 *cr = src->cr;
	const Uint8 *cb = src->cb;
	int cols = src->cols/2;
	int skip = src->pitch - 4*cols;
	int x, y;

	for ( y = src->rows; y > 0; --y ) {
		Uint16 *row = (Uint16 *)out;
		Uint32 a, b;

#define YUV_BLOCK(n)							\
		YUV_2_PIXELS(n);					\
		row[2*(n)] = a;						\
		row[2*(n)+1] = b

		YUV_PrepareRow(row, 4*cols);
		for ( x = cols; x >= 4; x -= 4 ) {
			__dcache_line_fetch(lum + YUV_AHEAD);
			YUV_BLOCK(0);
			YUV_BLOCK(1);
			YUV_BLOCK(2);
			YUV_BLOCK(3);
			lum += 16;
			cr += 16;
			cb += 16;
			row += 8;
		}
		for ( ; x > 0; --x ) {
			YUV_BLOCK(0);
			lum += 4;
			cr += 4;
			cb += 4;
			row += 2;
		}
#undef YUV_BLOCK
		lum += skip;
		cr += skip;
		cb += skip;
		out += pitch;
	}
}

/* The same, twice as large */
static void Color16DitherYUY2Mod2X(const yuv_chroma *chroma,
                                   const yuv_source *src, Uint8 *out, int pitch)
{
	const Uint8 *lum = src->lum;
	const Uint8 *cr = src->cr;
	const Uint8 *cb = src->cb;
	int cols = src->cols/2;
	int skip = src->pitch - 4*cols;
	int x, y;

	for ( y = src->rows; y > 0; --y ) {
		Uint16 *row1 = (Uint16 *)out;
		Uint16 *row2 = (Uint16 *)(out + pitch);
		Uint32 a, b;

#define YUV_BLOCK(n)							\
		YUV_2_PIXELS(n);					\
		row1[4*(n)] = a;					\
		row1[4*(n)+1] = a;					\
		row1[4*(n)+2] = b;					\
		row1[4*(n)+3] = b;					\
		row2[4*(n)] = a;					\
		row2[4*(n)+1] = a;					\
		row2[4*(n)+2] = b;					\
		row2[4*(n)+3] = b

		for ( x = cols; x >= 4; x -= 4 ) {
			YUV_PrepareLine(row1, 32, 8*x);
			YUV_PrepareLine(row2, 32, 8*x);
			__dcache_line_fetch(lum + YUV_AHEAD);
			YUV_BLOCK(0);
			YUV_BLOCK(1);
			YUV_BLOCK(2);
			YUV_BLOCK(3);
			lum += 16;
			cr += 16;
			cb += 16;
			row1 += 16;
			row2 += 16;
		}
		for ( ; x > 0; --x ) {
			YUV_BLOCK(0);
			lum += 4;
			cr += 4;
			cb += 4;
			row1 += 4;
			row2 += 4;
		}
#undef YUV_BLOCK
		lum += skip;
		cr += skip;
		cb += skip;
		out += 2*pitch;
	}
}

/* Pixels of 3 or 4 bytes, for both kinds of overlays */
static __inline__ void YUV_Put(Uint8 *out, Uint32 pixel, const int bytes)
{
	if ( bytes == 4 ) {
		*(Uint32 *)out = pixel;
	} else {
		out[0] = (Uint8)pixel;
		out[1] = (Uint8)(pixel >> 8);
		out[2] = (Uint8)(pixel >> 16);
	}
}
static __inline__ __attribute__((always_inline))
void ColorDither(const yuv_chroma *chroma, const yuv_source *src, Uint8 *out,
                 int pitch, const int bytes, const int scale)
{
	const Uint8 *lum = src->lum;
	const Uint8 *cr = src->cr;
	const Uint8 *cb = src->cb;
	int lum_step = src->planar ? 1 : 2;
	int color_step = src->planar ? 1 : 4;
	int cols = src->cols/2;
	int rows = src->planar ? (src->rows & ~1) : src->rows;
	int x, y;

	for ( y = 0; y < rows; ++y ) {
		Uint8 *row = out;

		YUV_PrepareRow(row, 2*scale*bytes*cols);
		for ( x = cols; x > 0; --x ) {
			const Uint8 *red, *green, *blue;
			Uint32 a, b;

			YUV_COLOR(*cr, *cb);
			a = lum[0];
			b = lum[lum_step];
			a = YUV_PIXEL(a, Uint32);
			b = YUV_PIXEL(b, Uint32);
			YUV_Put(row, a, bytes);
			YUV_Put(row + scale*bytes, b, bytes);
			if ( scale == 2 ) {
				YUV_Put(row + bytes, a, bytes);
				YUV_Put(row + 3*bytes, b, bytes);
			}
			lum += 2*lum_step;
			cr += color_step;
			cb += color_step;
			row += 2*scale*bytes;
		}
		lum += src->pitch - 2*lum_step*cols;
		if ( ! src->planar ) {
			cr += src->pitch - 4*cols;
			cb += src->pitch - 4*cols;
		} else if ( (y & 1) == 0 ) {	/* The next row has the same colors */
			cr -= cols;
			cb -= cols;
		}
		if ( scale == 2 ) {
			SDL_memcpy(out + pitch, out, 4*bytes*cols);
			out += pitch;
		}
		out += pitch;
	}
}
static void Color24DitherMod1X(const yuv_chroma *chroma, const yuv_source *src,
                               Uint8 *out, int pitch)
{
	ColorDither(chroma, src, out, pitch, 3, 1);
}
static void Color24DitherMod2X(const yuv_chroma *chroma, const yuv_source *src,
                               Uint8 *out, int pitch)
{
	ColorDither(chroma, src, out, pitch, 3, 2);
}
static void Color32DitherMod1X(const yuv_chroma *chroma, const yuv_source *src,
                               Uint8 *out, int pitch)
{
	ColorDither(chroma, src, out, pitch, 4, 1);
}
static void Color32DitherMod2X(const yuv_chroma *chroma, const yuv_source *src,
                               Uint8 *out, int pitch)
{
	ColorDither(chroma, src, out, pitch, 4, 2);
}

/*
 * How many 1 bits are there in the Uint32.
 * Low performance, do not call often.
 */
static int number_of_bits_set( Uint32 a )
{
    if(!a) return 0;
    if(a & 1) return 1 + number_of_bits_set(a >> 1);
    return(number_of_bits_set(a >> 1));
}

/*
 * How many 0 bits are there at least significant end of Uint32.
 * Low performance, do not call often.
 */
static int free_bits_at_bottom( Uint32 a )
{
      /* assume char is 8 bits */
    if(!a) return sizeof(Uint32) * 8;
    if(((Sint32)a) & 1l) return 0;
    return 1 + free_bits_at_bottom ( a >> 1);
}

/* The value of a component in a pixel, for each luminance from -256 to 511.
   Pixels are made of 2, 3 or 4 bytes, and values of 2 or 4. */
static void fill_table( Uint8 *table, int bytes, Uint32 mask )
{
	int loss = 8 - number_of_bits_set(mask);
	int shift = free_bits_at_bottom(mask);
	int i;

	for ( i=-256; i<512; ++i ) {
		int value = (i < 0) ? 0 : (i > 255) ? 255 : i;
		Uint32 pixel = (Uint32)(value >> loss) << shift;

		if ( bytes == 2 ) {
			((Uint16 *)table)[256+i] = pixel;
		} else {
			((Uint32 *)table)[256+i] = pixel;
		}
	}
}

SDL_Overlay *SDL_CreateYUV_SW(_THIS, int width, int height, Uint32 format, SDL_Surface *display)
{
	SDL_Overlay *overlay;
	struct private_yuvhwdata *swdata;
	Uint8 *r_2_pix;
	Uint8 *g_2_pix;
	Uint8 *b_2_pix;
	int size;
	int i;

	/* Only RGB packed pixel conversion supported */
	if ( (display->format->BytesPerPixel != 2) &&
	     (display->format->BytesPerPixel != 3) &&
	     (display->format->BytesPerPixel != 4) ) {
		SDL_SetError("Can't use YUV data on non 16/24/32 bit surfaces");
		return(NULL);
	}

	/* Verify that we support the format */
	switch (format) {
	    case SDL_YV12_OVERLAY:
	    case SDL_IYUV_OVERLAY:
	    case SDL_YUY2_OVERLAY:
	    case SDL_UYVY_OVERLAY:
	    case SDL_YVYU_OVERLAY:
		break;
	    default:
		SDL_SetError("Unsupported YUV format");
		return(NULL);
	}

	/* Create the overlay structure */
	overlay = (SDL_Overlay *)SDL_malloc(sizeof *overlay);
	if ( overlay == NULL ) {
		SDL_OutOfMemory();
		return(NULL);
	}
	SDL_memset(overlay, 0, (sizeof *overlay));

	/* Fill in the basic members */
	overlay->format = format;
	overlay->w = width;
	overlay->h = height;

	/* Set up the YUV surface function structure */
	overlay->hwfuncs = &sw_yuvfuncs;

	/* Create the pixel data and lookup tables */
	swdata = (struct private_yuvhwdata *)SDL_malloc(sizeof *swdata);
	overlay->hwdata = swdata;
	if ( swdata == NULL ) {
		SDL_OutOfMemory();
		SDL_FreeYUVOverlay(overlay);
		return(NULL);
	}
	swdata->stretch = NULL;
	swdata->display = display;
	swdata->mxu = NULL;
	size = (display->format->BytesPerPixel == 2) ? 2 : 4;
	swdata->pixels = (Uint8 *) SDL_malloc(width*height*2 + YUV_AHEAD);
	swdata->chroma = (yuv_chroma *)SDL_malloc(256*sizeof(yuv_chroma));
	swdata->rgb_2_pix = (Uint8 *)SDL_malloc(3*768*size);
	if ( ! swdata->pixels || ! swdata->chroma || ! swdata->rgb_2_pix ) {
		SDL_OutOfMemory();
		SDL_FreeYUVOverlay(overlay);
		return(NULL);
	}

	/* Generate the tables for the display surface */
	r_2_pix = &swdata->rgb_2_pix[0*768*size];
	g_2_pix = &swdata->rgb_2_pix[1*768*size];
	b_2_pix = &swdata->rgb_2_pix[2*768*size];
	fill_table(r_2_pix, size, display->format->Rmask);
	fill_table(g_2_pix, size, display->format->Gmask);
	fill_table(b_2_pix, size, display->format->Bmask);
	for ( i=0; i<256; ++i ) {
		/* Gamma correction (luminescence table) and chroma correction
		   would be done here.  See the Berkeley mpeg_play sources.
		*/
		int c = i - 128;

		swdata->chroma[i].red = r_2_pix + size*(256 + (419*c)/299);
		swdata->chroma[i].green = g_2_pix + size*(256 - (299*c)/419);
		swdata->chroma[i].green_cb = -size*((114*c)/331);
		swdata->chroma[i].blue = b_2_pix + size*(256 + (587*c)/331);
	}

#ifdef MPU_JZ4740
	/* What each value of Cr, then of Cb, adds to two components.  Without
	   this table, the display does without the MXU. */
	if ( (format == SDL_YV12_OVERLAY || format == SDL_IYUV_OVERLAY) &&
	     (display->format->Rmask == 0xF800) && (display->format->Gmask == 0x07E0) &&
	     (display->format->Bmask == 0x001F) && mxu_usable() ) {
		swdata->mxu = (Uint32 *)SDL_malloc(2*256*sizeof(Uint32));
	}
	for ( i=0; swdata->mxu && (i<256); ++i ) {
		int c = i - 128;

		swdata->mxu[i] = ((Uint32)((419*c)/299) << 16) | (Uint16)-((299*c)/419);
		swdata->mxu[256+i] = ((Uint32)-((114*c)/331) << 16) | (Uint16)((587*c)/331);
	}
#endif

	/* You have chosen wisely... */
	if ( display->format->BytesPerPixel == 2 ) {
		if ( format == SDL_YV12_OVERLAY || format == SDL_IYUV_OVERLAY ) {
			swdata->Display1X = Color16DitherYV12Mod1X;
			swdata->Display2X = Color16DitherYV12Mod2X;
		} else {
			swdata->Display1X = Color16DitherYUY2Mod1X;
			swdata->Display2X = Color16DitherYUY2Mod2X;
		}
	} else if ( display->format->BytesPerPixel == 3 ) {
		swdata->Display1X = Color24DitherMod1X;
		swdata->Display2X = Color24DitherMod2X;
	} else {
		swdata->Display1X = Color32DitherMod1X;
		swdata->Display2X = Color32DitherMod2X;
	}

	/* Find the pitch and offset values for the overlay */
	overlay->pitches = swdata->pitches;
	overlay->pixels = swdata->planes;
	switch (format) {
	    case SDL_YV12_OVERLAY:
	    case SDL_IYUV_OVERLAY:
		overlay->pitches[0] = overlay->w;
		overlay->pitches[1] = overlay->pitches[0] / 2;
		overlay->pitches[2] = overlay->pitches[0] / 2;
	        overlay->pixels[0] = swdata->pixels;
	        overlay->pixels[1] = overlay->pixels[0] +
		                     overlay->pitches[0] * overlay->h;
	        overlay->pixels[2] = overlay->pixels[1] +
		                     overlay->pitches[1] * overlay->h / 2;
		overlay->planes = 3;
		break;
	    case SDL_YUY2_OVERLAY:
	    case SDL_UYVY_OVERLAY:
	    case SDL_YVYU_OVERLAY:
		overlay->pitches[0] = overlay->w*2;
	        overlay->pixels[0] = swdata->pixels;
		overlay->planes = 1;
		break;
	    default:
		/* We should never get here (caught above) */
		break;
	}

	/* We're all done.. */
	return(overlay);
}

int SDL_LockYUV_SW(_THIS, SDL_Overlay *overlay)
{
	return(0);
}

void SDL_UnlockYUV_SW(_THIS, SDL_Overlay *overlay)
{
	return;
}

int SDL_DisplayYUV_SW(_THIS, SDL_Overlay *overlay, SDL_Rect *src, SDL_Rect *dst)
{
	struct private_yuvhwdata *swdata;
	int stretch;
	int scale_2x;
	SDL_Surface *display;
	yuv_source source;
	Uint8 *dstp;

	swdata = overlay->hwdata;
	stretch = 0;
	scale_2x = 0;
	if ( src->x || src->y || src->w < overlay->w || src->h < overlay->h ) {
		/* The source rectangle has been clipped.
		   Using a scratch surface is easier than adding clipped
		   source support to all the blitters, plus that would
		   slow them down in the general unclipped case.
		*/
		stretch = 1;
	} else if ( (src->w != dst->w) || (src->h != dst->h) ) {
		if ( (dst->w == 2*src->w) &&
		     (dst->h == 2*src->h) ) {
			scale_2x = 1;
		} else {
			stretch = 1;
		}
	}
	if ( stretch ) {
		if ( ! swdata->stretch ) {
			display = swdata->display;
			swdata->stretch = SDL_CreateRGBSurface(
				SDL_SWSURFACE,
				overlay->w, overlay->h,
				display->format->BitsPerPixel,
				display->format->Rmask,
				display->format->Gmask,
				display->format->Bmask, 0);
			if ( ! swdata->stretch ) {
				return(-1);
			}
		}
		display = swdata->stretch;
	} else {
		display = swdata->display;
	}
	source.rows = overlay->h;
	source.cols = overlay->w;
	source.pitch = overlay->pitches[0];
	source.planar = 0;
	source.mxu = swdata->mxu;
	source.lum = overlay->pixels[0];
	switch (overlay->format) {
	    case SDL_YV12_OVERLAY:
		source.planar = 1;
		source.cr = overlay->pixels[1];
		source.cb = overlay->pixels[2];
		break;
	    case SDL_IYUV_OVERLAY:
		source.planar = 1;
		source.cr = overlay->pixels[2];
		source.cb = overlay->pixels[1];
		break;
	    case SDL_YUY2_OVERLAY:
		source.cr = source.lum + 3;
		source.cb = source.lum + 1;
		break;
	    case SDL_UYVY_OVERLAY:
		source.cr = source.lum + 2;
		source.cb = source.lum;
		++source.lum;
		break;
	    case SDL_YVYU_OVERLAY:
		source.cr = source.lum + 1;
		source.cb = source.lum + 3;
		break;
	    default:
		SDL_SetError("Unsupported YUV format in blit");
		return(-1);
	}
	if ( SDL_MUSTLOCK(display) ) {
        	if ( SDL_LockSurface(display) < 0 ) {
			return(-1);
		}
	}
	if ( stretch ) {
		dstp = (Uint8 *)swdata->stretch->pixels;
	} else {
		dstp = (Uint8 *)display->pixels
			+ dst->x * display->format->BytesPerPixel
			+ dst->y * display->pitch;
	}
	if ( scale_2x ) {
		swdata->Display2X(swdata->chroma, &source, dstp, display->pitch);
	} else {
		swdata->Display1X(swdata->chroma, &source, dstp, display->pitch);
	}
	if ( SDL_MUSTLOCK(display) ) {
		SDL_UnlockSurface(display);
	}
	if ( stretch ) {
		display = swdata->display;
		SDL_SoftStretch(swdata->stretch, src, display, dst);
	}
	SDL_UpdateRects(display, 1, dst);

	return(0);
}

void SDL_FreeYUV_SW(_THIS, SDL_Overlay *overlay)
{
	struct private_yuvhwdata *swdata;

	swdata = overlay->hwdata;
	if ( swdata ) {
		if ( swdata->stretch ) {
			SDL_FreeSurface(swdata->stretch);
		}
		if ( swdata->pixels ) {
			SDL_free(swdata->pixels);
		}
		if ( swdata->chroma ) {
			SDL_free(swdata->chroma);
		}
		if ( swdata->rgb_2_pix ) {
			SDL_free(swdata->rgb_2_pix);
		}
		if ( swdata->mxu ) {
			SDL_free(swdata->mxu);
		}
		SDL_free(swdata);
		overlay->hwdata = NULL;
	}
}
