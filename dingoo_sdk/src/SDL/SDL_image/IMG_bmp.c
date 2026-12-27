/*
    SDL_image:  An example image loading library for use with SDL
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

#define LOAD_BMP

#if !defined(__APPLE__) || defined(SDL_IMAGE_USE_COMMON_BACKEND)

/* This is a BMP image file loading framework */
/* ICO/CUR file support is here as well since it uses similar internal
 * representation */

#include <stdio.h>
#include <string.h>

#include "SDL_image.h"

#ifdef LOAD_BMP

/* See if an image is contained in a data source */
int IMG_isBMP(SDL_RWops *src)
{
	int start;
	int is_BMP;
	char magic[2];

	if ( !src )
		return 0;
	start = SDL_RWtell(src);
	is_BMP = 0;
	if ( SDL_RWread(src, magic, sizeof(magic), 1) ) {
		if ( strncmp(magic, "BM", 2) == 0 ) {
			is_BMP = 1;
		}
	}
	SDL_RWseek(src, start, RW_SEEK_SET);
	return(is_BMP);
}

static int IMG_isICOCUR(SDL_RWops *src, int type)
{
	int start;
	int is_ICOCUR;

	/* The Win32 ICO file header (14 bytes) */
    Uint16 bfReserved;
    Uint16 bfType;
    Uint16 bfCount;

	if ( !src )
		return 0;
	start = SDL_RWtell(src);
	is_ICOCUR = 0;
    bfReserved = SDL_ReadLE16(src);
    bfType = SDL_ReadLE16(src);
    bfCount = SDL_ReadLE16(src);
    if ((bfReserved == 0) && (bfType == type) && (bfCount != 0)) 
    	is_ICOCUR = 1;
	SDL_RWseek(src, start, RW_SEEK_SET);

	return (is_ICOCUR);
}

int IMG_isICO(SDL_RWops *src)
{
	return IMG_isICOCUR(src, 1);
}

int IMG_isCUR(SDL_RWops *src)
{
	return IMG_isICOCUR(src, 2);
}

#include "SDL_error.h"
#include "SDL_video.h"
#include "SDL_endian.h"
#include "../src/video/SDL_pixels_c.h"

/* Compression encodings for BMP files */
#ifndef BI_RGB
#define BI_RGB		0
#define BI_RLE8		1
#define BI_RLE4		2
#define BI_BITFIELDS	3
#endif

/* Compressed pixels are read by blocks */
typedef struct {
	SDL_RWops *src;
	Uint8 *next, *end;
	Uint8 block[512];
} RleReader;

/* The next byte, or -1 if there is none */
static __inline__ int readRle(RleReader *reader)
{
	if ( reader->next == reader->end ) {
		int count = SDL_RWread(reader->src, reader->block, 1, sizeof(reader->block));
		if ( count <= 0 ) return -1;
		reader->next = reader->block;
		reader->end = reader->block + count;
	}
	return *reader->next++;
}

static int readRlePixels(SDL_Surface * surface, SDL_RWops * src, int isRle8)
{
	/*
	| Sets the surface pixels from src.  A bmp image is upside down.
	*/
	int pitch = surface->pitch;
	int height = surface->h;
	Uint8 *start = (Uint8 *)surface->pixels;
	Uint8 *end = start + (height*pitch);
	Uint8 *bits = end-pitch, *spot;
	int ofs = 0;
	int ch, pixel = 0, i;
	RleReader reader;

	reader.src = src;
	reader.next = reader.end = reader.block;

#define COPY_PIXEL(x)	spot = &bits[ofs++]; if(spot >= start && spot < end) *spot = (x)

	for (;;) {
		ch = readRle(&reader);
		if ( ch < 0 ) return 1;
		/*
		| encoded mode starts with a run length, and then a byte
		| with two colour indexes to alternate between for the run
		*/
		if ( ch ) {
			pixel = readRle(&reader);
			if ( pixel < 0 ) return 1;
			for ( i = 0; i < ch; ++i ) {	/* 256 colors, or 16: high bits first */
				COPY_PIXEL(isRle8 ? pixel : (i & 1) ? (pixel & 0x0F) : (pixel >> 4));
			}
		} else {
			/*
			| A leading zero is an escape; it may signal the end of the bitmap,
			| a cursor move, or some absolute data.
			| zero tag may be absolute mode or an escape
			*/
			ch = readRle(&reader);
			switch (ch) {
			case -1:
				return 1;
			case 0:                         /* end of line */
				ofs = 0;
				bits -= pitch;               /* go to previous */
				break;
			case 1:                         /* end of bitmap */
				/* What was read past the image is given back */
				SDL_RWseek(src, reader.next - reader.end, RW_SEEK_CUR);
				return 0;                    /* success! */
			case 2:                         /* delta */
				ch = readRle(&reader);
				if ( ch < 0 ) return 1;
				ofs += ch;
				ch = readRle(&reader);
				if ( ch < 0 ) return 1;
				bits -= (ch * pitch);
				break;
			default:                        /* no compression */
				for ( i = 0; i < ch; ++i ) {
					if ( isRle8 || !(i & 1) ) {
						pixel = readRle(&reader);
						if ( pixel < 0 ) return 1;
					}
					COPY_PIXEL(isRle8 ? pixel : (i & 1) ? (pixel & 0x0F) : (pixel >> 4));
				}
				/* pad at even boundary: a pixel, or a byte of two pixels */
				if ( ((isRle8 ? ch : (ch+1)>>1) & 1) && readRle(&reader) < 0 ) return 1;
				break;
			}
		}
	}
}

/* Expands a row of pixels of 1 or 4 bits to 8 bits. They may be at the end of
   the same row. */
static void ExpandRow(Uint8 *bits, const Uint8 *packed, int width, int depth)
{
	if ( depth == 4 ) {
		for ( ; width >= 2; width -= 2 ) {
			Uint8 pixels = *packed++;
			bits[0] = pixels >> 4;
			bits[1] = pixels & 15;
			bits += 2;
		}
		if ( width ) {
			bits[0] = *packed >> 4;
		}
	} else {
		for ( ; width >= 8; width -= 8 ) {
			Uint8 pixels = *packed++;
			bits[0] = pixels >> 7;
			bits[1] = (pixels >> 6) & 1;
			bits[2] = (pixels >> 5) & 1;
			bits[3] = (pixels >> 4) & 1;
			bits[4] = (pixels >> 3) & 1;
			bits[5] = (pixels >> 2) & 1;
			bits[6] = (pixels >> 1) & 1;
			bits[7] = pixels & 1;
			bits += 8;
		}
		if ( width ) {
			int pixels = *packed;
			for ( ; width; --width ) {
				*bits++ = (pixels >> 7) & 1;
				pixels <<= 1;
			}
		}
	}
}

static SDL_Surface *LoadBMP_RW (SDL_RWops *src, int freesrc)
{
	SDL_bool was_error;
	long fp_offset;
	int bmpPitch;
	int i, pad, skip;
	SDL_Surface *surface;
	Uint32 Rmask;
	Uint32 Gmask;
	Uint32 Bmask;
	Uint32 Amask;
	SDL_Palette *palette;
	Uint8 *bits;
	Uint8 *top, *end;
	SDL_bool topDown;
	int ExpandBMP;

	/* The Win32 BMP file header (14 bytes) */
	char   magic[2];
	Uint32 bfSize;
	Uint16 bfReserved1;
	Uint16 bfReserved2;
	Uint32 bfOffBits;

	/* The Win32 BITMAPINFOHEADER struct (40 bytes) */
	Uint32 biSize;
	Sint32 biWidth;
	Sint32 biHeight;
	Uint16 biPlanes;
	Uint16 biBitCount;
	Uint32 biCompression;
	Uint32 biSizeImage;
	Sint32 biXPelsPerMeter;
	Sint32 biYPelsPerMeter;
	Uint32 biClrUsed;
	Uint32 biClrImportant;

	/* Make sure we are passed a valid data source */
	surface = NULL;
	was_error = SDL_FALSE;
	if ( src == NULL ) {
		was_error = SDL_TRUE;
		goto done;
	}

	/* Read in the BMP file header */
	fp_offset = SDL_RWtell(src);
	SDL_ClearError();
	if ( SDL_RWread(src, magic, 1, 2) != 2 ) {
		SDL_Error(SDL_EFREAD);
		was_error = SDL_TRUE;
		goto done;
	}
	if ( strncmp(magic, "BM", 2) != 0 ) {
		SDL_SetError("File is not a Windows BMP file");
		was_error = SDL_TRUE;
		goto done;
	}
	bfSize		= SDL_ReadLE32(src);
	bfReserved1	= SDL_ReadLE16(src);
	bfReserved2	= SDL_ReadLE16(src);
	bfOffBits	= SDL_ReadLE32(src);

	/* Read the Win32 BITMAPINFOHEADER */
	biSize		= SDL_ReadLE32(src);
	if ( biSize == 12 ) {
		biWidth		= (Uint32)SDL_ReadLE16(src);
		biHeight	= (Uint32)SDL_ReadLE16(src);
		biPlanes	= SDL_ReadLE16(src);
		biBitCount	= SDL_ReadLE16(src);
		biCompression	= BI_RGB;
		biSizeImage	= 0;
		biXPelsPerMeter	= 0;
		biYPelsPerMeter	= 0;
		biClrUsed	= 0;
		biClrImportant	= 0;
	} else {
		biWidth		= SDL_ReadLE32(src);
		biHeight	= SDL_ReadLE32(src);
		biPlanes	= SDL_ReadLE16(src);
		biBitCount	= SDL_ReadLE16(src);
		biCompression	= SDL_ReadLE32(src);
		biSizeImage	= SDL_ReadLE32(src);
		biXPelsPerMeter	= SDL_ReadLE32(src);
		biYPelsPerMeter	= SDL_ReadLE32(src);
		biClrUsed	= SDL_ReadLE32(src);
		biClrImportant	= SDL_ReadLE32(src);
	}
	if (biHeight < 0) {
		topDown = SDL_TRUE;
		biHeight = -biHeight;
	} else {
		topDown = SDL_FALSE;
	}

	/* Check for read error */
	if ( strcmp(SDL_GetError(), "") != 0 ) {
		was_error = SDL_TRUE;
		goto done;
	}

	/* Expand 1 and 4 bit bitmaps to 8 bits per pixel */
	switch (biBitCount) {
		case 1:
		case 4:
			ExpandBMP = biBitCount;
			biBitCount = 8;
			break;
		case 8:
		case 15:
		case 16:
		case 24:
		case 32:
			ExpandBMP = 0;
			break;
		default:
			SDL_SetError("%d-bit BMP files not supported", biBitCount);
			was_error = SDL_TRUE;
			goto done;
	}

	/* RLE4 and RLE8 BMP compression is supported */
	Rmask = Gmask = Bmask = Amask = 0;
	switch (biCompression) {
		case BI_RGB:
			/* If there are no masks, use the defaults */
			if ( bfOffBits == (14+biSize) ) {
				/* Default values for the BMP format */
				switch (biBitCount) {
					case 15:
					case 16:
						Rmask = 0x7C00;
						Gmask = 0x03E0;
						Bmask = 0x001F;
						break;
					case 24:
#if SDL_BYTEORDER == SDL_BIG_ENDIAN
					        Rmask = 0x000000FF;
					        Gmask = 0x0000FF00;
					        Bmask = 0x00FF0000;
#else
						Rmask = 0x00FF0000;
						Gmask = 0x0000FF00;
						Bmask = 0x000000FF;
#endif
						break;
					case 32:
						Amask = 0xFF000000;
						Rmask = 0x00FF0000;
						Gmask = 0x0000FF00;
						Bmask = 0x000000FF;
						break;
					default:
						break;
				}
				break;
			}
			/* Fall through -- read the RGB masks */

		default:
			switch (biBitCount) {
				case 15:
				case 16:
				case 32:
					Rmask = SDL_ReadLE32(src);
					Gmask = SDL_ReadLE32(src);
					Bmask = SDL_ReadLE32(src);
					/* Only the long headers have a fourth mask */
					if ( biCompression != BI_BITFIELDS || biSize >= 56 )
						Amask = SDL_ReadLE32(src);
					break;
				default:
					break;
			}
			break;
	}

	/* Create a compatible surface, note that the colors are RGB ordered */
	if ((biCompression == BI_RLE4) || (biCompression == BI_RLE8)) {
		/* Some pixels may be skipped: they are cleared */
		surface = SDL_CreateRGBSurface(SDL_SWSURFACE,
			biWidth, biHeight, biBitCount, Rmask, Gmask, Bmask, Amask);
	} else {
		surface = SDL_CreateUnclearedSurface(
			biWidth, biHeight, biBitCount, Rmask, Gmask, Bmask, Amask);
	}
	if ( surface == NULL ) {
		was_error = SDL_TRUE;
		goto done;
	}

	/* Load the palette, if any */
	palette = (surface->format)->palette;
	if ( palette ) {
		int size = (biSize == 12) ? 3 : 4;
		Uint8 *entry;

		if ( SDL_RWseek(src, fp_offset+14+biSize, RW_SEEK_SET) < 0 ) {
			SDL_Error(SDL_EFSEEK);
			was_error = SDL_TRUE;
			goto done;
		}

		/*
		| guich: always use 1<<bpp b/c some bitmaps can bring wrong information
		| for colorsUsed
		*/
		/* if ( biClrUsed == 0 ) {  */
		biClrUsed = 1 << biBitCount;
		/* } */
		/* They are read in one go, at the end of the colors of the
		   surface, then expanded from the first one on */
		entry = (Uint8 *)(palette->colors + biClrUsed) - biClrUsed*size;
		SDL_RWread(src, entry, size, biClrUsed);
		for ( i = 0; i < (int)biClrUsed; ++i ) {
			Uint8 b = entry[0], g = entry[1], r = entry[2];
			palette->colors[i].unused = (size == 4) ? entry[3] : 0;
			palette->colors[i].r = r;
			palette->colors[i].g = g;
			palette->colors[i].b = b;
			entry += size;
		}
		palette->ncolors = biClrUsed;
	}

	/* Read the surface pixels.  Note that the bmp image is upside down */
	if ( SDL_RWseek(src, fp_offset+bfOffBits, RW_SEEK_SET) < 0 ) {
		SDL_Error(SDL_EFSEEK);
		was_error = SDL_TRUE;
		goto done;
	}
	if ((biCompression == BI_RLE4) || (biCompression == BI_RLE8)) {
		was_error = readRlePixels(surface, src, biCompression == BI_RLE8);
		if (was_error) SDL_SetError("Error reading from BMP");
		goto done;
	}
	top = (Uint8 *)surface->pixels;
	end = (Uint8 *)surface->pixels+(surface->h*surface->pitch);
	/* The rows of the file are made of whole words, as the ones of the surface */
	bmpPitch = (biWidth*ExpandBMP + 7) >> 3;
	pad = -bmpPitch & 3;
	skip = 0;
	if ( topDown ) {
		bits = top;
	} else {
		bits = end - surface->pitch;
	}
	while ( bits >= top && bits < end ) {
		switch (ExpandBMP) {
			case 1:
			case 4: {
			/* The row is read at the end of its place, after the
			   padding of the previous one, then expanded from its
			   first pixel on */
			Uint8 *packed = bits+surface->pitch-bmpPitch;
			if ( SDL_RWread(src, packed-skip, 1, skip+bmpPitch)
							 != skip+bmpPitch ) {
				SDL_SetError("Error reading from BMP");
				was_error = SDL_TRUE;
				goto done;
			}
			ExpandRow(bits, packed, surface->w, ExpandBMP);
			skip = pad; }
			break;

			default:
			if ( SDL_RWread(src, bits, 1, surface->pitch)
							 != surface->pitch ) {
				SDL_Error(SDL_EFREAD);
				was_error = SDL_TRUE;
				goto done;
			}
#if SDL_BYTEORDER == SDL_BIG_ENDIAN
			/* Byte-swap the pixels if needed. Note that the 24bpp
			   case has already been taken care of above. */
			switch(biBitCount) {
				case 15:
				case 16: {
				        Uint16 *pix = (Uint16 *)bits;
					for(i = 0; i < surface->w; i++)
					        pix[i] = SDL_Swap16(pix[i]);
					break;
				}

				case 32: {
				        Uint32 *pix = (Uint32 *)bits;
					for(i = 0; i < surface->w; i++)
					        pix[i] = SDL_Swap32(pix[i]);
					break;
				}
			}
#endif
			break;
		}
		if ( topDown ) {
			bits += surface->pitch;
		} else {
			bits -= surface->pitch;
		}
	}
	if ( skip ) {
		Uint8 padbytes[4];
		SDL_RWread(src, padbytes, 1, skip);
	}
	/* The fourth byte is often unused: 0 everywhere means opaque */
	if ( biBitCount == 32 && biCompression == BI_RGB ) {
		Uint32 *pix = (Uint32 *)top;
		while ( pix < (Uint32 *)end && !(*pix & Amask) )
			++pix;
		if ( pix == (Uint32 *)end ) {
			while ( pix > (Uint32 *)top )
				*--pix |= Amask;
		}
	}
done:
	if ( was_error ) {
		if ( src ) {
			SDL_RWseek(src, fp_offset, RW_SEEK_SET);
		}
		if ( surface ) {
			SDL_FreeSurface(surface);
		}
		surface = NULL;
	}
	if ( freesrc && src ) {
		SDL_RWclose(src);
	}
	return(surface);
}

/* Turns a row of an icon, that is at the beginning of its place in the surface,
   into 32-bit pixels: from the last one on, for nothing to be lost */
static void ExpandIconRow(Uint32 *row, int width, int depth, const Uint32 *palette)
{
	const Uint8 *packed = (const Uint8 *)row;

	if ( depth == 24 ) {
		packed += 3*width;
		while ( width-- ) {
			packed -= 3;
			row[width] = packed[0] | (packed[1] << 8) | (packed[2] << 16) | 0xFF000000;
		}
	} else {
		/* 1, 2 or 8 pixels in a byte, from the highest bits on */
		int many = (depth == 1) ? 3 : (depth == 4) ? 1 : 0;
		int last = (1 << many) - 1, mask = (1 << depth) - 1;
		while ( width-- ) {
			int shift = (~width & last)*depth;
			row[width] = palette[(packed[width >> many] >> shift) & mask];
		}
	}
}

static SDL_Surface *LoadICOCUR_RW(SDL_RWops *src, int type, int freesrc)
{
	SDL_bool was_error = SDL_TRUE;
	long fp_offset = 0;
	int i, count, rowsize, maxCol = 0;
	Uint32 icoOfs = 0, seen = 0;
	SDL_Surface *surface = NULL;
	Uint8 *bits;
	/* Then a row of the mask */
	Uint32 palette[256];

	/* The Win32 BITMAPINFOHEADER struct (40 bytes) */
	Uint32 biSize;
	Sint32 biWidth;
	Sint32 biHeight;
	Uint16 biBitCount;
	Uint32 biCompression;
	Uint32 biClrUsed;

	/* Make sure we are passed a valid data source */
	if ( src == NULL ) {
		goto done;
	}

	/* Read in the ICO file header */
	fp_offset = SDL_RWtell(src);
	SDL_ClearError();
	if ( !IMG_isICOCUR(src, type) ) {
		SDL_SetError("File is not a Windows %s file", type == 1 ? "ICO" : "CUR");
		goto done;
	}
	SDL_ReadLE32(src);
	count = SDL_ReadLE16(src);

	/* Choose the first image that has the most colors */
	while ( count-- ) {
		/* Width, height, number of colors and a reserved byte */
		Uint32 size = SDL_ReadLE32(src);
		int colors = (size >> 16) & 0xFF;	/* 0 = 256 ! */

		/* Planes and bits, or the hot spot, then the size of the image */
		SDL_ReadLE32(src);
		SDL_ReadLE32(src);
		if ( !colors ) {
			colors = 256;
		}
		size = SDL_ReadLE32(src);
		if ( colors > maxCol ) {
			maxCol = colors;
			icoOfs = size;
		}
	}

	/* Advance to the DIB Data */
	if ( SDL_RWseek(src, fp_offset+icoOfs, RW_SEEK_SET) < 0 ) {
		SDL_Error(SDL_EFSEEK);
		goto done;
	}

	/* Read the Win32 BITMAPINFOHEADER */
	biSize = SDL_ReadLE32(src);
	if ( biSize != 40 ) {
		SDL_SetError("Unsupported ICO bitmap format");
		goto done;
	}
	biWidth = SDL_ReadLE32(src);
	biHeight = SDL_ReadLE32(src);
	SDL_ReadLE16(src);	/* biPlanes */
	biBitCount = SDL_ReadLE16(src);
	biCompression = SDL_ReadLE32(src);
	SDL_ReadLE32(src);	/* biSizeImage */
	SDL_ReadLE32(src);	/* biXPelsPerMeter */
	SDL_ReadLE32(src);	/* biYPelsPerMeter */
	biClrUsed = SDL_ReadLE32(src);
	SDL_ReadLE32(src);	/* biClrImportant */

	/* Check for read error */
	if ( SDL_strcmp(SDL_GetError(), "") != 0 ) {
		goto done;
	}
	if ( biCompression != BI_RGB ) {
		SDL_SetError("Compressed ICO files not supported");
		goto done;
	}

	/* Load the palette, if any */
	switch ( biBitCount ) {
		case 1:
		case 4:
		case 8:
			if ( biClrUsed == 0 ) {
				biClrUsed = 1 << biBitCount;
			}
			if ( biClrUsed > 256 ) {
				SDL_SetError("ICO file with too many colors");
				goto done;
			}
			SDL_memset(palette, 0, sizeof(palette));
			SDL_RWread(src, palette, 4, biClrUsed);
			for ( i = 0; i < 256; ++i ) {
				palette[i] = SDL_SwapLE32(palette[i]) | 0xFF000000;
			}
			break;
		case 24:
		case 32:
			break;
		default:
			SDL_SetError("ICO file with unsupported bit count");
			goto done;
	}

	/* Create a RGBA surface.  The height is the one of the image and its mask. */
	biHeight >>= 1;
	if ( biWidth > (int)sizeof(palette)*8 ) {
		SDL_SetError("ICO file too wide");
		goto done;
	}
	surface = SDL_CreateRGBSurface(SDL_SWSURFACE, biWidth, biHeight, 32,
			0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000);
	if ( surface == NULL ) {
		goto done;
	}

	/* Read the surface pixels.  Note that the bmp image is upside down, and that
	   its rows are made of whole words: they are never longer than those of the
	   surface. */
	rowsize = ((biWidth*biBitCount + 31) >> 5)*4;
	bits = (Uint8 *)surface->pixels + surface->h*surface->pitch;
	while ( bits > (Uint8 *)surface->pixels ) {
		bits -= surface->pitch;
		if ( SDL_RWread(src, bits, 1, rowsize) != rowsize ) {
			SDL_Error(SDL_EFREAD);
			goto done;
		}
		if ( biBitCount == 32 ) {
			for ( i = 0; i < surface->w; ++i ) {
				Uint32 pixel = SDL_SwapLE32(((Uint32 *)bits)[i]);
				((Uint32 *)bits)[i] = pixel;
				seen |= pixel;
			}
		} else {
			ExpandIconRow((Uint32 *)bits, surface->w, biBitCount, palette);
		}
	}
	if ( seen >> 24 ) {
		/* The pixels have their own alpha: the mask is for older systems */
		was_error = SDL_FALSE;
		goto done;
	}

	/* Read the mask pixels.  Note that the bmp image is upside down */
	rowsize = ((biWidth + 31) >> 5)*4;
	bits = (Uint8 *)surface->pixels + surface->h*surface->pitch;
	while ( bits > (Uint8 *)surface->pixels ) {
		const Uint8 *mask = (const Uint8 *)palette;

		bits -= surface->pitch;
		if ( SDL_RWread(src, palette, 1, rowsize) != rowsize ) {
			SDL_Error(SDL_EFREAD);
			goto done;
		}
		for ( i = 0; i < surface->w; ++i ) {
			Uint32 *pixel = (Uint32 *)bits + i;
			*pixel |= 0xFF000000;
			if ( mask[i >> 3] & (0x80 >> (i & 7)) ) {
				*pixel ^= 0xFF000000;
			}
		}
	}
	was_error = SDL_FALSE;

done:
	if ( was_error ) {
		if ( src ) {
			SDL_RWseek(src, fp_offset, RW_SEEK_SET);
		}
		if ( surface ) {
			SDL_FreeSurface(surface);
		}
		surface = NULL;
	}
	if ( freesrc && src ) {
		SDL_RWclose(src);
	}
	return(surface);
}

/* Load a BMP type image from an SDL datasource */
SDL_Surface *IMG_LoadBMP_RW(SDL_RWops *src)
{
	return(LoadBMP_RW(src, 0));
}

/* Load a ICO type image from an SDL datasource */
SDL_Surface *IMG_LoadICO_RW(SDL_RWops *src)
{
	return(LoadICOCUR_RW(src, 1, 0));
}

/* Load a CUR type image from an SDL datasource */
SDL_Surface *IMG_LoadCUR_RW(SDL_RWops *src)
{
	return(LoadICOCUR_RW(src, 2, 0));
}

#else

/* See if an image is contained in a data source */
int IMG_isBMP(SDL_RWops *src)
{
	return(0);
}

int IMG_isICO(SDL_RWops *src)
{
	return(0);
}

int IMG_isCUR(SDL_RWops *src)
{
	return(0);
}

/* Load a BMP type image from an SDL datasource */
SDL_Surface *IMG_LoadBMP_RW(SDL_RWops *src)
{
	return(NULL);
}

/* Load a BMP type image from an SDL datasource */
SDL_Surface *IMG_LoadCUR_RW(SDL_RWops *src)
{
	return(NULL);
}

/* Load a BMP type image from an SDL datasource */
SDL_Surface *IMG_LoadICO_RW(SDL_RWops *src)
{
	return(NULL);
}

#endif /* LOAD_BMP */

#endif /* !defined(__APPLE__) || defined(SDL_IMAGE_USE_COMMON_BACKEND) */
