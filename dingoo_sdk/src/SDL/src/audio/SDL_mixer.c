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

/* This provides the default mixing callback for the SDL audio routines */

#include "SDL_cpuinfo.h"
#include "SDL_timer.h"
#include "SDL_audio.h"
#include "SDL_sysaudio.h"
#include "SDL_mixer_MMX.h"
#include "SDL_mixer_MMX_VC.h"
#include "SDL_mixer_m68k.h"

#include <dingoo/cache.h>
#include <dingoo/mxu.h>

/* This table is used to add two sound values together and pin
 * the value to avoid overflow.  (used with permission from ARDI)
 * Changed to use 0xFE instead of 0xFF for better sound quality.
 */
static const Uint8 mix8[] =
{
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x03,
  0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E,
  0x0F, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19,
  0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24,
  0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F,
  0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A,
  0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44, 0x45,
  0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F, 0x50,
  0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B,
  0x5C, 0x5D, 0x5E, 0x5F, 0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66,
  0x67, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F, 0x70, 0x71,
  0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x7B, 0x7C,
  0x7D, 0x7E, 0x7F, 0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87,
  0x88, 0x89, 0x8A, 0x8B, 0x8C, 0x8D, 0x8E, 0x8F, 0x90, 0x91, 0x92,
  0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0x9B, 0x9C, 0x9D,
  0x9E, 0x9F, 0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8,
  0xA9, 0xAA, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF, 0xB0, 0xB1, 0xB2, 0xB3,
  0xB4, 0xB5, 0xB6, 0xB7, 0xB8, 0xB9, 0xBA, 0xBB, 0xBC, 0xBD, 0xBE,
  0xBF, 0xC0, 0xC1, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, 0xC8, 0xC9,
  0xCA, 0xCB, 0xCC, 0xCD, 0xCE, 0xCF, 0xD0, 0xD1, 0xD2, 0xD3, 0xD4,
  0xD5, 0xD6, 0xD7, 0xD8, 0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0xDE, 0xDF,
  0xE0, 0xE1, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xE8, 0xE9, 0xEA,
  0xEB, 0xEC, 0xED, 0xEE, 0xEF, 0xF0, 0xF1, 0xF2, 0xF3, 0xF4, 0xF5,
  0xF6, 0xF7, 0xF8, 0xF9, 0xFA, 0xFB, 0xFC, 0xFD, 0xFE, 0xFE, 0xFE,
  0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE,
  0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE,
  0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE,
  0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE,
  0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE,
  0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE,
  0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE,
  0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE,
  0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE,
  0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE,
  0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE,
  0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE
};

/* The volume ranges from 0 - 128 */
#define ADJUST_VOLUME(s, v)	(s = (s*v)/SDL_MIX_MAXVOLUME)
#define ADJUST_VOLUME_U8(s, v)	(s = (((s-128)*v)/SDL_MIX_MAXVOLUME)+128)

/* A sample of 16 bits * volume / SDL_MIX_MAXVOLUME, rounded towards zero: the
   bits 25 to 31 of the sample are all 1 if it is negative, and all 0 if not */
#define SCALE_S16(s, volume)	((s) = ((s) * (volume) + (int)((Uint32)(s) >> 25)) >> 7)
/* Not zero if one of these samples is out of range */
#define OUT_OF_RANGE_S16(a, b, c, d)					\
	((((Uint32)(a) + 32768) | ((Uint32)(b) + 32768) |		\
	  ((Uint32)(c) + 32768) | ((Uint32)(d) + 32768)) >> 16)
#define CLIP_S16(s)							\
do {									\
	if ( (Uint32)(s) + 32768 > 65535 )				\
		(s) = ((s) >> 31) ^ 32767;				\
} while(0)

/* Mixes samples in the byte order of the CPU */
static void SDL_MixAudio_S16(Sint16 *dst, const Sint16 *src, Uint32 len, int volume)
{
#ifdef MPU_JZ4740
	/* The MXU mixes 32 bytes at a time: the code below does the last samples */
	if ( (len >= 16) && (volume > 0) && (volume <= SDL_MIX_MAXVOLUME) &&
	     ((((uintptr_t)dst | (uintptr_t)src) & 3) == 0) && mxu_usable() ) {
		Uint32 lines = len/16;
		if ( volume == SDL_MIX_MAXVOLUME ) {
			_mxu_add_s16(dst, src, lines);
		} else {
			_mxu_mix_s16(dst, src, lines, volume);
		}
		dst += 16*lines;
		src += 16*lines;
		len -= 16*lines;
	}
#endif
	if ( volume == SDL_MIX_MAXVOLUME ) {
		for ( ; len >= 8; len -= 8 ) {
			int d0, d1, d2, d3, d4, d5, d6, d7;
			if ( len >= 40 ) {
				__dcache_line_fetch(&src[32]);
			}
			d0 = dst[0]; d1 = dst[1]; d2 = dst[2]; d3 = dst[3];
			d0 += src[0];
			d1 += src[1];
			d2 += src[2];
			d3 += src[3];
			d4 = dst[4]; d5 = dst[5]; d6 = dst[6]; d7 = dst[7];
			d4 += src[4];
			d5 += src[5];
			d6 += src[6];
			d7 += src[7];
			if ( OUT_OF_RANGE_S16(d0, d1, d2, d3) |
			     OUT_OF_RANGE_S16(d4, d5, d6, d7) ) {
				CLIP_S16(d0);
				CLIP_S16(d1);
				CLIP_S16(d2);
				CLIP_S16(d3);
				CLIP_S16(d4);
				CLIP_S16(d5);
				CLIP_S16(d6);
				CLIP_S16(d7);
			}
			dst[0] = d0; dst[1] = d1; dst[2] = d2; dst[3] = d3;
			dst[4] = d4; dst[5] = d5; dst[6] = d6; dst[7] = d7;
			src += 8;
			dst += 8;
		}
	} else if ( (volume > 0) && (volume <= 65535) ) {
#if defined(__mips__) && defined(__GNUC__)
		/* Products and samples can only be used 4 cycles after they are asked
		   for: this order never waits for them.  It also starts to read the
		   samples that come 64 bytes later, except for the last ones. */
		while ( len >= 4 ) {
			Uint32 count = len & ~3, ahead = 0;
			int x0, x1, x2, x3, d0, d1, d2, d3, r0, r1, r2, r3, q;
			if ( count > 32 ) {
				count -= 32;
				ahead = 64;
			}
			len -= count;
			__asm__ __volatile__(
			"	.set	push\n"
			"	.set	noreorder\n"
			"1:	lh	%[x0], 0(%[src])\n"
			"	lh	%[x3], 6(%[src])\n"
			"	lh	%[x1], 2(%[src])\n"
			"	lh	%[x2], 4(%[src])\n"
			"	lh	%[d3], 6(%[dest])\n"
			"	srl	%[r0], %[x0], 25\n"
			"	mul	%[x0], %[x0], %[vol]\n"
			"	srl	%[r1], %[x1], 25\n"
			"	srl	%[r2], %[x2], 25\n"
			"	addiu	%[dest], %[dest], 8\n"
			"	mul	%[x1], %[x1], %[vol]\n"
			"	srl	%[r3], %[x3], 25\n"
			"	addu	%[x0], %[x0], %[r0]\n"
			"	sra	%[x0], %[x0], 7\n"
			"	addu	%[q], %[src], %[ahead]\n"
			"	mul	%[x3], %[x3], %[vol]\n"
			"	addu	%[x1], %[x1], %[r1]\n"
			"	lh	%[d0], -8(%[dest])\n"
			"	lh	%[d1], -6(%[dest])\n"
			"	lh	%[d2], -4(%[dest])\n"
			"	addu	%[x3], %[x3], %[r3]\n"
			"	sra	%[x1], %[x1], 7\n"
			"	mul	%[x2], %[x2], %[vol]\n"
			"	addu	%[d1], %[d1], %[x1]\n"
			"	sra	%[x3], %[x3], 7\n"
			"	addu	%[d0], %[d0], %[x0]\n"
			"	addu	%[x2], %[x2], %[r2]\n"
			"	sra	%[x2], %[x2], 7\n"
			"	addu	%[d2], %[d2], %[x2]\n"
			"	addu	%[r1], %[d1], %[bias]\n"
			"	addu	%[r2], %[d2], %[bias]\n"
			"	addu	%[d3], %[d3], %[x3]\n"
			"	addu	%[r0], %[d0], %[bias]\n"
			"	addu	%[r3], %[d3], %[bias]\n"
			"	or	%[r2], %[r2], %[r3]\n"
			"	or	%[r0], %[r0], %[r1]\n"
			"	or	%[r0], %[r0], %[r2]\n"
			"	srl	%[r0], %[r0], 16\n"
			"	bnez	%[r0], 2f\n"
			"	addiu	%[src], %[src], 8\n"
			"3:\n"
#ifndef NO_PREF4
			"	pref	4, 0(%[q])\n"
#endif
			"	sh	%[d0], -8(%[dest])\n"
			"	sh	%[d1], -6(%[dest])\n"
			"	sh	%[d3], -2(%[dest])\n"
			"	bne	%[dest], %[end], 1b\n"
			"	sh	%[d2], -4(%[dest])\n"
			"	b	4f\n"
			"	nop\n"
			"2:	addu	%[r1], %[d0], %[bias]\n"
			"	srl	%[r1], %[r1], 16\n"
			"	sra	%[r2], %[d0], 31\n"
			"	xori	%[r2], %[r2], 0x7fff\n"
			"	movn	%[d0], %[r2], %[r1]\n"
			"	addu	%[r1], %[d1], %[bias]\n"
			"	srl	%[r1], %[r1], 16\n"
			"	sra	%[r2], %[d1], 31\n"
			"	xori	%[r2], %[r2], 0x7fff\n"
			"	movn	%[d1], %[r2], %[r1]\n"
			"	addu	%[r1], %[d2], %[bias]\n"
			"	srl	%[r1], %[r1], 16\n"
			"	sra	%[r2], %[d2], 31\n"
			"	xori	%[r2], %[r2], 0x7fff\n"
			"	movn	%[d2], %[r2], %[r1]\n"
			"	addu	%[r1], %[d3], %[bias]\n"
			"	srl	%[r1], %[r1], 16\n"
			"	sra	%[r2], %[d3], 31\n"
			"	xori	%[r2], %[r2], 0x7fff\n"
			"	movn	%[d3], %[r2], %[r1]\n"
			"	b	3b\n"
			"	nop\n"
			"4:	.set	pop\n"
			: [x0]"=&r"(x0), [x1]"=&r"(x1), [x2]"=&r"(x2), [x3]"=&r"(x3),
			  [d0]"=&r"(d0), [d1]"=&r"(d1), [d2]"=&r"(d2), [d3]"=&r"(d3),
			  [r0]"=&r"(r0), [r1]"=&r"(r1), [r2]"=&r"(r2), [r3]"=&r"(r3),
			  [q]"=&r"(q), [dest]"+r"(dst), [src]"+r"(src)
			: [vol]"r"(volume), [ahead]"r"(ahead), [end]"r"(dst + count), [bias]"r"(32768)
			: "memory", "hi", "lo");
		}
#else
		for ( ; len >= 4; len -= 4 ) {
			int s0 = src[0], s1 = src[1], s2 = src[2], s3 = src[3];
			int d0 = dst[0], d1 = dst[1], d2 = dst[2], d3 = dst[3];
			SCALE_S16(s0, volume);
			SCALE_S16(s1, volume);
			SCALE_S16(s2, volume);
			SCALE_S16(s3, volume);
			d0 += s0;
			d1 += s1;
			d2 += s2;
			d3 += s3;
			if ( OUT_OF_RANGE_S16(d0, d1, d2, d3) ) {
				CLIP_S16(d0);
				CLIP_S16(d1);
				CLIP_S16(d2);
				CLIP_S16(d3);
			}
			dst[0] = d0;
			dst[1] = d1;
			dst[2] = d2;
			dst[3] = d3;
			src += 4;
			dst += 4;
		}
#endif
	}
	for ( ; len > 0; --len ) {
		int d = *dst + *src++ * volume / SDL_MIX_MAXVOLUME;
		CLIP_S16(d);
		*dst++ = d;
	}
}

void SDL_MixAudio (Uint8 *dst, const Uint8 *src, Uint32 len, int volume)
{
	Uint16 format;

	if ( volume == 0 ) {
		return;
	}
	/* Mix the user-level audio format */
	if ( current_audio ) {
		if ( current_audio->convert.needed ) {
			format = current_audio->convert.src_format;
		} else {
			format = current_audio->spec.format;
		}
	} else {
  		/* HACK HACK HACK */
		format = AUDIO_S16;
	}
	switch (format) {

		case AUDIO_U8: {
#if defined(__GNUC__) && defined(__M68000__) && defined(SDL_ASSEMBLY_ROUTINES)
			SDL_MixAudio_m68k_U8((char*)dst,(char*)src,(unsigned long)len,(long)volume,(char *)mix8);
#else
			Uint8 src_sample;

			while ( len-- ) {
				src_sample = *src;
				ADJUST_VOLUME_U8(src_sample, volume);
				*dst = mix8[*dst+src_sample];
				++dst;
				++src;
			}
#endif
		}
		break;

		case AUDIO_S8: {
#if defined(SDL_BUGGY_MMX_MIXERS) /* buggy, so we're disabling them. --ryan. */
#if defined(__GNUC__) && defined(__i386__) && defined(SDL_ASSEMBLY_ROUTINES)
			if (SDL_HasMMX())
			{
				SDL_MixAudio_MMX_S8((char*)dst,(char*)src,(unsigned int)len,(int)volume);
			}
			else
#elif ((defined(_MSC_VER) && defined(_M_IX86)) || defined(__WATCOMC__)) && defined(SDL_ASSEMBLY_ROUTINES)
			if (SDL_HasMMX())
			{
				SDL_MixAudio_MMX_S8_VC((char*)dst,(char*)src,(unsigned int)len,(int)volume);
			}
			else
#endif
#endif

#if defined(__GNUC__) && defined(__M68000__) && defined(SDL_ASSEMBLY_ROUTINES)
			SDL_MixAudio_m68k_S8((char*)dst,(char*)src,(unsigned long)len,(long)volume);
#else
			{
			Sint8 *dst8, *src8;
			Sint8 src_sample;
			int dst_sample;
			const int max_audioval = ((1<<(8-1))-1);
			const int min_audioval = -(1<<(8-1));

			src8 = (Sint8 *)src;
			dst8 = (Sint8 *)dst;
			while ( len-- ) {
				src_sample = *src8;
				ADJUST_VOLUME(src_sample, volume);
				dst_sample = *dst8 + src_sample;
				if ( dst_sample > max_audioval ) {
					*dst8 = max_audioval;
				} else
				if ( dst_sample < min_audioval ) {
					*dst8 = min_audioval;
				} else {
					*dst8 = dst_sample;
				}
				++dst8;
				++src8;
			}
			}
#endif
		}
		break;

		case AUDIO_S16LSB: {
#if defined(SDL_BUGGY_MMX_MIXERS) /* buggy, so we're disabling them. --ryan. */
#if defined(__GNUC__) && defined(__i386__) && defined(SDL_ASSEMBLY_ROUTINES)
			if (SDL_HasMMX())
			{
				SDL_MixAudio_MMX_S16((char*)dst,(char*)src,(unsigned int)len,(int)volume);
			}
                        else
#elif ((defined(_MSC_VER) && defined(_M_IX86)) || defined(__WATCOMC__)) && defined(SDL_ASSEMBLY_ROUTINES)
			if (SDL_HasMMX())
			{
				SDL_MixAudio_MMX_S16_VC((char*)dst,(char*)src,(unsigned int)len,(int)volume);
			}
			else
#endif
#endif

#if defined(__GNUC__) && defined(__M68000__) && defined(SDL_ASSEMBLY_ROUTINES)
			SDL_MixAudio_m68k_S16LSB((short*)dst,(short*)src,(unsigned long)len,(long)volume);
#else
			if ( (((uintptr_t)dst | (uintptr_t)src) & 1) == 0 ) {
				SDL_MixAudio_S16((Sint16 *)dst, (const Sint16 *)src, len / 2, volume);
			} else
			{
			Sint16 src1, src2;
			int dst_sample;
			const int max_audioval = ((1<<(16-1))-1);
			const int min_audioval = -(1<<(16-1));

			len /= 2;
			while ( len-- ) {
				src1 = ((src[1])<<8|src[0]);
				ADJUST_VOLUME(src1, volume);
				src2 = ((dst[1])<<8|dst[0]);
				src += 2;
				dst_sample = src1+src2;
				if ( dst_sample > max_audioval ) {
					dst_sample = max_audioval;
				} else
				if ( dst_sample < min_audioval ) {
					dst_sample = min_audioval;
				}
				dst[0] = dst_sample&0xFF;
				dst_sample >>= 8;
				dst[1] = dst_sample&0xFF;
				dst += 2;
			}
			}
#endif
		}
		break;

		case AUDIO_S16MSB: {
#if defined(__GNUC__) && defined(__M68000__) && defined(SDL_ASSEMBLY_ROUTINES)
			SDL_MixAudio_m68k_S16MSB((short*)dst,(short*)src,(unsigned long)len,(long)volume);
#else
			Sint16 src1, src2;
			int dst_sample;
			const int max_audioval = ((1<<(16-1))-1);
			const int min_audioval = -(1<<(16-1));

			len /= 2;
			while ( len-- ) {
				src1 = ((src[0])<<8|src[1]);
				ADJUST_VOLUME(src1, volume);
				src2 = ((dst[0])<<8|dst[1]);
				src += 2;
				dst_sample = src1+src2;
				if ( dst_sample > max_audioval ) {
					dst_sample = max_audioval;
				} else
				if ( dst_sample < min_audioval ) {
					dst_sample = min_audioval;
				}
				dst[1] = dst_sample&0xFF;
				dst_sample >>= 8;
				dst[0] = dst_sample&0xFF;
				dst += 2;
			}
#endif
		}
		break;

		default: /* If this happens... FIXME! */
			SDL_SetError("SDL_MixAudio(): unknown audio format");
			return;
	}
}

