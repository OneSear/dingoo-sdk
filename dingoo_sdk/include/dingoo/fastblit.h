#ifndef __fastblit_h__
#define __fastblit_h__

#include <string.h>
#include <dingoo/cache.h>
#include <dingoo/fastmem.h>

// Copies images of 16-bit pixels. Most often, neither the image nor the part of the screen that it covers are in the cache: while
// a row is copied, the next one is read from memory. Nothing past the last row is asked for: the DMA may be writing there.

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

#endif
