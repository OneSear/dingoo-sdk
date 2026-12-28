#ifndef __fastblit_h__
#define __fastblit_h__

#include <malloc.h>
#include <string.h>
#include <dingoo/cache.h>
#include <dingoo/fastmem.h>
#include <dingoo/mxu.h>

// Copies images of 16-bit pixels. Most often, neither the image nor the part of the screen that it covers are in the cache: while
// a row is copied, the next one is read from memory. Nothing past the last row is asked for: the DMA may be writing there.

// Images from this size, in bytes, start on a cache line: parts of them, such as tiles, then cover fewer lines.
#define IMAGE_ALIGN_MIN 4096

// Memory for the pixels of an image, to give back with free().
static __inline__ void* __image_malloc(size_t inSize) {
	void* tempOut = NULL;
	if(inSize >= IMAGE_ALIGN_MIN)
		tempOut = memalign(DCACHE_LINE_SIZE, inSize);
	return (tempOut != NULL ? tempOut : malloc(inSize)); // Any address will do if there is little memory left.
}

// Do these blocks of memory have nothing in common? The cache lines that an image covers may then be reserved with
// __dcache_line_prepare(), instead of being read.
static __inline__ int __blocks_apart(const void* inA, int32_t inSizeA, const void* inB, int32_t inSizeB) {
	return (((uintptr_t)inB - (uintptr_t)inA) >= (uintptr_t)inSizeA) && (((uintptr_t)inA - (uintptr_t)inB) >= (uintptr_t)inSizeB);
}

// Same as __copy_16bit() for each row. Sizes in pixels, pitches in bytes.
static __inline__ void __copy_16bit_rows(uint8_t* outDest, const uint8_t* inSrc, int32_t inWidth, int32_t inHeight, int32_t inDestPitch, int32_t inSrcPitch) {
	for(; inHeight > 0; inHeight--, outDest += inDestPitch, inSrc += inSrcPitch) {
		uint8_t*       tempDest  = outDest;
		const uint8_t* tempSrc   = inSrc;
		int32_t        tempCount = inWidth;
		uint32_t       a, b, c, d;
		if(inHeight == 1)
			inDestPitch = inSrcPitch = 0;
		if((uintptr_t)tempDest & 2) {
			*(fastmem_half_t*)tempDest = *(const fastmem_half_t*)tempSrc;
			tempDest += 2;
			tempSrc  += 2;
			tempCount--;
		}
		if(((uintptr_t)tempSrc & 2) == 0) {
			for(; tempCount >= 8; tempCount -= 8, tempDest += 16, tempSrc += 16) {
				__dcache_line_fetch(tempSrc + inSrcPitch);
				a = __word_at(tempSrc, 0);
				b = __word_at(tempSrc, 1);
				c = __word_at(tempSrc, 2);
				d = __word_at(tempSrc, 3);
				__dcache_line_fetch(tempDest + inDestPitch);
				__word_at(tempDest, 0) = a;
				__word_at(tempDest, 1) = b;
				__word_at(tempDest, 2) = c;
				__word_at(tempDest, 3) = d;
			}
		} else {
			for(; tempCount >= 8; tempCount -= 8, tempDest += 16, tempSrc += 16) {
				__dcache_line_fetch(tempSrc + inSrcPitch);
				__read_4_words(tempSrc, a, b, c, d);
				__dcache_line_fetch(tempDest + inDestPitch);
				__word_at(tempDest, 0) = a;
				__word_at(tempDest, 1) = b;
				__word_at(tempDest, 2) = c;
				__word_at(tempDest, 3) = d;
			}
		}
		if(tempCount > 0) {
			__dcache_line_fetch(tempSrc + inSrcPitch + (tempCount << 1) - 1);
			__dcache_line_fetch(tempDest + inDestPitch + (tempCount << 1) - 1);
			__copy_16bit(tempDest, tempSrc, tempCount);
		}
	}
}

// Same for rows that cover whole cache lines, after inHead pixels: these lines are not read. Both images must be apart, and
// inDestPitch must be a multiple of the size of a line.
static __inline__ void __copy_16bit_lines(uint8_t* outDest, const uint8_t* inSrc, int32_t inWidth, int32_t inHeight, int32_t inDestPitch, int32_t inSrcPitch, int32_t inHead) {
	int32_t tempLines = ((inWidth - inHead) >> 4);
	int32_t tempTail  = ((inWidth - inHead) & 15);
	for(; inHeight > 0; inHeight--, outDest += inDestPitch, inSrc += inSrcPitch) {
		uint8_t*       tempDest  = outDest;
		const uint8_t* tempSrc   = inSrc;
		int32_t        tempCount = tempLines;
		uint32_t       a, b, c, d;
		if(inHeight == 1)
			inDestPitch = inSrcPitch = 0;
		if(inHead != 0) {
			__dcache_line_fetch(tempSrc + inSrcPitch);
			__dcache_line_fetch(tempDest + inDestPitch);
			if(inHead & 1) {
				*(fastmem_half_t*)tempDest = *(const fastmem_half_t*)tempSrc;
				tempDest += 2;
				tempSrc  += 2;
			}
			if(inHead & 2) {
				__word_at(tempDest, 0) = __word_anywhere(tempSrc, 0);
				tempDest += 4;
				tempSrc  += 4;
			}
			if(inHead & 4) {
				__read_2_words(tempSrc, a, b);
				__word_at(tempDest, 0) = a;
				__word_at(tempDest, 1) = b;
				tempDest += 8;
				tempSrc  += 8;
			}
			if(inHead & 8) {
				__read_4_words(tempSrc, a, b, c, d);
				__word_at(tempDest, 0) = a;
				__word_at(tempDest, 1) = b;
				__word_at(tempDest, 2) = c;
				__word_at(tempDest, 3) = d;
				tempDest += 16;
				tempSrc  += 16;
			}
		}
		if(((uintptr_t)tempSrc & 2) == 0) {
			for(; tempCount != 0; tempCount--, tempDest += 32, tempSrc += 32) {
				__dcache_line_fetch(tempSrc + inSrcPitch);
				a = __word_at(tempSrc, 0);
				b = __word_at(tempSrc, 1);
				c = __word_at(tempSrc, 2);
				d = __word_at(tempSrc, 3);
				__dcache_line_prepare(tempDest);
				__word_at(tempDest, 0) = a;
				__word_at(tempDest, 1) = b;
				__word_at(tempDest, 2) = c;
				__word_at(tempDest, 3) = d;
				a = __word_at(tempSrc, 4);
				b = __word_at(tempSrc, 5);
				c = __word_at(tempSrc, 6);
				d = __word_at(tempSrc, 7);
				__word_at(tempDest, 4) = a;
				__word_at(tempDest, 5) = b;
				__word_at(tempDest, 6) = c;
				__word_at(tempDest, 7) = d;
			}
		} else {
			for(; tempCount != 0; tempCount--, tempDest += 32, tempSrc += 32) {
				__dcache_line_fetch(tempSrc + inSrcPitch);
				__read_4_words(tempSrc, a, b, c, d);
				__dcache_line_prepare(tempDest);
				__word_at(tempDest, 0) = a;
				__word_at(tempDest, 1) = b;
				__word_at(tempDest, 2) = c;
				__word_at(tempDest, 3) = d;
				__read_4_words(tempSrc + 16, a, b, c, d);
				__word_at(tempDest, 4) = a;
				__word_at(tempDest, 5) = b;
				__word_at(tempDest, 6) = c;
				__word_at(tempDest, 7) = d;
			}
		}
		if(tempTail != 0) {
			__dcache_line_fetch(tempSrc + inSrcPitch + (tempTail << 1) - 1);
			__dcache_line_fetch(tempDest + inDestPitch);
			__copy_16bit(tempDest, tempSrc, tempTail);
		}
	}
}

// Copies an image of inWidth x inHeight pixels between two surfaces whose rows are inDestPitch and inSrcPitch bytes apart.
static __inline__ void __copy_16bit_image(void* outDest, const void* inSrc, int32_t inWidth, int32_t inHeight, int32_t inDestPitch, int32_t inSrcPitch) {
	uint8_t*       tempDest  = (uint8_t*)outDest;
	const uint8_t* tempSrc   = (const uint8_t*)inSrc;
	int32_t        tempHead  = ((-(uintptr_t)tempDest & (DCACHE_LINE_SIZE - 1)) >> 1);
	int            tempApart = __blocks_apart(tempDest, (inHeight * inDestPitch), tempSrc, (inHeight * inSrcPitch));
	if((inWidth >= 256) || ((inWidth >= __COPY_16BIT_MAX) && !tempApart)) {
		// The rows may follow each other in memory.
		if(tempApart && (inDestPitch == (inWidth << 1)) && (inSrcPitch == (inWidth << 1))) {
			inWidth *= inHeight;
			inHeight = 1;
		}
		for(; inHeight > 0; inHeight--, tempDest += inDestPitch, tempSrc += inSrcPitch)
			memcpy(tempDest, tempSrc, (inWidth << 1));
	} else if(tempApart && ((inWidth - tempHead) >= 16) && ((inDestPitch & (DCACHE_LINE_SIZE - 1)) == 0))
		__copy_16bit_lines(tempDest, tempSrc, inWidth, inHeight, inDestPitch, inSrcPitch, tempHead);
	else if(inWidth > 0)
		__copy_16bit_rows(tempDest, tempSrc, inWidth, inHeight, inDestPitch, inSrcPitch);
}

// Blending of 16-bit pixels, two at a time. Their six components are split between two words, with enough room between them for
// the products: inLow keeps the components that are already far enough from each other, inHigh the other ones, once shifted by
// 5 bits. Each component becomes ((inSrc * inLevel) + (ioDest * (32 - inLevel))) / 32, rounded down. inSrc is lost.
#if defined(__mips__)
	// The multiplier can only start again after 4 cycles: something else is done meanwhile, which the compiler does not see to.
	#define __blend_16bit_pair(ioDest, inSrc, inLevel, inLow, inHigh)                                  \
		do {                                                                                           \
			uint32_t tempLow, tempDest, tempHigh;                                                      \
			__asm__ __volatile__(                                                                      \
				"and  %2, %0, %6\n\t"                                                                  \
				"and  %3, %1, %6\n\t"                                                                  \
				"subu %2, %2, %3\n\t"                                                                  \
				"mul  %2, %2, %5\n\t"                                                                  \
				"srl  %0, %0, 5\n\t"                                                                   \
				"and  %0, %0, %7\n\t"                                                                  \
				"and  %1, %1, %8\n\t"                                                                  \
				"srl  %4, %1, 5\n\t"                                                                   \
				"subu %0, %0, %4\n\t"                                                                  \
				"mul  %0, %0, %5\n\t"                                                                  \
				"srl  %2, %2, 5\n\t"                                                                   \
				"addu %2, %2, %3\n\t"                                                                  \
				"and  %2, %2, %6\n\t"                                                                  \
				"addu %1, %1, %0\n\t"                                                                  \
				"and  %1, %1, %8\n\t"                                                                  \
				"or   %1, %1, %2"                                                                      \
				: "+r"(inSrc), "+r"(ioDest), "=&r"(tempLow), "=&r"(tempDest), "=&r"(tempHigh)          \
				: "r"(inLevel), "r"(inLow), "r"(inHigh), "r"((inHigh) << 5)                            \
				: "hi", "lo");                                                                         \
		} while(0)
#else
	#define __blend_16bit_pair(ioDest, inSrc, inLevel, inLow, inHigh)                                  \
		do {                                                                                           \
			uint32_t tempLow  = ((ioDest) & (inLow));                                                  \
			uint32_t tempHigh = ((ioDest) & ((inHigh) << 5));                                          \
			tempLow  += (((((inSrc) & (inLow)) - tempLow) * (inLevel)) >> 5);                          \
			tempHigh += ((((inSrc) >> 5) & (inHigh)) - (tempHigh >> 5)) * (inLevel);                   \
			ioDest = ((tempLow & (inLow)) | (tempHigh & ((inHigh) << 5)));                             \
		} while(0)
#endif

// Same for a single pixel, whose components fit in one word.
#define __blend_16bit_one(ioDest, inSrc, inLevel, inLow)                                               \
	do {                                                                                               \
		inSrc  = (((inSrc) | ((inSrc) << 16)) & (inLow));                                              \
		ioDest = (((ioDest) | ((ioDest) << 16)) & (inLow));                                            \
		ioDest += ((((inSrc) - (ioDest)) * (inLevel)) >> 5);                                           \
		ioDest &= (inLow);                                                                             \
		ioDest |= (ioDest) >> 16;                                                                      \
	} while(0)

// The average of two words of one or two pixels, rounded down. inMask leaves out the lowest bit of each component.
#define __average_16bit_pair(inA, inB, inMask) (((inA) & (inB)) + ((((inA) ^ (inB)) & (inMask)) >> 1))

// Blends a row of pixels with those of outDest. When inFetch is set, the pixels that are inDestNext and inSrcNext further, those
// of the next row, are read from memory meanwhile.
static __inline__ void __blend_16bit(uint16_t* outDest, const uint16_t* inSrc, int32_t inCount, uint32_t inLevel, uint32_t inLow, uint32_t inHigh, int inFetch, int32_t inDestNext, int32_t inSrcNext) {
	uint32_t a, b, c, d;
	if(((uintptr_t)outDest & 2) && (inCount > 0)) {
		a = *(inSrc++);
		c = *outDest;
		__blend_16bit_one(c, a, inLevel, inLow);
		*(outDest++) = c;
		inCount--;
	}
	for(; inCount >= 4; inCount -= 4, outDest += 4, inSrc += 4) {
		c = __word_at(outDest, 0);
		d = __word_at(outDest, 1);
		if(inFetch)
			__dcache_line_fetch(inSrc + inSrcNext);
		__read_2_words(inSrc, a, b);
		__blend_16bit_pair(c, a, inLevel, inLow, inHigh);
		if(inFetch) // Far from the other one: it would have to wait for it.
			__dcache_line_fetch(outDest + inDestNext);
		__blend_16bit_pair(d, b, inLevel, inLow, inHigh);
		__word_at(outDest, 0) = c;
		__word_at(outDest, 1) = d;
	}
	if(inCount >= 2) {
		a = __word_anywhere(inSrc, 0);
		c = __word_at(outDest, 0);
		__blend_16bit_pair(c, a, inLevel, inLow, inHigh);
		__word_at(outDest, 0) = c;
		outDest += 2;
		inSrc   += 2;
		inCount -= 2;
	}
	if(inCount > 0) {
		a = *inSrc;
		c = *outDest;
		__blend_16bit_one(c, a, inLevel, inLow);
		*outDest = c;
	}
}

// Same for level 16.
static __inline__ void __average_16bit(uint16_t* outDest, const uint16_t* inSrc, int32_t inCount, uint32_t inMask, int inFetch, int32_t inDestNext, int32_t inSrcNext) {
	uint32_t a, b, c, d;
	if(((uintptr_t)outDest & 2) && (inCount > 0)) {
		a = *(inSrc++);
		c = *outDest;
		*(outDest++) = __average_16bit_pair(a, c, inMask);
		inCount--;
	}
	for(; inCount >= 4; inCount -= 4, outDest += 4, inSrc += 4) {
		c = __word_at(outDest, 0);
		d = __word_at(outDest, 1);
		if(inFetch)
			__dcache_line_fetch(inSrc + inSrcNext);
		__read_2_words(inSrc, a, b);
		__word_at(outDest, 0) = __average_16bit_pair(a, c, inMask);
		if(inFetch)
			__dcache_line_fetch(outDest + inDestNext);
		__word_at(outDest, 1) = __average_16bit_pair(b, d, inMask);
	}
	if(inCount >= 2) {
		a = __word_anywhere(inSrc, 0);
		c = __word_at(outDest, 0);
		__word_at(outDest, 0) = __average_16bit_pair(a, c, inMask);
		outDest += 2;
		inSrc   += 2;
		inCount -= 2;
	}
	if(inCount > 0) {
		a = *inSrc;
		c = *outDest;
		*outDest = __average_16bit_pair(a, c, inMask);
	}
}

// Same as __blend_16bit() for RGB565 pixels, with any level from 0, invisible, to 32, opaque. The MXU does it if it is usable,
// for rows of at least __BLEND_MXU pixels.
#ifdef MPU_JZ4740
#define __BLEND_MXU 32
extern void _blend_rgb565(uint16_t* ioDest, const uint16_t* inSrc, int32_t inCount, uint32_t inLevel, int32_t inDestNext, int32_t inSrcNext);
#endif

static __inline__ void __blend_rgb565(uint16_t* outDest, const uint16_t* inSrc, int32_t inCount, uint32_t inLevel, int32_t inDestNext, int32_t inSrcNext) {
	if(inLevel == 16)
		__average_16bit(outDest, inSrc, inCount, 0xF7DEF7DE, 1, inDestNext, inSrcNext);
#ifdef MPU_JZ4740
	else if(inCount >= __BLEND_MXU)
		_blend_rgb565(outDest, inSrc, inCount, inLevel, inDestNext, inSrcNext);
#endif
	else
		__blend_16bit(outDest, inSrc, inCount, inLevel, 0x07E0F81F, 0x07C0F83F, 1, inDestNext, inSrcNext);
}

#endif
