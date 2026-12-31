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

#define LOAD_TGA

#if !defined(__APPLE__) || defined(SDL_IMAGE_USE_COMMON_BACKEND)

/* This is a Targa image file loading framework */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "SDL_endian.h"

#include "SDL_image.h"
#include "../src/video/SDL_pixels_c.h"

#ifdef LOAD_TGA

/*
 * A TGA loader for the SDL library
 * Supports: Reading 8, 15, 16, 24 and 32bpp images, with alpha or colourkey,
 *           uncompressed or RLE encoded.
 *
 * 2000-06-10 Mattias Engdegård <f91-men@nada.kth.se>: initial version
 * 2000-06-26 Mattias Engdegård <f91-men@nada.kth.se>: read greyscale TGAs
 * 2000-08-09 Mattias Engdegård <f91-men@nada.kth.se>: alpha inversion removed
 */

struct TGAheader {
    Uint8 infolen;		/* length of info field */
    Uint8 has_cmap;		/* 1 if image has colormap, 0 otherwise */
    Uint8 type;

    Uint8 cmap_start[2];	/* index of first colormap entry */
    Uint8 cmap_len[2];		/* number of entries in colormap */
    Uint8 cmap_bits;		/* bits per colormap entry */

    Uint8 yorigin[2];		/* image origin (ignored here) */
    Uint8 xorigin[2];
    Uint8 width[2];		/* image size */
    Uint8 height[2];
    Uint8 pixel_bits;		/* bits/pixel */
    Uint8 flags;
};

enum tga_type {
    TGA_TYPE_INDEXED = 1,
    TGA_TYPE_RGB = 2,
    TGA_TYPE_BW = 3,
    TGA_TYPE_RLE_INDEXED = 9,
    TGA_TYPE_RLE_RGB = 10,
    TGA_TYPE_RLE_BW = 11
};

#define TGA_INTERLEAVE_MASK	0xc0
#define TGA_INTERLEAVE_NONE	0x00
#define TGA_INTERLEAVE_2WAY	0x40
#define TGA_INTERLEAVE_4WAY	0x80

#define TGA_ORIGIN_MASK		0x30
#define TGA_ORIGIN_LEFT		0x00
#define TGA_ORIGIN_RIGHT	0x10
#define TGA_ORIGIN_LOWER	0x00
#define TGA_ORIGIN_UPPER	0x20

/* read/write unaligned little-endian 16-bit ints */
#define LE16(p) ((p)[0] + ((p)[1] << 8))
#define SETLE16(p, v) ((p)[0] = (v), (p)[1] = (v) >> 8)

/* A cut file is shown as it is. This tells whether the file really ends there,
   or cannot be read any more. */
static int EndTGA(SDL_RWops *src)
{
    int here = SDL_RWtell(src);
    return here >= 0 && SDL_RWseek(src, 0, RW_SEEK_END) == here;
}

/* Compressed images are read by blocks */
typedef struct {
    SDL_RWops *src;
    Uint8 *next, *end;
    int ahead;			/* size of the next block */
    Uint8 block[512];
} TGAreader;

/* Copy the next bytes of the file, and return their number: less than wanted
   at the end */
static int ReadTGA(TGAreader *reader, Uint8 *out, int size)
{
    int left = size, count;

    for(;;) {
	count = reader->end - reader->next;
	if(count > left)
	    count = left;
	left -= count;
	if(count > 8) {
	    memcpy(out, reader->next, count);
	    reader->next += count;
	    out += count;
	} else {
	    while(count--)
		*out++ = *reader->next++;
	}
	if(!left)
	    return size;
	if(left >= 128) {
	    /* A long packet is read at its place, and the next one is likely to
	       be long as well: only its first bytes will be read in the block */
	    count = SDL_RWread(reader->src, out, 1, left);
	    reader->ahead = 5;
	    return size - left + (count > 0 ? count : 0);
	}
	count = SDL_RWread(reader->src, reader->block, 1, reader->ahead);
	if(count <= 0)
	    return size - left;
	reader->ahead = sizeof(reader->block);
	reader->next = reader->block;
	reader->end = reader->block + count;
    }
}

/* Write the same pixel n times, and return the address of the next one */
static Uint8 *FillTGA(Uint8 *out, const Uint8 *pixel, int n, int bpp)
{
    if(bpp == 1) {
	memset(out, pixel[0], n);
	return out + n;
    }
    if(bpp == 3) {
	Uint8 b = pixel[0], g = pixel[1], r = pixel[2];

	for( ; n; n--) {
	    out[0] = b;
	    out[1] = g;
	    out[2] = r;
	    out += 3;
	}
	return out;
    }
    if(bpp == 2) {
	Uint16 color;

	memcpy(&color, pixel, 2);
	for( ; n; n--) {
	    *(Uint16 *)out = color;
	    out += 2;
	}
    } else {
	Uint32 color;

	memcpy(&color, pixel, 4);
	for( ; n; n--) {
	    *(Uint32 *)out = color;
	    out += 4;
	}
    }
    return out;
}

/* Swap the bytes of a row, if needed */
static void SwapTGA(Uint8 *row, int w, int bpp)
{
    if(SDL_BYTEORDER == SDL_BIG_ENDIAN && bpp == 2) {
	int x;
	Uint16 *p = (Uint16 *)row;
	for(x = 0; x < w; x++)
	    p[x] = SDL_Swap16(p[x]);
    }
}

/* Load a TGA type image from an SDL datasource */
SDL_Surface *IMG_LoadTGA_RW(SDL_RWops *src)
{
    int start;
    const char *error = NULL;
    struct TGAheader hdr;
    int rle = 0;
    int alpha = 0;
    int indexed = 0;
    int grey = 0;
    int ckey = -1;
    int ncols, w, h;
    SDL_Surface *img = NULL;
    Uint32 rmask, gmask, bmask, amask;
    Uint8 *dst;
    int i;
    int bpp;
    int lstep;
    TGAreader reader;

    if ( !src ) {
        /* The error message has been set in SDL_RWFromFile */
        return NULL;
    }
    start = SDL_RWtell(src);

    if(!SDL_RWread(src, &hdr, sizeof(hdr), 1)) {
        error = "Error reading TGA data";
	goto error;
    }
    ncols = LE16(hdr.cmap_len);
    switch(hdr.type) {
    case TGA_TYPE_RLE_INDEXED:
	rle = 1;
	/* fallthrough */
    case TGA_TYPE_INDEXED:
	if(!hdr.has_cmap || hdr.pixel_bits != 8 || ncols > 256)
	    goto unsupported;
	indexed = 1;
	break;

    case TGA_TYPE_RLE_RGB:
	rle = 1;
	/* fallthrough */
    case TGA_TYPE_RGB:
	indexed = 0;
	break;

    case TGA_TYPE_RLE_BW:
	rle = 1;
	/* fallthrough */
    case TGA_TYPE_BW:
	if(hdr.pixel_bits != 8)
	    goto unsupported;
	/* Treat greyscale as 8bpp indexed images */
	indexed = grey = 1;
	break;

    default:
        goto unsupported;
    }

    bpp = (hdr.pixel_bits + 7) >> 3;
    rmask = gmask = bmask = amask = 0;
    switch(hdr.pixel_bits) {
    case 8:
	if(!indexed) {
            goto unsupported;
	}
	break;

    case 15:
    case 16:
	/* 15 and 16bpp both seem to use 5 bits/plane. The extra alpha bit
	   is ignored for now. */
	rmask = 0x7c00;
	gmask = 0x03e0;
	bmask = 0x001f;
	break;

    case 32:
	alpha = 1;
	/* fallthrough */
    case 24:
	if(SDL_BYTEORDER == SDL_BIG_ENDIAN) {
	    int s = alpha ? 0 : 8;
	    amask = 0x000000ff >> s;
	    rmask = 0x0000ff00 >> s;
	    gmask = 0x00ff0000 >> s;
	    bmask = 0xff000000 >> s;
	} else {
	    amask = alpha ? 0xff000000 : 0;
	    rmask = 0x00ff0000;
	    gmask = 0x0000ff00;
	    bmask = 0x000000ff;
	}
	break;

    default:
        goto unsupported;
    }

    if((hdr.flags & TGA_INTERLEAVE_MASK) != TGA_INTERLEAVE_NONE
       || hdr.flags & TGA_ORIGIN_RIGHT) {
        goto unsupported;
    }
    
    SDL_RWseek(src, hdr.infolen, RW_SEEK_CUR); /* skip info field */

    w = LE16(hdr.width);
    h = LE16(hdr.height);
    if(rle) {
	/* The packets may end before the image */
	img = SDL_CreateRGBSurface(SDL_SWSURFACE, w, h, bpp * 8,
				   rmask, gmask, bmask, amask);
    } else {
	img = SDL_CreateUnclearedSurface(w, h, bpp * 8,
					 rmask, gmask, bmask, amask);
    }
    if(img == NULL) {
        error = "Out of memory";
        goto error;
    }

    if(hdr.has_cmap) {
	int palsiz = ncols * ((hdr.cmap_bits + 7) >> 3);
	if(indexed && !grey) {
	    Uint8 *pal = malloc(palsiz), *p = pal;
	    SDL_Color *colors = img->format->palette->colors;
	    img->format->palette->ncolors = ncols;
	    if(!pal && palsiz) {
		error = "Out of memory";
		goto error;
	    }
	    if(palsiz && !SDL_RWread(src, pal, palsiz, 1)) {
		free(pal);
		error = "Error reading TGA data";
		goto error;
	    }
	    for(i = 0; i < ncols; i++) {
		switch(hdr.cmap_bits) {
		case 15:
		case 16:
		    {
			Uint16 c = p[0] + (p[1] << 8);
			p += 2;
			colors[i].r = (c >> 7) & 0xf8;
			colors[i].g = (c >> 2) & 0xf8;
			colors[i].b = c << 3;
		    }
		    break;
		case 24:
		case 32:
		    colors[i].b = *p++;
		    colors[i].g = *p++;
		    colors[i].r = *p++;
		    if(hdr.cmap_bits == 32 && *p++ < 128)
			ckey = i;
		    break;
		}
	    }
	    free(pal);
	    if(ckey >= 0)
		SDL_SetColorKey(img, SDL_SRCCOLORKEY, ckey);
	} else {
	    /* skip unneeded colormap */
	    SDL_RWseek(src, palsiz, RW_SEEK_CUR);
	}
    }

    if(grey) {
	SDL_Color *colors = img->format->palette->colors;
	for(i = 0; i < 256; i++)
	    colors[i].r = colors[i].g = colors[i].b = i;
	img->format->palette->ncolors = 256;
    }

    if(hdr.flags & TGA_ORIGIN_UPPER) {
	lstep = img->pitch;
	dst = img->pixels;
    } else {
	lstep = -img->pitch;
	dst = (Uint8 *)img->pixels + (h - 1) * img->pitch;
    }

    if(rle) {
	/* A packet can go on after the end of a row */
	Uint8 pixel[4];
	int count = 0, run = 0, x, n;

	reader.src = src;
	reader.next = reader.end = reader.block;
	reader.ahead = sizeof(reader.block);
	for(i = 0; i < h; i++) {
	    Uint8 *out = dst;

	    for(x = w; x; x -= n) {
		if(!count) {
		    Uint8 packet;

		    if(!ReadTGA(&reader, &packet, 1))
			break;
		    run = packet & 0x80;
		    count = (packet & 0x7f) + 1;
		    if(run && ReadTGA(&reader, pixel, bpp) != bpp)
			break;
		}
		n = count < x ? count : x;
		count -= n;
		if(!run) {
		    if(ReadTGA(&reader, out, n * bpp) != n * bpp)
			break;
		    out += n * bpp;
		} else {
		    out = FillTGA(out, pixel, n, bpp);
		}
	    }
	    if(x) {	/* The file is cut */
		if(EndTGA(src))
		    break;
		error = "Error reading TGA data";
		goto error;
	    }
	    SwapTGA(dst, w, bpp);
	    dst += lstep;
	}
	/* What was read past the image is given back */
	SDL_RWseek(src, reader.next - reader.end, RW_SEEK_CUR);
    } else {
	for(i = 0; i < h; i++) {
	    int size = SDL_RWread(src, dst, 1, w * bpp);

	    if(size < w * bpp) {
		if(!EndTGA(src)) {
		    error = "Error reading TGA data";
		    goto error;
		}
		memset(dst + size, 0, w * bpp - size);
	    }
	    SwapTGA(dst, w, bpp);
	    dst += lstep;
	}
    }
    return img;

unsupported:
    error = "Unsupported TGA format";

error:
    SDL_RWseek(src, start, RW_SEEK_SET);
    if ( img ) {
        SDL_FreeSurface(img);
    }
    IMG_SetError(error);
    return NULL;
}

#else

/* dummy TGA load routine */
SDL_Surface *IMG_LoadTGA_RW(SDL_RWops *src)
{
	return(NULL);
}

#endif /* LOAD_TGA */

#endif /* !defined(__APPLE__) || defined(SDL_IMAGE_USE_COMMON_BACKEND) */
