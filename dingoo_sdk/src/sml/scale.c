#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <dingoo/cache.h>
#include <dingoo/fastmem.h>
#include <dingoo/mxu.h>
#include <sml/scale.h>

// See scale.h for what each pixel is. display_flip() and display_lines() use these functions too.
//
// The pixels of a line are made by groups, each from a few pixels of the image that no other group needs. Two groups are
// computed together, one in each half of a word: this is how two RGB565 pixels are filtered at once. The first pixel of a word
// is its low half, as on both consoles.

// Colors of two pixels, one in each half of a word.
#define _SCALE_HALF_MASK    0xF7DEF7DE // What a shift by 1 bit has to keep of each of red, green and blue,
#define _SCALE_QUARTER_MASK 0x39E739E7 // and what a shift by 2 bits leaves of them.
// The same ones for any format of 16 bits: what follows uses tempHalf and tempQuarter.
typedef struct {
	uint32_t half;
	uint32_t quarter;
	bool     far; // Is the image too large to be in the cache?
} _scale_masks_t;
static const _scale_masks_t _scale_rgb565[2] = { { _SCALE_HALF_MASK, _SCALE_QUARTER_MASK, false }, { _SCALE_HALF_MASK, _SCALE_QUARTER_MASK, true } };
#define _SCALE_FAR 8192 // Pixels from which it is.
// Average of two colors, rounded up.
#define _scale_half(inA, inB)    (((inA) | (inB)) - ((((inA) ^ (inB)) & tempHalf) >> 1))
// A quarter of a color, rounded down, and what is left when it is taken away: three quarters, rounded up. A quarter of one
// color and what another one is left with always fit together.
#define _scale_quarter(inA)      (((inA) >> 2) & tempQuarter)

// Tells GCC that these values are read before anything is done with one of them: a value read from memory can only be used 4
// cycles later.
#define _scale_loaded(inA, inB, inC, inD) __asm__ __volatile__("" : "+r"(inA), "+r"(inB), "+r"(inC), "+r"(inD))

// Same as __dcache_line_prepare() and __dcache_line_fetch() for a line at a constant distance from a pointer: no register
// has to hold its address.
#if defined(MPU_JZ4740) && !defined(NO_PREF30)
	#define _scale_prepare(inPtr, inOffset) __asm__ __volatile__("pref 30, %0" : : "m"(((const uint8_t*)(inPtr))[inOffset]) : "memory")
#else
	#define _scale_prepare(inPtr, inOffset) ((void)(inPtr))
#endif
#if defined(MPU_JZ4740) && !defined(NO_PREF4)
	#define _scale_fetch(inPtr, inOffset) __asm__ __volatile__("pref 4, %0" : : "m"(((const uint8_t*)(inPtr))[inOffset]))
#else
	#define _scale_fetch(inPtr, inOffset) ((void)(inPtr))
#endif

// A function that makes inLines lines that follow each other in the image, inSrcBlock pixels at a time. inAfter is the distance,
// in bytes, from the last of them to the line of the image that will be read next, or 0 if there is none. The image and the
// destination are at multiples of 4 bytes, and so are the distances from a line to the next one.
//
// The lines of the cache that a block fills are reserved rather than read from memory, each one before its first pixel is
// written: all of those that are entirely in the line of the destination, which are one less when it does not start with one.
// The image is asked for one block in advance, the start of the next line with the last block of a line, and never further than
// the last pixel to read. The memory does one thing at a time: these requests are as far from each other as a block allows, and
// those for the image come right after one for the destination, which is the one that makes the processor wait.
#define _SCALE_LINES(inName, inSrcBlock, inDestBlock, inStart, inSteps) \
	static void inName(fastmem_half_t* outDest, int32_t inDestPitch, const fastmem_half_t* inSrc, int32_t inSrcPitch, uint32_t inWidth, uint32_t inLines, int32_t inAfter, const _scale_masks_t* inMasks) { \
		const uint32_t tempHalf    = inMasks->half; \
		const uint32_t tempQuarter = inMasks->quarter; \
		int32_t tempSize = ((inWidth / (inSrcBlock)) * ((inDestBlock) * 2)); /* Bytes of a line of the destination. */ \
		int32_t tempLeft = ((inWidth - (inSrcBlock)) * 2);                   /* From the first block of a line to the last one. */ \
		int32_t tempNext = (inSrcPitch - tempLeft);                          /* From the last block of a line to the next line. */ \
		do { \
			const fastmem_half_t* tempEnd  = (inSrc + inWidth); \
			uint8_t*              tempLine = (uint8_t*)(((uintptr_t)outDest + (DCACHE_LINE_SIZE - 1)) & ~(uintptr_t)(DCACHE_LINE_SIZE - 1)); \
			/* Where tempLine is for the last block, if the last line of that block is not entirely in the destination. */ \
			uint8_t*              tempLast = (tempLine == (uint8_t*)outDest ? NULL : (tempLine + (tempSize - ((inDestBlock) * 2)))); \
			inStart; \
			(void)tempHalf; \
			(void)tempQuarter; \
			if(--inLines == 0) /* With nothing to read after it, the last block asks for itself. */ \
				tempNext = (inAfter == 0 ? 0 : (inAfter - tempLeft)); \
			do { \
				const uint8_t* tempAhead = ((const uint8_t*)inSrc + ((inSrc + (inSrcBlock)) == tempEnd ? tempNext : ((inSrcBlock) * 2))); \
				inSteps; \
				inSrc    += (inSrcBlock); \
				outDest  += (inDestBlock); \
				tempLine += ((inDestBlock) * 2); \
			} while(inSrc != tempEnd); \
			inSrc   = (const fastmem_half_t*)((const uint8_t*)inSrc + (inSrcPitch - (int32_t)(inWidth * 2))); \
			outDest = (fastmem_half_t*)((uint8_t*)outDest + (inDestPitch - tempSize)); \
		} while(inLines != 0); \
	}

// Requests to the cache, for the steps below. The last one of a block may be for a line which goes on after the destination.
#define _prepare(inOffset)      _scale_prepare(tempLine, inOffset)
#define _prepare_last(inOffset) if(tempLine != tempLast) _scale_prepare(tempLine, inOffset)
#define _fetch(inOffset)        _scale_fetch(tempAhead, inOffset)



// 2 pixels make 4: s0, 1/2 of s0 and s1, s1, 1/2 of s1 and s2. The next pixel is needed: w is the word which was read last, and the
// last pixel of a line is its own next one.
#define _scale_double_2(inIndex, inNext, inWord, inFollow, inRequest) \
	do { \
		uint32_t h, n, m; \
		inFollow = (inNext); \
		inRequest; \
		h = (inWord >> 16); \
		n = (h | (inFollow << 16)); \
		m = _scale_half(inWord, n); \
		__word_at(outDest, ((inIndex) * 2) + 1) = m; \
		outDest[(inIndex) * 4]       = inWord; \
		outDest[((inIndex) * 4) + 1] = m; \
		outDest[((inIndex) * 4) + 2] = h; \
	} while(0)
#define _scale_double_4(inIndex, inBefore, inMiddle) \
	_scale_double_2((inIndex) * 2, __word_at(inSrc, ((inIndex) * 2) + 1), tempWord, tempOther, inBefore); \
	_scale_double_2(((inIndex) * 2) + 1, __word_at(inSrc, ((inIndex) * 2) + 2), tempOther, tempWord, inMiddle)

_SCALE_LINES(_scale_lines_1_2, 32, 64, uint32_t tempWord = __word_at(inSrc, 0); uint32_t tempOther,
	_scale_double_4(0, _prepare(0), _fetch(0));
	_scale_double_4(1, (void)0, (void)0);
	_scale_double_4(2, _prepare(32), (void)0);
	_scale_double_4(3, (void)0, (void)0);
	_scale_double_4(4, _prepare(64), _fetch(32));
	_scale_double_4(5, (void)0, (void)0);
	_scale_double_4(6, _prepare_last(96), (void)0);
	_scale_double_2(14, __word_at(inSrc, 15), tempWord, tempOther, (void)0);
	_scale_double_2(15, ((inSrc + 32) == tempEnd ? (tempOther >> 16) : __word_at(inSrc, 16)), tempOther, tempWord, (void)0))



// 4 pixels make 6: s0, 1/2 of s0 and s1, s1, then the same with s2 and s3.
#define _scale_2_3_4(inSrc, outDest, inBefore, inMiddle) \
	do { \
		uint32_t a, b, c, d, m, x, y; \
		inBefore; \
		a = (inSrc)[0]; \
		c = (inSrc)[2]; \
		b = (inSrc)[1]; \
		d = (inSrc)[3]; \
		_scale_loaded(a, b, c, d); \
		inMiddle; \
		x = (a | (c << 16)); \
		y = (b | (d << 16)); \
		m = _scale_half(x, y); \
		(outDest)[0] = a; \
		(outDest)[1] = m; \
		(outDest)[2] = b; \
		(outDest)[3] = c; \
		(outDest)[4] = (m >> 16); \
		(outDest)[5] = d; \
	} while(0)

_SCALE_LINES(_scale_lines_2_3, 32, 48, (void)0,
	_scale_2_3_4(inSrc, outDest, _prepare(0), _fetch(0));
	_scale_2_3_4(inSrc + 4, outDest + 6, (void)0, (void)0);
	_scale_2_3_4(inSrc + 8, outDest + 12, _prepare(32), (void)0);
	_scale_2_3_4(inSrc + 12, outDest + 18, (void)0, (void)0);
	_scale_2_3_4(inSrc + 16, outDest + 24, (void)0, _fetch(32));
	_scale_2_3_4(inSrc + 20, outDest + 30, _prepare_last(64), (void)0);
	_scale_2_3_4(inSrc + 24, outDest + 36, (void)0, (void)0);
	_scale_2_3_4(inSrc + 28, outDest + 42, (void)0, (void)0))



// 6 pixels make 8: s0, 1/4 of s0 and 3/4 of s1, 3/4 of s1 and 1/4 of s2, s2, then the same with s3, s4 and s5.
#define _scale_3_4_6(inSrc, outDest, inBefore, inMiddle) \
	do { \
		uint32_t a, b, c, d, e, f, u, v, x, y, z; \
		inBefore; \
		a = (inSrc)[0]; \
		d = (inSrc)[3]; \
		b = (inSrc)[1]; \
		e = (inSrc)[4]; \
		c = (inSrc)[2]; \
		f = (inSrc)[5]; \
		_scale_loaded(a, d, b, e); \
		__asm__ __volatile__("" : "+r"(c), "+r"(f)); \
		x = (a | (d << 16)); \
		y = (b | (e << 16)); \
		z = (c | (f << 16)); \
		inMiddle; \
		y -= _scale_quarter(y); \
		u = (y + _scale_quarter(x)); \
		v = (y + _scale_quarter(z)); \
		(outDest)[0] = a; \
		(outDest)[1] = u; \
		(outDest)[2] = v; \
		(outDest)[3] = c; \
		__word_at(outDest, 2) = u; \
		(outDest)[4] = d; \
		(outDest)[6] = (v >> 16); \
		(outDest)[7] = f; \
	} while(0)

_SCALE_LINES(_scale_lines_3_4, 48, 64, (void)0,
	_scale_3_4_6(inSrc, outDest, _prepare(0), _fetch(0));
	_scale_3_4_6(inSrc + 6, outDest + 8, (void)0, (void)0);
	_scale_3_4_6(inSrc + 12, outDest + 16, _prepare(32), _fetch(32));
	_scale_3_4_6(inSrc + 18, outDest + 24, (void)0, (void)0);
	_scale_3_4_6(inSrc + 24, outDest + 32, _prepare(64), _fetch(64));
	_scale_3_4_6(inSrc + 30, outDest + 40, (void)0, (void)0);
	_scale_3_4_6(inSrc + 36, outDest + 48, _prepare_last(96), (void)0);
	_scale_3_4_6(inSrc + 42, outDest + 56, (void)0, (void)0))



// 8 pixels make 10: s0, 1/4 of s0 and 3/4 of s1, 1/2 of s1 and s2, 3/4 of s2 and 1/4 of s3, s3, then the same with s4 to s7. The second
// group is in the low half of each word and the first one in its high half: x = (s4, s0), y = (s5, s1), p = (s7, s3) and
// q = (s6, s2) make u = (d6, d1), m = (d7, d2) and v = (d8, d3). A word is written for the pixel in its high half, then the right
// pixel takes the place of its low half: this saves a shift.
#define _scale_4_5_8(inSrc, outDest, inBefore, inMiddle) \
	do { \
		uint32_t a, b, c, d, e, f, g, h, m, p, q, u, v, x, y; \
		inBefore; \
		a = (inSrc)[0]; \
		e = (inSrc)[4]; \
		b = (inSrc)[1]; \
		f = (inSrc)[5]; \
		d = (inSrc)[3]; \
		h = (inSrc)[7]; \
		c = (inSrc)[2]; \
		g = (inSrc)[6]; \
		_scale_loaded(a, e, b, f); \
		_scale_loaded(d, h, c, g); \
		x = (e | (a << 16)); \
		y = (f | (b << 16)); \
		__asm__ __volatile__("" : "+r"(x), "+r"(y)); /* s2 and s6, read last, come after these. */ \
		p = (h | (d << 16)); \
		q = (g | (c << 16)); \
		u = ((y - _scale_quarter(y)) + _scale_quarter(x)); \
		m = _scale_half(y, q); \
		v = ((q - _scale_quarter(q)) + _scale_quarter(p)); \
		inMiddle; \
		__word_at(outDest, 0) = u; \
		(outDest)[0] = a; \
		__word_at(outDest, 1) = v; \
		(outDest)[2] = (m >> 16); \
		(outDest)[4] = d; \
		(outDest)[5] = e; \
		(outDest)[6] = u; \
		(outDest)[7] = m; \
		(outDest)[8] = v; \
		(outDest)[9] = h; \
	} while(0)

_SCALE_LINES(_scale_lines_4_5, 64, 80, (void)0,
	_scale_4_5_8(inSrc, outDest, _prepare(0); _fetch(31), (void)0);
	_scale_4_5_8(inSrc + 8, outDest + 10, (void)0, _prepare(32); _fetch(63));
	_scale_4_5_8(inSrc + 16, outDest + 20, (void)0, _fetch(0));
	_scale_4_5_8(inSrc + 24, outDest + 30, (void)0, _prepare(64));
	_scale_4_5_8(inSrc + 32, outDest + 40, (void)0, _prepare(96); _fetch(95));
	_scale_4_5_8(inSrc + 40, outDest + 50, (void)0, (void)0);
	_scale_4_5_8(inSrc + 48, outDest + 60, (void)0, _prepare_last(128); _fetch(127));
	_scale_4_5_8(inSrc + 56, outDest + 70, (void)0, (void)0))

// The same with the nearest pixels: s0, s1, s1, s2, s3.
#define _scale_4_5_8_nearest(inSrc, outDest, inBefore, inMiddle) \
	do { \
		uint32_t a, b, c, d, e, f, g, h; \
		inBefore; \
		a = (inSrc)[0]; \
		e = (inSrc)[4]; \
		b = (inSrc)[1]; \
		f = (inSrc)[5]; \
		d = (inSrc)[3]; \
		h = (inSrc)[7]; \
		c = (inSrc)[2]; \
		g = (inSrc)[6]; \
		_scale_loaded(a, e, b, f); \
		_scale_loaded(d, h, c, g); \
		inMiddle; \
		(outDest)[0] = a; \
		(outDest)[1] = b; \
		(outDest)[2] = b; \
		(outDest)[3] = c; \
		(outDest)[4] = d; \
		(outDest)[5] = e; \
		(outDest)[6] = f; \
		(outDest)[7] = f; \
		(outDest)[8] = g; \
		(outDest)[9] = h; \
	} while(0)

_SCALE_LINES(_scale_lines_4_5_nearest, 64, 80, (void)0,
	_scale_4_5_8_nearest(inSrc, outDest, _prepare(0); _fetch(31), (void)0);
	_scale_4_5_8_nearest(inSrc + 8, outDest + 10, (void)0, _prepare(32); _fetch(63));
	_scale_4_5_8_nearest(inSrc + 16, outDest + 20, (void)0, _fetch(0));
	_scale_4_5_8_nearest(inSrc + 24, outDest + 30, (void)0, _prepare(64));
	_scale_4_5_8_nearest(inSrc + 32, outDest + 40, (void)0, _prepare(96); _fetch(95));
	_scale_4_5_8_nearest(inSrc + 40, outDest + 50, (void)0, (void)0);
	_scale_4_5_8_nearest(inSrc + 48, outDest + 60, (void)0, _prepare_last(128); _fetch(127));
	_scale_4_5_8_nearest(inSrc + 56, outDest + 70, (void)0, (void)0))



// 12 pixels make 10: 3/4 of s0 and 1/4 of s1, 3/4 of s1 and 1/4 of s2, 1/2 of s2 and s3, 1/4 of s3 and 3/4 of s4, 1/4 of s4 and 3/4 of s5, then
// the same with s6 to s11.
#define _scale_6_5_12(inSrc, outDest, inBefore, inMiddle) \
	do { \
		uint32_t a, b, c, d, e, f, g, h, i, j, k, l, m; \
		inBefore; \
		a = (inSrc)[0]; \
		g = (inSrc)[6]; \
		b = (inSrc)[1]; \
		h = (inSrc)[7]; \
		c = (inSrc)[2]; \
		i = (inSrc)[8]; \
		_scale_loaded(a, g, b, h); \
		a |= (g << 16); \
		b |= (h << 16); \
		c |= (i << 16); \
		g = _scale_quarter(a); \
		h = _scale_quarter(b); \
		i = _scale_quarter(c); \
		a = ((a - g) + h); \
		b = ((b - h) + i); \
		inMiddle; \
		(outDest)[0] = a; \
		(outDest)[1] = b; \
		__word_at(outDest, 2) = a; \
		d = (inSrc)[3]; \
		j = (inSrc)[9]; \
		e = (inSrc)[4]; \
		k = (inSrc)[10]; \
		f = (inSrc)[5]; \
		l = (inSrc)[11]; \
		_scale_loaded(d, j, e, k); \
		d |= (j << 16); \
		e |= (k << 16); \
		f |= (l << 16); \
		m = _scale_half(c, d); \
		k = _scale_quarter(e); \
		l = _scale_quarter(f); \
		j = _scale_quarter(d); \
		e = ((e - k) + j); \
		f = ((f - l) + k); \
		(outDest)[2] = m; \
		__word_at(outDest, 3) = m; \
		(outDest)[3] = e; \
		(outDest)[4] = f; \
		(outDest)[6] = (b >> 16); \
		__word_at(outDest, 4) = f; \
		(outDest)[8] = (e >> 16); \
	} while(0)

_SCALE_LINES(_scale_lines_6_5, 96, 80, (void)0,
	_scale_6_5_12(inSrc, outDest, _prepare(0), _fetch(0));
	_scale_6_5_12(inSrc + 12, outDest + 10, _prepare(32), _fetch(32));
	_scale_6_5_12(inSrc + 24, outDest + 20, (void)0, _fetch(64));
	_scale_6_5_12(inSrc + 36, outDest + 30, _prepare(64), _fetch(96));
	_scale_6_5_12(inSrc + 48, outDest + 40, _prepare(96), (void)0);
	_scale_6_5_12(inSrc + 60, outDest + 50, (void)0, _fetch(128));
	_scale_6_5_12(inSrc + 72, outDest + 60, _prepare_last(128), _fetch(160));
	_scale_6_5_12(inSrc + 84, outDest + 70, (void)0, (void)0))



// 14 pixels make 12: 3/4 of s0 and 1/4 of s1, 3/4 of s1 and 1/4 of s2, 1/2 of s2 and s3, 1/2 of s3 and s4, 1/4 of s4 and 3/4 of s5,
// 1/4 of s5 and 3/4 of s6, then the same with s7 to s13.
#define _scale_7_6_14(inSrc, outDest, inBefore, inMiddle) \
	do { \
		uint32_t a, b, c, d, e, f, g, h, i, j, k, l, m; \
		inBefore; \
		a = (inSrc)[0]; \
		h = (inSrc)[7]; \
		b = (inSrc)[1]; \
		i = (inSrc)[8]; \
		c = (inSrc)[2]; \
		j = (inSrc)[9]; \
		_scale_loaded(a, h, b, i); \
		a |= (h << 16); \
		b |= (i << 16); \
		c |= (j << 16); \
		h = _scale_quarter(a); \
		i = _scale_quarter(b); \
		j = _scale_quarter(c); \
		a = ((a - h) + i); \
		b = ((b - i) + j); \
		inMiddle; \
		(outDest)[0] = a; \
		(outDest)[1] = b; \
		__word_at(outDest, 3) = b; \
		d = (inSrc)[3]; \
		k = (inSrc)[10]; \
		e = (inSrc)[4]; \
		l = (inSrc)[11]; \
		(outDest)[6] = (a >> 16); \
		_scale_loaded(d, k, e, l); \
		d |= (k << 16); \
		e |= (l << 16); \
		f = (inSrc)[5]; \
		m = (inSrc)[12]; \
		g = (inSrc)[6]; \
		h = (inSrc)[13]; \
		c = _scale_half(c, d); \
		d = _scale_half(d, e); \
		f |= (m << 16); \
		g |= (h << 16); \
		e = _scale_quarter(e); \
		m = _scale_quarter(f); \
		h = _scale_quarter(g); \
		f = ((f - m) + e); \
		g = ((g - h) + m); \
		(outDest)[2] = c; \
		(outDest)[3] = d; \
		(outDest)[4] = f; \
		(outDest)[5] = g; \
		__word_at(outDest, 4) = d; \
		(outDest)[8] = (c >> 16); \
		__word_at(outDest, 5) = g; \
		(outDest)[10] = (f >> 16); \
	} while(0)

_SCALE_LINES(_scale_lines_7_6, 112, 96, (void)0,
	_scale_7_6_14(inSrc, outDest, _prepare(0), _fetch(0));
	_scale_7_6_14(inSrc + 14, outDest + 12, _prepare(32), _fetch(32));
	_scale_7_6_14(inSrc + 28, outDest + 24, _prepare(64), _fetch(64));
	_scale_7_6_14(inSrc + 42, outDest + 36, (void)0, _fetch(96));
	_scale_7_6_14(inSrc + 56, outDest + 48, _prepare(96), _fetch(128));
	_scale_7_6_14(inSrc + 70, outDest + 60, _prepare(128), _fetch(160));
	_scale_7_6_14(inSrc + 84, outDest + 72, _prepare_last(160), _fetch(192));
	_scale_7_6_14(inSrc + 98, outDest + 84, (void)0, (void)0))



// 10 pixels make 8: 3/4 of s0 and 1/4 of s1, 1/2 of s1 and s2, 1/2 of s2 and s3, 1/4 of s3 and 3/4 of s4, then the same with s5 to s9.
#define _scale_5_4_10(inSrc, outDest, inBefore, inMiddle) \
	do { \
		uint32_t a, b, c, d, e, f, g, h, i, j; \
		inBefore; \
		a = (inSrc)[0]; \
		f = (inSrc)[5]; \
		b = (inSrc)[1]; \
		g = (inSrc)[6]; \
		c = (inSrc)[2]; \
		h = (inSrc)[7]; \
		d = (inSrc)[3]; \
		i = (inSrc)[8]; \
		e = (inSrc)[4]; \
		j = (inSrc)[9]; \
		_scale_loaded(a, f, b, g); \
		_scale_loaded(c, h, d, i); \
		a |= (f << 16); \
		b |= (g << 16); \
		c |= (h << 16); \
		d |= (i << 16); \
		e |= (j << 16); \
		f = _scale_quarter(a); \
		g = _scale_quarter(b); \
		h = _scale_quarter(d); \
		i = _scale_quarter(e); \
		inMiddle; \
		a = ((a - f) + g); \
		b = _scale_half(b, c); \
		c = _scale_half(c, d); \
		e = ((e - i) + h); \
		(outDest)[0] = a; \
		(outDest)[1] = b; \
		(outDest)[2] = c; \
		(outDest)[3] = e; \
		__word_at(outDest, 2) = b; \
		(outDest)[4] = (a >> 16); \
		__word_at(outDest, 3) = e; \
		(outDest)[6] = (c >> 16); \
	} while(0)

_SCALE_LINES(_scale_lines_5_4, 80, 64, (void)0,
	_scale_5_4_10(inSrc, outDest, _prepare(0), _fetch(0));
	_scale_5_4_10(inSrc + 10, outDest + 8, (void)0, _fetch(32));
	_scale_5_4_10(inSrc + 20, outDest + 16, _prepare(32), _fetch(64));
	_scale_5_4_10(inSrc + 30, outDest + 24, (void)0, (void)0);
	_scale_5_4_10(inSrc + 40, outDest + 32, _prepare(64), _fetch(96));
	_scale_5_4_10(inSrc + 50, outDest + 40, (void)0, _fetch(128));
	_scale_5_4_10(inSrc + 60, outDest + 48, _prepare_last(96), (void)0);
	_scale_5_4_10(inSrc + 70, outDest + 56, (void)0, (void)0))



// 16 pixels make 10: 3/4 of s0 and 1/4 of s1, 1/4 of s1 and 3/4 of s2, 1/2 of s3 and s4, 3/4 of s5 and 1/4 of s6, 1/4 of s6 and 3/4 of s7,
// then the same with s8 to s15.
#define _scale_8_5_16(inSrc, outDest, inBefore, inMiddle) \
	do { \
		uint32_t a, b, c, d, e, f, g, h, i, j, k, l, m; \
		inBefore; \
		a = (inSrc)[0]; \
		i = (inSrc)[8]; \
		b = (inSrc)[1]; \
		j = (inSrc)[9]; \
		c = (inSrc)[2]; \
		k = (inSrc)[10]; \
		_scale_loaded(a, i, b, j); \
		a |= (i << 16); \
		b |= (j << 16); \
		c |= (k << 16); \
		i = _scale_quarter(a); \
		j = _scale_quarter(b); \
		k = _scale_quarter(c); \
		a = ((a - i) + j); \
		c = ((c - k) + j); \
		inMiddle; \
		(outDest)[0] = a; \
		(outDest)[1] = c; \
		__word_at(outDest, 2) = a; \
		d = (inSrc)[3]; \
		l = (inSrc)[11]; \
		e = (inSrc)[4]; \
		m = (inSrc)[12]; \
		(outDest)[6] = (c >> 16); \
		_scale_loaded(d, l, e, m); \
		d |= (l << 16); \
		e |= (m << 16); \
		f = (inSrc)[5]; \
		i = (inSrc)[13]; \
		g = (inSrc)[6]; \
		j = (inSrc)[14]; \
		h = (inSrc)[7]; \
		k = (inSrc)[15]; \
		_scale_loaded(f, i, g, j); \
		d = _scale_half(d, e); \
		f |= (i << 16); \
		g |= (j << 16); \
		h |= (k << 16); \
		i = _scale_quarter(f); \
		j = _scale_quarter(g); \
		k = _scale_quarter(h); \
		f = ((f - i) + j); \
		h = ((h - k) + j); \
		(outDest)[2] = d; \
		(outDest)[7] = (d >> 16); \
		(outDest)[3] = f; \
		(outDest)[4] = h; \
		__word_at(outDest, 4) = h; \
		(outDest)[8] = (f >> 16); \
	} while(0)

_SCALE_LINES(_scale_lines_8_5, 128, 80, (void)0,
	_scale_8_5_16(inSrc, outDest, _prepare(0), _fetch(0));
	_scale_8_5_16(inSrc + 16, outDest + 10, _prepare(32), _fetch(32));
	_scale_8_5_16(inSrc + 32, outDest + 20, (void)0, _fetch(64));
	_scale_8_5_16(inSrc + 48, outDest + 30, _prepare(64), _fetch(96));
	_scale_8_5_16(inSrc + 64, outDest + 40, _prepare(96), _fetch(128));
	_scale_8_5_16(inSrc + 80, outDest + 50, (void)0, _fetch(160));
	_scale_8_5_16(inSrc + 96, outDest + 60, _prepare_last(128), _fetch(192));
	_scale_8_5_16(inSrc + 112, outDest + 70, (void)0, _fetch(224)))



// 8 pixels make 4: 1/2 of s0 and s1, 1/2 of s2 and s3...
#define _scale_2_1_8(inIndex, inBefore) \
	do { \
		uint32_t a, b, c, d, e, f, g, h; \
		inBefore; \
		a = __word_at(inSrc, (inIndex) * 2); \
		b = __word_at(inSrc, ((inIndex) * 2) + 1); \
		c = __word_at(inSrc, ((inIndex) * 2) + 2); \
		d = __word_at(inSrc, ((inIndex) * 2) + 3); \
		_scale_loaded(a, b, c, d); \
		e = ((a & 0xFFFF) | (b << 16)); \
		f = ((a >> 16) | (b & 0xFFFF0000)); \
		g = ((c & 0xFFFF) | (d << 16)); \
		h = ((c >> 16) | (d & 0xFFFF0000)); \
		__word_at(outDest, inIndex)       = _scale_half(e, f); \
		__word_at(outDest, (inIndex) + 1) = _scale_half(g, h); \
	} while(0)

_SCALE_LINES(_scale_lines_2_1, 64, 32, (void)0,
	_scale_2_1_8(0, _prepare(0); _fetch(0));
	_scale_2_1_8(2, (void)0);
	_scale_2_1_8(4, _fetch(32));
	_scale_2_1_8(6, (void)0);
	_scale_2_1_8(8, _prepare_last(32); _fetch(64));
	_scale_2_1_8(10, (void)0);
	_scale_2_1_8(12, _fetch(96));
	_scale_2_1_8(14, (void)0))



// 23 pixels make 20, two at a time, since both pixels of a word can have the same weights without being further than a quarter of a pixel
// from where they should be. The words that follow each other in the image make s0 s1, 1/2 of s2 s3 and s3 s4, 1/4 of s4 s5 and 3/4 of
// s5 s6, s7 s8, 3/4 of s9 s10 and 1/4 of s10 s11, then the same ones backwards: 1/4 of s11 s12 and 3/4 of s12 s13, s14 s15, 3/4 of s16 s17
// and 1/4 of s17 s18, 1/2 of s18 s19 and s19 s20, s21 s22. The next 23 pixels start in the middle of a word.
#define _scale_between(inA, inB) (((inA) >> 16) | ((inB) << 16)) // The second pixel of a word and the first one of the next word.
#define _scale_word(inIndex)     __word_at(inSrc, inIndex)
#define _scale_most(inA, inB)    (((inA) - _scale_quarter(inA)) + _scale_quarter(inB)) // 3/4 of a word and 1/4 of another one.
#define _scale_23_20_46(inWord, inDest, inRequest0, inRequest1, inRequest2, inRequest3, inRequest4, inRequest5) \
	do { \
		uint32_t a, b, c, d, e; \
		inRequest0; \
		a = _scale_word((inWord) + 0); \
		b = _scale_word((inWord) + 1); \
		c = _scale_word((inWord) + 2); \
		d = _scale_word((inWord) + 3); \
		_scale_loaded(a, b, c, d); \
		__word_at(outDest, (inDest) + 0) = a; \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 1) = _scale_half(b, e); \
		e = _scale_between(c, d); \
		__word_at(outDest, (inDest) + 2) = _scale_most(e, c); \
		a = _scale_word((inWord) + 4); \
		b = _scale_word((inWord) + 5); \
		c = _scale_word((inWord) + 6); \
		inRequest1; \
		_scale_loaded(a, b, c, d); \
		__word_at(outDest, (inDest) + 3) = _scale_between(d, a); \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 4) = _scale_most(e, b); \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 5) = _scale_most(c, e); \
		a = _scale_word((inWord) + 7); \
		b = _scale_word((inWord) + 8); \
		c = _scale_word((inWord) + 9); \
		d = _scale_word((inWord) + 10); \
		inRequest2; \
		_scale_loaded(a, b, c, d); \
		__word_at(outDest, (inDest) + 6) = a; \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 7) = _scale_most(b, e); \
		e = _scale_between(c, d); \
		__word_at(outDest, (inDest) + 8) = _scale_half(c, e); \
		a = _scale_word((inWord) + 11); \
		b = _scale_word((inWord) + 12); \
		c = _scale_word((inWord) + 13); \
		inRequest3; \
		_scale_loaded(a, b, c, d); \
		__word_at(outDest, (inDest) + 9) = _scale_between(d, a); \
		__word_at(outDest, (inDest) + 10) = _scale_between(a, b); \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 11) = _scale_half(e, c); \
		a = _scale_word((inWord) + 14); \
		b = _scale_word((inWord) + 15); \
		d = _scale_word((inWord) + 16); \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(c, a); \
		__word_at(outDest, (inDest) + 12) = _scale_most(a, e); \
		__word_at(outDest, (inDest) + 13) = b; \
		a = _scale_word((inWord) + 17); \
		b = _scale_word((inWord) + 18); \
		inRequest4; \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(d, a); \
		__word_at(outDest, (inDest) + 14) = _scale_most(d, e); \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 15) = _scale_most(e, a); \
		a = _scale_word((inWord) + 19); \
		c = _scale_word((inWord) + 20); \
		d = _scale_word((inWord) + 21); \
		inRequest5; \
		_scale_loaded(a, b, c, d); \
		__word_at(outDest, (inDest) + 16) = _scale_between(b, a); \
		e = _scale_between(a, c); \
		__word_at(outDest, (inDest) + 17) = _scale_most(e, c); \
		e = _scale_between(c, d); \
		__word_at(outDest, (inDest) + 18) = _scale_half(e, d); \
		__word_at(outDest, (inDest) + 19) = _scale_word((inWord) + 22); \
	} while(0)

_SCALE_LINES(_scale_lines_23_20, 92, 80, (void)0,
	_scale_23_20_46(0, 0, _prepare(0), _fetch(0), _prepare(32), _fetch(32), _prepare(64), _fetch(64));
	_scale_23_20_46(23, 20, (void)0, _prepare(96); _fetch(96), (void)0, _prepare_last(128); _fetch(128), (void)0, _fetch(160)))


// 18 pixels make 20, two at a time as well. The words that follow each other in the image make s0 s1, 1/4 of s1 s2 and 3/4 of s2 s3, 1/2 of
// s3 s4 and s4 s5, 3/4 of s5 s6 and 1/4 of s6 s7, s7 s8, then the same with s9 to s17.
#define _scale_9_10_18(inWord, inDest, inRequest0, inRequest1, inRequest2) \
	do { \
		uint32_t a, b, c, d, e; \
		inRequest0; \
		a = _scale_word((inWord) + 0); \
		b = _scale_word((inWord) + 1); \
		c = _scale_word((inWord) + 2); \
		d = _scale_word((inWord) + 3); \
		_scale_loaded(a, b, c, d); \
		__word_at(outDest, (inDest) + 0) = a; \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 1) = _scale_most(b, e); \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 2) = _scale_half(e, c); \
		e = _scale_between(c, d); \
		__word_at(outDest, (inDest) + 3) = _scale_most(e, d); \
		inRequest1; \
		a = _scale_word((inWord) + 4); \
		b = _scale_word((inWord) + 5); \
		c = _scale_word((inWord) + 6); \
		_scale_loaded(a, b, c, d); \
		__word_at(outDest, (inDest) + 4) = _scale_between(d, a); \
		__word_at(outDest, (inDest) + 5) = _scale_between(a, b); \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 6) = _scale_most(e, b); \
		a = _scale_word((inWord) + 7); \
		d = _scale_word((inWord) + 8); \
		inRequest2; \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(c, a); \
		__word_at(outDest, (inDest) + 7) = _scale_half(c, e); \
		e = _scale_between(a, d); \
		__word_at(outDest, (inDest) + 8) = _scale_most(a, e); \
		__word_at(outDest, (inDest) + 9) = d; \
	} while(0)

_SCALE_LINES(_scale_lines_9_10, 72, 80, (void)0,
	_scale_9_10_18(0, 0, _prepare(0); _fetch(0), (void)0, _prepare(32); _fetch(32));
	_scale_9_10_18(9, 10, (void)0, _prepare(64); _fetch(64), (void)0);
	_scale_9_10_18(18, 20, (void)0, _prepare(96); _fetch(96), (void)0);
	_scale_9_10_18(27, 30, _prepare_last(128); _fetch(128), (void)0, (void)0))



// 38 pixels make 40, the same way: s0 s1, 1/4 of s1 s2 and 3/4 of s2 s3, of s3 s4 and s4 s5, of s5 s6 and s6 s7, 1/2 of s7 s8 and s8 s9, of
// s9 s10 and s10 s11, 3/4 of s11 s12 and 1/4 of s12 s13, of s13 s14 and s14 s15, of s15 s16 and s16 s17, s17 s18, then the same with s19 to
// s37.
#define _scale_19_20_38(inWord, inDest, inRequest0, inRequest1, inRequest2, inRequest3, inRequest4) \
	do { \
		uint32_t a, b, c, d, e; \
		inRequest0; \
		a = _scale_word((inWord) + 0); \
		b = _scale_word((inWord) + 1); \
		c = _scale_word((inWord) + 2); \
		d = _scale_word((inWord) + 3); \
		_scale_loaded(a, b, c, d); \
		__word_at(outDest, (inDest) + 0) = a; \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 1) = _scale_most(b, e); \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 2) = _scale_most(c, e); \
		e = _scale_between(c, d); \
		__word_at(outDest, (inDest) + 3) = _scale_most(d, e); \
		inRequest1; \
		a = _scale_word((inWord) + 4); \
		b = _scale_word((inWord) + 5); \
		c = _scale_word((inWord) + 6); \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(d, a); \
		__word_at(outDest, (inDest) + 4) = _scale_half(e, a); \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 5) = _scale_half(e, b); \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 6) = _scale_most(e, c); \
		a = _scale_word((inWord) + 7); \
		b = _scale_word((inWord) + 8); \
		d = _scale_word((inWord) + 9); \
		inRequest2; \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(c, a); \
		__word_at(outDest, (inDest) + 7) = _scale_most(e, a); \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 8) = _scale_most(e, b); \
		__word_at(outDest, (inDest) + 9) = _scale_between(b, d); \
		a = _scale_word((inWord) + 10); \
		b = _scale_word((inWord) + 11); \
		c = _scale_word((inWord) + 12); \
		_scale_loaded(a, b, c, d); \
		__word_at(outDest, (inDest) + 10) = _scale_between(d, a); \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 11) = _scale_most(e, a); \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 12) = _scale_most(e, b); \
		inRequest3; \
		a = _scale_word((inWord) + 13); \
		b = _scale_word((inWord) + 14); \
		d = _scale_word((inWord) + 15); \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(c, a); \
		__word_at(outDest, (inDest) + 13) = _scale_most(e, c); \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 14) = _scale_half(a, e); \
		e = _scale_between(b, d); \
		__word_at(outDest, (inDest) + 15) = _scale_half(b, e); \
		a = _scale_word((inWord) + 16); \
		b = _scale_word((inWord) + 17); \
		c = _scale_word((inWord) + 18); \
		inRequest4; \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(d, a); \
		__word_at(outDest, (inDest) + 16) = _scale_most(d, e); \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 17) = _scale_most(a, e); \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 18) = _scale_most(b, e); \
		__word_at(outDest, (inDest) + 19) = c; \
	} while(0)

_SCALE_LINES(_scale_lines_19_20, 76, 80, (void)0,
	_scale_19_20_38(0, 0, _prepare(0); _fetch(0), (void)0, _prepare(32); _fetch(32), _prepare(64); _fetch(64), (void)0);
	_scale_19_20_38(19, 20, (void)0, _prepare(96); _fetch(96), (void)0, _prepare_last(128); _fetch(128), (void)0))



// 42 pixels make 40, the same way: s0 s1, 3/4 of s2 s3 and 1/4 of s3 s4, of s4 s5 and s5 s6, of s6 s7 and s7 s8, 1/2 of s8 s9 and s9 s10, of
// s10 s11 and s11 s12, 1/4 of s12 s13 and 3/4 of s13 s14, of s14 s15 and s15 s16, of s16 s17 and s17 s18, s19 s20, then the same with s21 to
// s41.
#define _scale_21_20_42(inWord, inDest, inRequest0, inRequest1, inRequest2, inRequest3, inRequest4) \
	do { \
		uint32_t a, b, c, d, e; \
		inRequest0; \
		a = _scale_word((inWord) + 0); \
		b = _scale_word((inWord) + 1); \
		c = _scale_word((inWord) + 2); \
		d = _scale_word((inWord) + 3); \
		_scale_loaded(a, b, c, d); \
		__word_at(outDest, (inDest) + 0) = a; \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 1) = _scale_most(b, e); \
		e = _scale_between(c, d); \
		__word_at(outDest, (inDest) + 2) = _scale_most(c, e); \
		a = _scale_word((inWord) + 4); \
		b = _scale_word((inWord) + 5); \
		c = _scale_word((inWord) + 6); \
		inRequest1; \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(d, a); \
		__word_at(outDest, (inDest) + 3) = _scale_most(d, e); \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 4) = _scale_half(a, e); \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 5) = _scale_half(b, e); \
		a = _scale_word((inWord) + 7); \
		b = _scale_word((inWord) + 8); \
		d = _scale_word((inWord) + 9); \
		inRequest2; \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(c, a); \
		__word_at(outDest, (inDest) + 6) = _scale_most(e, c); \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 7) = _scale_most(e, a); \
		e = _scale_between(b, d); \
		__word_at(outDest, (inDest) + 8) = _scale_most(e, b); \
		a = _scale_word((inWord) + 10); \
		b = _scale_word((inWord) + 11); \
		c = _scale_word((inWord) + 12); \
		_scale_loaded(a, b, c, d); \
		__word_at(outDest, (inDest) + 9) = _scale_between(d, a); \
		__word_at(outDest, (inDest) + 10) = _scale_between(a, b); \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 11) = _scale_most(e, c); \
		a = _scale_word((inWord) + 13); \
		b = _scale_word((inWord) + 14); \
		d = _scale_word((inWord) + 15); \
		inRequest3; \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(c, a); \
		__word_at(outDest, (inDest) + 12) = _scale_most(e, a); \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 13) = _scale_most(e, b); \
		e = _scale_between(b, d); \
		__word_at(outDest, (inDest) + 14) = _scale_half(e, d); \
		a = _scale_word((inWord) + 16); \
		b = _scale_word((inWord) + 17); \
		c = _scale_word((inWord) + 18); \
		inRequest4; \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(d, a); \
		__word_at(outDest, (inDest) + 15) = _scale_half(e, a); \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 16) = _scale_most(b, e); \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 17) = _scale_most(c, e); \
		a = _scale_word((inWord) + 19); \
		b = _scale_word((inWord) + 20); \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(c, a); \
		__word_at(outDest, (inDest) + 18) = _scale_most(a, e); \
		__word_at(outDest, (inDest) + 19) = b; \
	} while(0)

_SCALE_LINES(_scale_lines_21_20, 84, 80, (void)0,
	_scale_21_20_42(0, 0, _prepare(0); _fetch(0), _prepare(32); _fetch(32), (void)0, _prepare(64); _fetch(64), (void)0);
	_scale_21_20_42(21, 20, (void)0, _prepare(96); _fetch(96), (void)0, _prepare_last(128); _fetch(128), _fetch(160)))



// 22 pixels make 20, the same way: 3/4 of s0 s1 and 1/4 of s1 s2, of s2 s3 and s3 s4, 1/2 of s4 s5 and s5 s6, 1/4 of s6 s7 and 3/4 of s7 s8,
// of s8 s9 and s9 s10, then the same with s11 to s21.
#define _scale_11_10_22(inWord, inDest, inRequest0, inRequest1, inRequest2) \
	do { \
		uint32_t a, b, c, d, e; \
		inRequest0; \
		a = _scale_word((inWord) + 0); \
		b = _scale_word((inWord) + 1); \
		c = _scale_word((inWord) + 2); \
		d = _scale_word((inWord) + 3); \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 0) = _scale_most(a, e); \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 1) = _scale_most(b, e); \
		e = _scale_between(c, d); \
		__word_at(outDest, (inDest) + 2) = _scale_half(c, e); \
		a = _scale_word((inWord) + 4); \
		b = _scale_word((inWord) + 5); \
		c = _scale_word((inWord) + 6); \
		inRequest1; \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(d, a); \
		__word_at(outDest, (inDest) + 3) = _scale_most(e, d); \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 4) = _scale_most(e, a); \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 5) = _scale_most(e, c); \
		a = _scale_word((inWord) + 7); \
		b = _scale_word((inWord) + 8); \
		inRequest2; \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(c, a); \
		__word_at(outDest, (inDest) + 6) = _scale_most(e, a); \
		e = _scale_between(a, b); \
		__word_at(outDest, (inDest) + 7) = _scale_half(e, b); \
		c = _scale_word((inWord) + 9); \
		d = _scale_word((inWord) + 10); \
		_scale_loaded(a, b, c, d); \
		e = _scale_between(b, c); \
		__word_at(outDest, (inDest) + 8) = _scale_most(c, e); \
		e = _scale_between(c, d); \
		__word_at(outDest, (inDest) + 9) = _scale_most(d, e); \
	} while(0)

_SCALE_LINES(_scale_lines_11_10, 88, 80, (void)0,
	_scale_11_10_22(0, 0, _prepare(0); _fetch(0), (void)0, _prepare(32); _fetch(32));
	_scale_11_10_22(11, 10, (void)0, _prepare(64); _fetch(64), (void)0);
	_scale_11_10_22(22, 20, _fetch(96), _prepare(96), _fetch(128));
	_scale_11_10_22(33, 30, _prepare_last(128); _fetch(160), (void)0, (void)0))



// 14 pixels make 10: 3/4 of s0 and 1/4 of s1, 1/2 of s1 and s2, s3, 1/2 of s4 and s5, 1/4 of s5 and 3/4 of s6, then the same with s7 to s13.
#define _scale_7_5_14(inSrc, outDest, inBefore, inMiddle) \
	do { \
		uint32_t a, b, c, d, e, f, g, h, i, j, k; \
		inBefore; \
		a = (inSrc)[0]; \
		h = (inSrc)[7]; \
		b = (inSrc)[1]; \
		i = (inSrc)[8]; \
		c = (inSrc)[2]; \
		j = (inSrc)[9]; \
		_scale_loaded(a, h, b, i); \
		a |= (h << 16); \
		b |= (i << 16); \
		c |= (j << 16); \
		h = _scale_quarter(a); \
		i = _scale_quarter(b); \
		a = ((a - h) + i); \
		b = _scale_half(b, c); \
		inMiddle; \
		(outDest)[0] = a; \
		(outDest)[1] = b; \
		__word_at(outDest, 2) = a; \
		(outDest)[6] = (b >> 16); \
		d = (inSrc)[3]; \
		h = (inSrc)[10]; \
		e = (inSrc)[4]; \
		i = (inSrc)[11]; \
		f = (inSrc)[5]; \
		j = (inSrc)[12]; \
		g = (inSrc)[6]; \
		k = (inSrc)[13]; \
		(outDest)[2] = d; \
		(outDest)[7] = h; \
		_scale_loaded(e, i, f, j); \
		e |= (i << 16); \
		f |= (j << 16); \
		g |= (k << 16); \
		e = _scale_half(e, f); \
		i = _scale_quarter(f); \
		j = _scale_quarter(g); \
		g = ((g - j) + i); \
		(outDest)[3] = e; \
		(outDest)[4] = g; \
		__word_at(outDest, 4) = g; \
		(outDest)[8] = (e >> 16); \
	} while(0)

_SCALE_LINES(_scale_lines_7_5, 112, 80, (void)0,
	_scale_7_5_14(inSrc, outDest, _prepare(0), _fetch(0));
	_scale_7_5_14(inSrc + 14, outDest + 10, _prepare(32), _fetch(32));
	_scale_7_5_14(inSrc + 28, outDest + 20, (void)0, _fetch(64));
	_scale_7_5_14(inSrc + 42, outDest + 30, _prepare(64), _fetch(96));
	_scale_7_5_14(inSrc + 56, outDest + 40, _prepare(96), _fetch(128));
	_scale_7_5_14(inSrc + 70, outDest + 50, (void)0, _fetch(160));
	_scale_7_5_14(inSrc + 84, outDest + 60, _prepare_last(128), _fetch(192));
	_scale_7_5_14(inSrc + 98, outDest + 70, (void)0, (void)0))



// 16 pixels, as they are.
#define _scale_copy_16(inBefore) \
	do { \
		uint32_t a, b, c, d, e, f, g, h; \
		inBefore; \
		a = __word_at(inSrc, 0); \
		b = __word_at(inSrc, 1); \
		c = __word_at(inSrc, 2); \
		d = __word_at(inSrc, 3); \
		e = __word_at(inSrc, 4); \
		f = __word_at(inSrc, 5); \
		g = __word_at(inSrc, 6); \
		h = __word_at(inSrc, 7); \
		_scale_loaded(a, b, c, d); \
		_scale_loaded(e, f, g, h); \
		__word_at(outDest, 0) = a; \
		__word_at(outDest, 1) = b; \
		__word_at(outDest, 2) = c; \
		__word_at(outDest, 3) = d; \
		__word_at(outDest, 4) = e; \
		__word_at(outDest, 5) = f; \
		__word_at(outDest, 6) = g; \
		__word_at(outDest, 7) = h; \
	} while(0)

// This takes less time than reading a line from memory. When that has to be done, the whole line of the destination is reserved
// first: what this sends from the cache to memory then goes there at once, instead of between two reads. The memory loses time
// each time it goes from a place to another one of the same quarter.
_SCALE_LINES(_scale_lines_1_1, 16, 16,
	if(inMasks->far) { \
		uint8_t* tempWhole = tempLine; \
		uint8_t* tempStop  = (uint8_t*)(((uintptr_t)outDest + tempSize) & ~(uintptr_t)(DCACHE_LINE_SIZE - 1)); \
		for(; tempWhole != tempStop; tempWhole += DCACHE_LINE_SIZE) \
			_scale_prepare(tempWhole, 0); \
	},
	_scale_copy_16(_prepare_last(0); _fetch(0)))



// 4 words of the average of two lines.
#define _scale_average_4(inIndex) \
	a = __word_at(inA, inIndex); \
	b = __word_at(inB, inIndex); \
	c = __word_at(inA, (inIndex) + 1); \
	d = __word_at(inB, (inIndex) + 1); \
	e = __word_at(inA, (inIndex) + 2); \
	f = __word_at(inB, (inIndex) + 2); \
	g = __word_at(inA, (inIndex) + 3); \
	h = __word_at(inB, (inIndex) + 3); \
	_scale_loaded(a, b, c, d); \
	_scale_loaded(e, f, g, h); \
	__word_at(outLine, inIndex)       = _scale_half(a, b); \
	__word_at(outLine, (inIndex) + 1) = _scale_half(c, d); \
	__word_at(outLine, (inIndex) + 2) = _scale_half(e, f); \
	__word_at(outLine, (inIndex) + 3) = _scale_half(g, h)

// outLine becomes the average of two lines of inWidth pixels, a multiple of 8, rounded up. Both were just made: they are in the
// cache.
static void _scale_average_8(fastmem_half_t* outLine, const fastmem_half_t* inA, const fastmem_half_t* inB) __attribute__((noinline));
static void _scale_average_8(fastmem_half_t* outLine, const fastmem_half_t* inA, const fastmem_half_t* inB) {
	const uint32_t tempHalf = _SCALE_HALF_MASK;
	uint32_t       a, b, c, d, e, f, g, h;
	_scale_average_4(0);
}
static void _scale_average(fastmem_half_t* outLine, const fastmem_half_t* inA, const fastmem_half_t* inB, uint32_t inWidth) {
	const uint32_t tempHalf = _SCALE_HALF_MASK;
	uint32_t       a, b, c, d, e, f, g, h;
	// The lines of the cache which are entirely in the destination are not read from memory, unless it is one of both lines.
	bool           tempWhole = (outLine != inA);
	while(inWidth != 0) {
		if((((uintptr_t)outLine % DCACHE_LINE_SIZE) != 0) || (inWidth < 16)) {
			_scale_average_8(outLine, inA, inB);
			outLine += 8;
			inA     += 8;
			inB     += 8;
			inWidth -= 8;
			continue;
		}
		const fastmem_half_t* tempEnd = (outLine + (inWidth & ~15));
		do {
			if(tempWhole)
				_scale_prepare(outLine, 0);
			_scale_average_4(0);
			_scale_average_4(4);
			outLine += 16;
			inA     += 16;
			inB     += 16;
		} while(outLine != tempEnd);
		inWidth %= 16;
	}
}



// Widths which have a loop: the ones that are in this ratio, when the one of the image is a multiple of block. Lines that keep
// their width are only copied: they may have any one.
struct _scale_loop_t {
	uint8_t src;
	uint8_t dest;
	uint8_t block;
	uint8_t linear; // Is it a smoothed image? 2 when the loop suits both.
	uint8_t align;  // The bits that have to be 0 in the address of the image.
	void  (*lines)(fastmem_half_t* outDest, int32_t inDestPitch, const fastmem_half_t* inSrc, int32_t inSrcPitch, uint32_t inWidth, uint32_t inLines, int32_t inAfter, const _scale_masks_t* inMasks);
};

static const struct _scale_loop_t _scale_loop[] = {
	{ 1, 1,  1, 2, 3, _scale_lines_1_1 },
	{ 1, 2, 32, 1, 3, _scale_lines_1_2 },
	{ 2, 3, 32, 1, 1, _scale_lines_2_3 },
	{ 3, 4, 48, 1, 1, _scale_lines_3_4 },
	{ 4, 5, 64, 1, 1, _scale_lines_4_5 },
	{ 4, 5, 64, 0, 1, _scale_lines_4_5_nearest },
	{ 6, 5, 96, 1, 1, _scale_lines_6_5 },
	{ 7, 6, 112, 1, 1, _scale_lines_7_6 },
	{ 5, 4, 80, 1, 1, _scale_lines_5_4 },
	{ 8, 5, 128, 1, 1, _scale_lines_8_5 },
	{ 2, 1, 64, 1, 3, _scale_lines_2_1 },
	{ 23, 20, 92, 1, 3, _scale_lines_23_20 },
	{ 9, 10, 72, 1, 3, _scale_lines_9_10 },
	{ 19, 20, 76, 1, 3, _scale_lines_19_20 },
	{ 21, 20, 84, 1, 3, _scale_lines_21_20 },
	{ 11, 10, 88, 1, 3, _scale_lines_11_10 },
	{ 7, 5, 112, 1, 1, _scale_lines_7_5 }
};

#define _SCALE_DEST_MAX 320 // Widest destination,
#define _SCALE_SRC_MAX  640 // and widest image.
#define _SCALE_COPY     16  // Pixels that _scale_lines_1_1() copies at a time.

// Line of the destination before the next one to write.
#define _SCALE_BLEND 1 // It is still to be made, with the line before it and the next one.
#define _SCALE_MIX   2 // It is to be mixed with the next line of the image, which is not shown by itself.

// Position of the first line of the destination, when the height changes: each one shows the line of the image that is under its
// middle. Between two lines, a smoothed image takes the first one, which is then mixed with the other one.
static inline uint32_t _scale_first(const scale_image* inImage) {
	return ((inImage->step - inImage->linear) >> 1);
}

bool scale_begin(scale_image* outImage, uint16_t* outDest, int32_t inDestPitch, uint32_t inDestWidth, uint32_t inDestLines, uint32_t inSrcWidth, uint32_t inSrcLines, bool inLinear) {
	const struct _scale_loop_t* tempLoop = _scale_loop;
	const struct _scale_loop_t* tempEnd  = (_scale_loop + (sizeof(_scale_loop) / sizeof(_scale_loop[0])));
	if((inDestWidth == 0) || (inDestWidth > _SCALE_DEST_MAX) || (inSrcWidth > _SCALE_SRC_MAX) || (inDestLines == 0) || (inDestLines > 0xFFFF) || (inSrcLines == 0) || (inSrcLines > 0xFFFF))
		return false;
	while(((inSrcWidth * tempLoop->dest) != (inDestWidth * tempLoop->src)) || ((inSrcWidth % tempLoop->block) != 0) || (tempLoop->linear == !inLinear)) {
		if(++tempLoop == tempEnd)
			return false;
	}
	outImage->dest      = (uint8_t*)outDest;
	outImage->destPitch = inDestPitch;
	outImage->destWidth = inDestWidth;
	outImage->destLines = inDestLines;
	outImage->srcWidth  = inSrcWidth;
	outImage->srcLines  = inSrcLines;
	outImage->line      = 0;
	outImage->pos       = 0;
	outImage->step      = 0x10000;
	outImage->state     = 0;
	outImage->far       = false;
	outImage->linear    = inLinear;
	outImage->loop      = tempLoop;
	// Can the loop write each line where it goes?
	outImage->aligned   = (((((uintptr_t)outDest | (uintptr_t)inDestPitch) & 3) == 0) && ((tempLoop->src != tempLoop->dest) || ((inSrcWidth % _SCALE_COPY) == 0)));
	if(inDestLines != inSrcLines) {
		outImage->step = ((inSrcLines << 16) / inDestLines);
		outImage->pos  = _scale_first(outImage);
	}
	return true;
}

// Seldom: lines that do not start with a word are moved, before or after.
static void _scale_make_moved(const scale_image* inImage, uint8_t* outDest, const uint8_t* inSrc, int32_t inSrcPitch, uint32_t inCount, const _scale_masks_t* inMasks) __attribute__((noinline));
static void _scale_make_moved(const scale_image* inImage, uint8_t* outDest, const uint8_t* inSrc, int32_t inSrcPitch, uint32_t inCount, const _scale_masks_t* inMasks) {
	const struct _scale_loop_t* tempLoop = inImage->loop;
	uint32_t tempSrc[_SCALE_SRC_MAX / 2], tempDest[_SCALE_DEST_MAX / 2];
	for(; inCount != 0; inCount--, inSrc += inSrcPitch, outDest += inImage->destPitch) {
		if(tempLoop->src == tempLoop->dest) {
			memcpy(outDest, inSrc, (inImage->srcWidth * 2));
			continue;
		}
		const uint8_t* tempLine = inSrc;
		if((uintptr_t)inSrc & tempLoop->align) {
			memcpy(tempSrc, inSrc, (inImage->srcWidth * 2));
			tempLine = (const uint8_t*)tempSrc;
		}
		if(((uintptr_t)outDest & 3) == 0) {
			tempLoop->lines((fastmem_half_t*)outDest, 0, (const fastmem_half_t*)tempLine, 0, inImage->srcWidth, 1, 0, inMasks);
		} else {
			tempLoop->lines((fastmem_half_t*)tempDest, 0, (const fastmem_half_t*)tempLine, 0, inImage->srcWidth, 1, 0, inMasks);
			memcpy(outDest, tempDest, (inImage->destWidth * 2));
		}
	}
}

// Makes inCount lines that follow each other in the image, in the destination or at the start of a line of the cache. inAfter is
// the distance in bytes from the last of them to the line of the image that will be read next, or 0.
static inline void _scale_make(const scale_image* inImage, uint8_t* outDest, const uint8_t* inSrc, int32_t inSrcPitch, uint32_t inCount, int32_t inAfter) {
	const struct _scale_loop_t* tempLoop = inImage->loop;
	if(inImage->aligned && ((((uintptr_t)inSrc | (uintptr_t)inSrcPitch) & tempLoop->align) == 0))
		tempLoop->lines((fastmem_half_t*)outDest, inImage->destPitch, (const fastmem_half_t*)inSrc, inSrcPitch, inImage->srcWidth, inCount, inAfter, &_scale_rgb565[inImage->far]);
	else
		_scale_make_moved(inImage, outDest, inSrc, inSrcPitch, inCount, &_scale_rgb565[0]);
}

// The average of two lines of the destination, at even addresses. outDest may be inA.
static void _scale_mix(uint8_t* outDest, const uint8_t* inA, const uint8_t* inB, uint32_t inWidth) {
	if(((((uintptr_t)outDest | (uintptr_t)inA | (uintptr_t)inB) & 3) | (inWidth & 7)) == 0) {
		_scale_average((fastmem_half_t*)outDest, (const fastmem_half_t*)inA, (const fastmem_half_t*)inB, inWidth);
		return;
	}
	const uint32_t tempHalf = _SCALE_HALF_MASK;
	uint32_t       i;
	for(i = 0; i < inWidth; i++) {
		uint32_t a = ((const fastmem_half_t*)inA)[i];
		uint32_t b = ((const fastmem_half_t*)inB)[i];
		((fastmem_half_t*)outDest)[i] = _scale_half(a, b);
	}
}

// This line is not shown by itself: the one that was written last becomes the average of both.
static void _scale_mix_last(const scale_image* inImage, const uint8_t* inSrc) {
	uint32_t    tempSpace[(_SCALE_DEST_MAX / 2) + (DCACHE_LINE_SIZE / 4)];
	uint8_t*    tempMade  = (uint8_t*)(((uintptr_t)tempSpace + (DCACHE_LINE_SIZE - 1)) & ~(uintptr_t)(DCACHE_LINE_SIZE - 1));
	uint8_t*    tempLast  = (inImage->dest - inImage->destPitch);
	_scale_make(inImage, tempMade, inSrc, 0, 1, 0);
	_scale_mix(tempLast, tempLast, tempMade, inImage->destWidth);
}

void scale_seek(scale_image* ioImage, uint32_t inLine) {
	uint32_t tempStep  = ioImage->step;
	uint32_t tempFirst = (tempStep == 0x10000 ? 0 : _scale_first(ioImage));
	uint32_t tempLine  = ((ioImage->pos - tempFirst) / tempStep);     // The line at dest, and
	uint32_t tempLast  = (tempLine + ioImage->destLines);             // the one after the last one.
	// The first line of the destination that shows this one, or one after it.
	uint32_t tempPos  = (inLine << 16);
	uint32_t tempNext = 0;
	if(tempPos > tempFirst) {
		tempNext = ((tempPos - tempFirst) / tempStep);
		if((tempFirst + (tempNext * tempStep)) < tempPos)
			tempNext++;
	}
	if(tempNext > tempLast)
		tempNext = tempLast;
	tempPos = (tempFirst + (tempNext * tempStep));
	ioImage->dest      += ((int32_t)(tempNext - tempLine) * ioImage->destPitch);
	ioImage->destLines  = (tempLast - tempNext);
	ioImage->pos        = tempPos;
	ioImage->line       = inLine;
	ioImage->state      = 0;
	if(!ioImage->linear || (inLine == 0) || (tempNext == 0) || (((tempPos - tempStep) >> 16) != (inLine - 1)))
		return;
	// The line of the image before this one is shown: is it followed by one that needs both?
	if((ioImage->destLines != 0) && ((tempPos >> 16) == inLine)) {
		if((tempNext != 1) && (((tempPos - (2 * tempStep)) >> 16) == (inLine - 1)))
			ioImage->state = _SCALE_BLEND;
	} else if((tempStep > 0x10000) && (inLine < ioImage->srcLines)) {
		ioImage->state = _SCALE_MIX;
	}
}

uint16_t* scale_place(const scale_image* inImage) {
	if((inImage->state == _SCALE_MIX) || (inImage->destLines == 0) || ((inImage->pos >> 16) != inImage->line))
		return NULL;
	return (uint16_t*)inImage->dest;
}

// Same as scale_lines(), for any lines.
static void _scale_lines_any(scale_image* ioImage, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inCount) __attribute__((noinline));
static void _scale_lines_any(scale_image* ioImage, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inCount) {
	const uint8_t* tempSrc   = (const uint8_t*)inSrc;
	uint32_t       tempLine  = ioImage->line; // Line of the image at tempSrc.
	uint32_t       tempEnd   = (tempLine + inCount);
	uint8_t*       tempDest  = ioImage->dest;
	int32_t        tempPitch = ioImage->destPitch;
	uint32_t       tempPos   = ioImage->pos;
	uint32_t       tempStep  = ioImage->step;
	uint32_t       tempLeft  = ioImage->destLines;
	ioImage->far  = ((inCount * ioImage->srcWidth) >= _SCALE_FAR);
	ioImage->line = tempEnd;
	while(tempLine != tempEnd) {
		if(ioImage->state == _SCALE_MIX) {
			ioImage->dest = tempDest;
			if(inSrc != NULL)
				_scale_mix_last(ioImage, tempSrc);
			ioImage->state = 0;
			tempLine++;
			tempSrc += inSrcPitch;
			continue;
		}
		if(tempLeft == 0)
			break;
		if((tempPos >> 16) != tempLine) {
			// Seldom: lines that are not shown.
			uint32_t tempSkip = ((tempPos >> 16) - tempLine);
			if(tempSkip > (tempEnd - tempLine))
				break;
			tempLine += tempSkip;
			tempSrc  += ((int32_t)tempSkip * inSrcPitch);
			continue;
		}

		// The lines of the destination that show lines that follow each other in the image.
		uint32_t tempCount = 0;
		do {
			tempCount++;
			tempPos += tempStep;
		} while(((tempLine + tempCount) != tempEnd) && (tempCount != tempLeft) && ((tempPos >> 16) == (tempLine + tempCount)));
		tempLeft -= tempCount;
		uint32_t tempLast  = (tempLine + tempCount - 1);
		// What is read after them, for them to ask the cache for it.
		uint32_t tempNext  = ((tempPos >> 16) == tempLast ? (tempLast + 1) : (tempPos >> 16));
		int32_t  tempAfter = (((tempNext < tempEnd) && (tempLeft != 0)) ? ((int32_t)(tempNext - tempLast) * inSrcPitch) : 0);
		uint32_t tempMade  = 0;
		if(ioImage->state != 0) {
			// The first one, then the line that was left: the average of the lines around it, while they are in the cache.
			if(inSrc != NULL)
				_scale_make(ioImage, tempDest, tempSrc, 0, 1, (tempCount > 1 ? inSrcPitch : tempAfter));
			_scale_mix((tempDest - tempPitch), (tempDest - (2 * tempPitch)), tempDest, ioImage->destWidth);
			ioImage->state = 0;
			tempMade = 1;
		}
		if((inSrc != NULL) && (tempCount != tempMade))
			_scale_make(ioImage, (tempDest + ((int32_t)tempMade * tempPitch)), (tempSrc + ((int32_t)tempMade * inSrcPitch)), inSrcPitch, (tempCount - tempMade), tempAfter);
		tempDest += ((int32_t)tempCount * tempPitch);
		tempSrc  += ((int32_t)tempCount * inSrcPitch);
		tempLine += tempCount;

		// The last of these lines again, as many times as it is shown.
		while((tempLeft != 0) && ((tempPos >> 16) == tempLast)) {
			tempPos += tempStep;
			tempLeft--;
			if(ioImage->linear && (tempLeft != 0) && ((tempPos >> 16) == (tempLast + 1))) {
				ioImage->state = _SCALE_BLEND; // The last time, it is mixed with the next line of the image.
			} else {
				memcpy(tempDest, (tempDest - tempPitch), (ioImage->destWidth * 2));
			}
			tempDest += tempPitch;
		}
		if(ioImage->linear && (tempStep > 0x10000) && ((tempLast + 1) < ioImage->srcLines) && ((tempLeft == 0) || ((tempPos >> 16) > (tempLast + 1))))
			ioImage->state = _SCALE_MIX;
	}
	ioImage->dest      = tempDest;
	ioImage->pos       = tempPos;
	ioImage->destLines = tempLeft;
}

void scale_lines(scale_image* ioImage, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inCount) {
	uint32_t tempLine = ioImage->line;
	uint32_t tempPos  = ioImage->pos;
	uint32_t tempNext = (tempPos + ioImage->step);
	if((inCount != 1) || (ioImage->state != 0) || (ioImage->destLines <= 1) || ((tempPos >> 16) != tempLine) || ((tempNext >> 16) != (tempLine + 1))) {
		_scale_lines_any(ioImage, inSrc, inSrcPitch, inCount);
		return;
	}
	// Most lines, for a program that gives them one by one: this one is shown once.
	uint8_t* tempDest = ioImage->dest;
	ioImage->line = (tempLine + 1);
	ioImage->pos  = tempNext;
	ioImage->destLines--;
	ioImage->dest = (tempDest + ioImage->destPitch);
	if(inSrc != NULL)
		_scale_make(ioImage, tempDest, (const uint8_t*)inSrc, 0, 1, 0);
}

bool scale_linear(uint16_t* outDest, int32_t inDestPitch, uint32_t inDestWidth, uint32_t inDestLines, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inSrcWidth, uint32_t inSrcLines) {
	scale_image tempImage;
	if(!scale_begin(&tempImage, outDest, inDestPitch, inDestWidth, inDestLines, inSrcWidth, inSrcLines, true))
		return false;
	scale_lines(&tempImage, inSrc, inSrcPitch, inSrcLines);
	return true;
}

void scale_256_nearest(uint16_t* outDest, int32_t inDestPitch, uint32_t inDestLines, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inSrcLines) {
	scale_image tempImage;
	if(scale_begin(&tempImage, outDest, inDestPitch, SCALE_256_DEST, inDestLines, SCALE_256_SRC, inSrcLines, false))
		scale_lines(&tempImage, inSrc, inSrcPitch, inSrcLines);
}

void scale_256_linear(uint16_t* outDest, int32_t inDestPitch, uint32_t inDestLines, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inSrcLines) {
	scale_linear(outDest, inDestPitch, SCALE_256_DEST, inDestLines, inSrc, inSrcPitch, SCALE_256_SRC, inSrcLines);
}



// Images of 16 bits that are not RGB565, for display.c only: their pixels are converted once a line has the width of the destination,
// which takes less time when it becomes narrower. outLine, at the start of a line of the cache, keeps the format of the image, whose masks
// are inHalf and inQuarter. inAfter is the distance in bytes to the line that will be read next, or 0.
void _scale_line_masks(const scale_image* inImage, uint16_t* outLine, const uint16_t* inSrc, int32_t inAfter, uint32_t inHalf, uint32_t inQuarter) {
	const struct _scale_loop_t* tempLoop  = inImage->loop;
	_scale_masks_t              tempMasks = { inHalf, inQuarter, false };
	if(((uintptr_t)inSrc & tempLoop->align) == 0)
		tempLoop->lines((fastmem_half_t*)outLine, 0, (const fastmem_half_t*)inSrc, 0, inImage->srcWidth, 1, inAfter, &tempMasks);
	else
		_scale_make_moved(inImage, (uint8_t*)outLine, (const uint8_t*)inSrc, 0, 1, &tempMasks);
}

// This line of the image is to be mixed with the one before it, when scale_place() gave NULL although ioImage->state is not 0: inMade is
// what it makes, as wide as the destination, once it is converted.
void _scale_line_mix(scale_image* ioImage, const uint16_t* inMade) {
	uint8_t* tempLast = (ioImage->dest - ioImage->destPitch);
	_scale_mix(tempLast, tempLast, (const uint8_t*)inMade, ioImage->destWidth);
	ioImage->state = 0;
	ioImage->line++;
}



// Images of 8 bits, for display.c only: each byte is the number of a color. Instead of making a line of RGB565 pixels and then
// the functions above, the number of a pixel gives a word of a table, which holds two weights of its color. A pixel of the
// destination is then the sum of the high half of a word and of the low half of another one: this takes half the time, or a third of
// it with the MXU, which makes two lines at once. See scale_mxu.S.
//
// The pixels are the ones of the functions above, but for a half: half of the left color is rounded down, and half of the right one
// is rounded up.
enum {
	_SCALE_WHOLE,
	_SCALE_QUARTER,        // Rounded down,
	_SCALE_THREE_QUARTERS, // and what is left when it is taken away.
	_SCALE_HALF_DOWN,
	_SCALE_HALF_UP
};

// Weights in the high and in the low half of the words of a table.
struct _scale_table_t {
	uint8_t high;
	uint8_t low;
};
#define _SCALE_TABLE_QUARTER { _SCALE_WHOLE, _SCALE_QUARTER }   // Three quarters are the difference of both halves of a word,
#define _SCALE_TABLE_HALF    { _SCALE_WHOLE, _SCALE_HALF_DOWN } // and so is the half rounded up.
#define _SCALE_TABLE_RIGHT   { _SCALE_THREE_QUARTERS, _SCALE_HALF_DOWN }
#define _SCALE_TABLE_LEFT    { _SCALE_THREE_QUARTERS, _SCALE_HALF_UP }
#define _SCALE_TABLE_DOWN    { _SCALE_HALF_DOWN, _SCALE_QUARTER }
#define _SCALE_TABLE_UP      { _SCALE_HALF_UP, _SCALE_QUARTER }

// Makes a line of the destination, from the pixels between inSrc and inEnd. The ones at inNext are read from memory meanwhile. When its
// end is not the one of a line of the cache, what comes after it there is lost: see _scale_edge_keep().
typedef void _scale_colors_line_t(fastmem_half_t* outDest, const uint8_t* inSrc, const uint8_t* inEnd, const uint8_t* inNext, const uint32_t* inColors);

// A line of the cache is only reserved before its first pixel is written, and never again. Something else may take its place in the
// cache at any time, an interrupt for example: another request would then make it black, with its pixels.
#define _SCALE_COLORS_LINE(inName, inSrcStep, inDestStep, inStart, inSteps) \
	static void inName(fastmem_half_t* outDest, const uint8_t* inSrc, const uint8_t* inEnd, const uint8_t* inNext, const uint32_t* inColors) { \
		fastmem_half_t* tempLine = (fastmem_half_t*)(((uintptr_t)outDest + (DCACHE_LINE_SIZE - 1)) & ~(uintptr_t)(DCACHE_LINE_SIZE - 1)); \
		inStart; \
		do { \
			if(tempLine < (outDest + (inDestStep))) { \
				_scale_prepare(tempLine, 0); \
				tempLine += (DCACHE_LINE_SIZE / 2); \
			} \
			_scale_fetch(inNext, 0); \
			inSteps; \
			inSrc   += (inSrcStep); \
			inNext  += (inSrcStep); \
			outDest += (inDestStep); \
		} while(inSrc != inEnd); \
	}

#define _color(inTable, inIndex) inColors[((inTable) * 256) + inSrc[inIndex]]
#define _high(inWord)            ((inWord) >> 16)
#define _rest(inWord)            (((inWord) >> 16) - (inWord)) // Three quarters, or the half rounded up. Only the low half counts.

_SCALE_COLORS_LINE(_scale_colors_1_2, 4, 8, uint32_t a = _color(0, 0),
	uint32_t b = _color(0, 1);
	uint32_t c = _color(0, 2);
	uint32_t d = _color(0, 3);
	outDest[0] = _high(a);
	outDest[1] = (a + _rest(b));
	outDest[2] = _high(b);
	outDest[3] = (b + _rest(c));
	a = d;
	if((inSrc + 4) != inEnd) // The last pixel of a line is its own next one.
		a = _color(0, 4);
	outDest[4] = _high(c);
	outDest[5] = (c + _rest(d));
	outDest[6] = _high(d);
	outDest[7] = (d + _rest(a)))

_SCALE_COLORS_LINE(_scale_colors_2_3, 2, 3, (void)0,
	uint32_t a = _color(0, 0);
	uint32_t b = _color(0, 1);
	outDest[0] = _high(a);
	outDest[1] = (a + _rest(b));
	outDest[2] = _high(b))

_SCALE_COLORS_LINE(_scale_colors_3_4, 3, 4, (void)0,
	uint32_t a = _color(0, 0);
	uint32_t b = _color(0, 1);
	uint32_t c = _color(0, 2);
	b = _rest(b);
	outDest[0] = _high(a);
	outDest[1] = (a + b);
	outDest[2] = (c + b);
	outDest[3] = _high(c))

_SCALE_COLORS_LINE(_scale_colors_4_5, 4, 5, (void)0,
	uint32_t a = _color(0, 0);
	uint32_t b = _color(1, 1);
	uint32_t c = _color(2, 2);
	uint32_t d = _color(0, 3);
	outDest[0] = _high(a);
	outDest[1] = (a + _high(b));
	outDest[2] = (b + c);
	outDest[3] = (d + _high(c));
	outDest[4] = _high(d))

_SCALE_COLORS_LINE(_scale_colors_6_5, 6, 5, (void)0,
	uint32_t a = _color(0, 0);
	uint32_t b = _color(0, 1);
	uint32_t c = _color(1, 2);
	uint32_t d = _color(2, 3);
	uint32_t e = _color(0, 4);
	uint32_t f = _color(0, 5);
	outDest[0] = (b + _rest(a));
	outDest[1] = (c + _rest(b));
	outDest[2] = (_high(c) + _high(d));
	outDest[3] = (d + _rest(e));
	outDest[4] = (e + _rest(f)))

_SCALE_COLORS_LINE(_scale_colors_7_6, 7, 6, (void)0,
	uint32_t a = _color(0, 0);
	uint32_t b = _color(0, 1);
	uint32_t c = _color(1, 2);
	uint32_t d = _color(3, 3);
	uint32_t e = _color(2, 4);
	uint32_t f = _color(0, 5);
	uint32_t g = _color(0, 6);
	outDest[0] = (b + _rest(a));
	outDest[1] = (c + _rest(b));
	outDest[2] = (_high(c) + _rest(d));
	outDest[3] = (d + _high(e));
	outDest[4] = (e + _rest(f));
	outDest[5] = (f + _rest(g)))

_SCALE_COLORS_LINE(_scale_colors_5_4, 5, 4, (void)0,
	uint32_t a = _color(0, 0);
	uint32_t b = _color(1, 1);
	uint32_t c = _color(3, 2);
	uint32_t d = _color(2, 3);
	uint32_t e = _color(0, 4);
	outDest[0] = (b + _rest(a));
	outDest[1] = (_high(b) + _rest(c));
	outDest[2] = (c + _high(d));
	outDest[3] = (d + _rest(e)))

// Two lines at once, with the MXU: outDestA and outDestB are multiples of 4, and inEndA is the end of the first line. Both halves of a
// line can be made this way too: inWhole is then 0, instead of 1. The addresses can't tell, since an image often has nothing between its
// lines. The lines of the cache where the first 64 bytes of ioReserveA and ioReserveB start are reserved meanwhile, for the next lines
// to make.
typedef void _scale_colors_pair_t(uint8_t* outDestA, uint8_t* outDestB, const uint8_t* inSrcA, const uint8_t* inSrcB, const uint8_t* inEndA, const uint8_t* inNextA, const uint8_t* inNextB, const uint32_t* inColors, uint8_t* ioReserveA, uint8_t* ioReserveB, uint32_t inWhole);
#if defined(MPU_JZ4740) && !defined(NO_MXU)
extern _scale_colors_pair_t _scale_mxu_1_2, _scale_mxu_2_3, _scale_mxu_3_4, _scale_mxu_4_5, _scale_mxu_6_5, _scale_mxu_7_6, _scale_mxu_5_4;
#define _scale_pair(inName) inName
#else
#define _scale_pair(inName) NULL
#endif

struct _scale_colors_t {
	uint8_t               src;
	uint8_t               dest;
	uint8_t               block;  // How many pixels of a line pair() reads at a time.
	uint8_t               tables; // How many tables both functions need.
	struct _scale_table_t table[4];
	_scale_colors_line_t* line;
	_scale_colors_pair_t* pair;
};

static const struct _scale_colors_t _scale_colors[] = {
	{ 1, 2, 16, 1, { _SCALE_TABLE_HALF }, _scale_colors_1_2, _scale_pair(_scale_mxu_1_2) },
	{ 2, 3, 16, 1, { _SCALE_TABLE_HALF }, _scale_colors_2_3, _scale_pair(_scale_mxu_2_3) },
	{ 3, 4, 12, 1, { _SCALE_TABLE_QUARTER }, _scale_colors_3_4, _scale_pair(_scale_mxu_3_4) },
	{ 4, 5, 16, 3, { _SCALE_TABLE_QUARTER, _SCALE_TABLE_RIGHT, _SCALE_TABLE_LEFT }, _scale_colors_4_5, _scale_pair(_scale_mxu_4_5) },
	{ 6, 5, 24, 3, { _SCALE_TABLE_QUARTER, _SCALE_TABLE_DOWN, _SCALE_TABLE_UP }, _scale_colors_6_5, _scale_pair(_scale_mxu_6_5) },
	{ 7, 6, 28, 4, { _SCALE_TABLE_QUARTER, _SCALE_TABLE_DOWN, _SCALE_TABLE_UP, _SCALE_TABLE_HALF }, _scale_colors_7_6, _scale_pair(_scale_mxu_7_6) },
	{ 5, 4, 20, 4, { _SCALE_TABLE_QUARTER, _SCALE_TABLE_DOWN, _SCALE_TABLE_UP, _SCALE_TABLE_HALF }, _scale_colors_5_4, _scale_pair(_scale_mxu_5_4) }
};

// The one for the widths of an image, or NULL.
static const struct _scale_colors_t* _scale_colors_find(const scale_image* inImage) {
	const struct _scale_colors_t* tempEnd  = (_scale_colors + (sizeof(_scale_colors) / sizeof(_scale_colors[0])));
	const struct _scale_colors_t* tempLoop = _scale_colors;
	while((tempLoop->src != inImage->loop->src) || (tempLoop->dest != inImage->loop->dest)) {
		if(++tempLoop == tempEnd)
			return NULL;
	}
	return (inImage->linear ? tempLoop : NULL);
}

// Bytes that the tables of an image need, from the start of a line of the cache, with the palette they are made from: 0 if there is
// no loop for its widths.
uint32_t _scale_colors_size(const scale_image* inImage) {
	const struct _scale_colors_t* tempLoop = _scale_colors_find(inImage);
	return (tempLoop == NULL ? 0 : ((tempLoop->tables * 1024) + 512));
}

// Makes them from a palette of 256 colors, at a multiple of 4. Without inAll, only the colors that have changed since the last time.
void _scale_colors_update(const scale_image* inImage, uint32_t* ioColors, const uint16_t* inPalette, bool inAll) {
	const struct _scale_colors_t* tempLoop = _scale_colors_find(inImage);
	const fastmem_half_t*         tempNew  = (const fastmem_half_t*)inPalette;
	fastmem_half_t*               tempOld  = (fastmem_half_t*)(ioColors + (tempLoop->tables * 256));
	uint32_t i, j, k;
	for(i = 0; i < 256; i += 8, tempNew += 8, tempOld += 8) {
		uint32_t a = (__word_at(tempNew, 0) ^ __word_at(tempOld, 0));
		uint32_t b = (__word_at(tempNew, 1) ^ __word_at(tempOld, 1));
		uint32_t c = (__word_at(tempNew, 2) ^ __word_at(tempOld, 2));
		uint32_t d = (__word_at(tempNew, 3) ^ __word_at(tempOld, 3));
		if(((a | b | c | d) == 0) && !inAll)
			continue;
		for(j = 0; j < 8; j++) {
			uint32_t tempColor = tempNew[j];
			if((tempColor == tempOld[j]) && !inAll)
				continue;
			tempOld[j] = tempColor;
			uint32_t tempWeight[5];
			tempWeight[_SCALE_WHOLE]          = tempColor;
			tempWeight[_SCALE_QUARTER]        = ((tempColor >> 2) & (_SCALE_QUARTER_MASK & 0xFFFF));
			tempWeight[_SCALE_THREE_QUARTERS] = (tempColor - tempWeight[_SCALE_QUARTER]);
			tempWeight[_SCALE_HALF_DOWN]      = ((tempColor & (_SCALE_HALF_MASK & 0xFFFF)) >> 1);
			tempWeight[_SCALE_HALF_UP]        = (tempColor - tempWeight[_SCALE_HALF_DOWN]);
			for(k = 0; k < tempLoop->tables; k++)
				ioColors[(k * 256) + i + j] = ((tempWeight[tempLoop->table[k].high] << 16) | tempWeight[tempLoop->table[k].low]);
		}
	}
}

// Lines of the destination that _scale_lines_colors() makes together, two at once with the MXU, and what is to be done after that:
// these lines are then still in the cache.
#define _SCALE_BATCH  4
#define _SCALE_HIDDEN 2
#define _SCALE_SPARE  64 // Bytes that ioReserveA and ioReserveB may lose when there is no next line.
typedef struct {
	const struct _scale_colors_t* loop;
	const uint32_t*               colors;
	uint32_t                      width;  // Pixels of a line of the image,
	uint32_t                      bytes;  // and bytes of a line of the destination.
	uint32_t                      edge;   // Bytes that follow it in its last line of the cache.
	bool                          whole;  // Can the lines be made where they go?
	bool                          pairs;  // Two at once?
	bool                          halves; // Can both halves of a line be made at once?
	uint32_t                      lines;
	uint32_t                      mixes;
	uint8_t*                      spare;                  // _SCALE_SPARE bytes, at the start of a line of the cache.
	const uint8_t*                src[_SCALE_BATCH + 2];  // With the two lines that will be read after them.
	uint8_t*                      dest[_SCALE_BATCH + 2]; // With spare, twice.
	struct {
		uint8_t*       dest;
		const uint8_t* a;
		const uint8_t* b; // The line at dest becomes the average of a and b, or a copy of a when this is NULL.
	} mix[_SCALE_BATCH + 1];
} _scale_batch_t;

// What follows a line of the destination in its last line of the cache, which is reserved: this is kept before the line is made,
// then put back.
typedef struct {
	uint32_t word[4];
} __attribute__((may_alias)) _scale_edge_t;

static inline void _scale_edge_copy(void* outTo, const void* inFrom, uint32_t inBytes) {
	if(inBytes == sizeof(_scale_edge_t)) {
		*(_scale_edge_t*)outTo = *(const _scale_edge_t*)inFrom; // An image of 240 pixels in the middle of the screen.
		return;
	}
	uint32_t i;
	for(i = 0; i < (inBytes / 4); i++)
		__word_at(outTo, i) = __word_at(inFrom, i);
}
#define _scale_edge_keep(inBatch, outEdge, inLine) _scale_edge_copy((outEdge), ((inLine) + (inBatch)->bytes), (inBatch)->edge)
#define _scale_edge_back(inBatch, inEdge, outLine) _scale_edge_copy(((outLine) + (inBatch)->bytes), (inEdge), (inBatch)->edge)

// A line of the destination.
static void _scale_batch_line(const _scale_batch_t* inBatch, uint8_t* outDest, const uint8_t* inSrc, const uint8_t* inNext) {
	const uint8_t* tempEnd = (inSrc + inBatch->width);
	if(!inBatch->whole) {
		uint32_t  tempSpace[(_SCALE_DEST_MAX / 2) + (DCACHE_LINE_SIZE / 4)];
		uint32_t* tempMade = (uint32_t*)(((uintptr_t)tempSpace + (DCACHE_LINE_SIZE - 1)) & ~(uintptr_t)(DCACHE_LINE_SIZE - 1));
		inBatch->loop->line((fastmem_half_t*)tempMade, inSrc, tempEnd, inNext, inBatch->colors);
		memcpy(outDest, tempMade, inBatch->bytes);
		return;
	}
	_scale_edge_t tempEdge[2];
	uint8_t*      tempHalf = (outDest + (inBatch->bytes / 2));
	_scale_edge_keep(inBatch, tempEdge, outDest);
	if(inBatch->halves && (((uintptr_t)tempHalf % DCACHE_LINE_SIZE) == 0)) {
		uint32_t tempWidth = (inBatch->width / 2);
		inBatch->loop->pair(outDest, tempHalf, inSrc, (inSrc + tempWidth), (inSrc + tempWidth), inNext, (inNext + tempWidth), inBatch->colors, inBatch->spare, inBatch->spare, 0);
	} else {
		inBatch->loop->line((fastmem_half_t*)outDest, inSrc, tempEnd, inNext, inBatch->colors);
	}
	_scale_edge_back(inBatch, tempEdge, outDest);
}

// Makes all of this. inNextA and inNextB are the next two lines of the image, or NULL.
static void _scale_batch_end(_scale_batch_t* ioBatch, const uint8_t* inNextA, const uint8_t* inNextB) {
	uint32_t tempLines = ioBatch->lines;
	uint32_t i         = 0;
	ioBatch->src[tempLines]      = (inNextA == NULL ? ioBatch->src[0] : inNextA);
	ioBatch->src[tempLines + 1]  = (inNextB == NULL ? ioBatch->src[0] : inNextB);
	ioBatch->dest[tempLines]     = ioBatch->spare;
	ioBatch->dest[tempLines + 1] = ioBatch->spare;
	if(ioBatch->pairs) {
		for(; (i + 2) <= tempLines; i += 2) {
			uint8_t* const*       tempDest = &ioBatch->dest[i];
			const uint8_t* const* tempSrc  = &ioBatch->src[i];
			_scale_edge_t         tempEdge[2][2];
			_scale_edge_keep(ioBatch, tempEdge[0], tempDest[0]);
			_scale_edge_keep(ioBatch, tempEdge[1], tempDest[1]);
			ioBatch->loop->pair(tempDest[0], tempDest[1], tempSrc[0], tempSrc[1], (tempSrc[0] + ioBatch->width), tempSrc[2], tempSrc[3], ioBatch->colors, tempDest[2], tempDest[3], 1);
			_scale_edge_back(ioBatch, tempEdge[0], tempDest[0]);
			_scale_edge_back(ioBatch, tempEdge[1], tempDest[1]);
		}
	}
	for(; i < tempLines; i++)
		_scale_batch_line(ioBatch, ioBatch->dest[i], ioBatch->src[i], ioBatch->src[i + 1]);
	for(i = 0; i < ioBatch->mixes; i++) {
		if(ioBatch->mix[i].b == NULL)
			memcpy(ioBatch->mix[i].dest, ioBatch->mix[i].a, ioBatch->bytes);
		else
			_scale_mix(ioBatch->mix[i].dest, ioBatch->mix[i].a, ioBatch->mix[i].b, (ioBatch->bytes / 2));
	}
	ioBatch->lines = 0;
	ioBatch->mixes = 0;
}

// Same as scale_lines(), for lines of 8 bits: they are inSrcPitch bytes from each other.
void _scale_lines_colors(scale_image* ioImage, const uint8_t* inSrc, int32_t inSrcPitch, uint32_t inCount, const uint32_t* inColors) {
	uint32_t       tempSpace[(_SCALE_HIDDEN * (_SCALE_DEST_MAX / 2)) + ((_SCALE_SPARE + DCACHE_LINE_SIZE) / 4)];
	uint8_t*       tempHidden = (uint8_t*)(((uintptr_t)tempSpace + (DCACHE_LINE_SIZE - 1)) & ~(uintptr_t)(DCACHE_LINE_SIZE - 1));
	uint32_t       tempUsed   = 0; // Bytes there.
	uint8_t*       tempDest   = ioImage->dest;
	int32_t        tempPitch  = ioImage->destPitch;
	uint32_t       tempPos    = ioImage->pos;
	uint32_t       tempStep   = ioImage->step;
	uint32_t       tempLeft   = ioImage->destLines;
	uint32_t       tempLine   = ioImage->line;
	uint32_t       tempEnd    = (tempLine + inCount);
	uint32_t       tempState  = ioImage->state;
	_scale_batch_t tempBatch;
	tempBatch.loop   = _scale_colors_find(ioImage);
	tempBatch.colors = inColors;
	tempBatch.width  = ioImage->srcWidth;
	tempBatch.bytes  = (ioImage->destWidth * 2);
	tempBatch.edge   = ((0 - ((uintptr_t)tempDest + tempBatch.bytes)) % DCACHE_LINE_SIZE);
	tempBatch.spare  = (tempHidden + (_SCALE_HIDDEN * _SCALE_DEST_MAX * 2));
	// Two lines of the destination never share a line of the cache, and they are at multiples of 4.
	tempBatch.whole  = (((((uintptr_t)tempDest | tempPitch) % DCACHE_LINE_SIZE) == 0) && (tempBatch.edge == 0));
	if(!tempBatch.whole)
		tempBatch.whole = (((((uintptr_t)tempDest | tempPitch) % 4) == 0) && ((uint32_t)abs(tempPitch) >= (tempBatch.bytes + (2 * DCACHE_LINE_SIZE))));
	tempBatch.pairs  = (tempBatch.whole && (tempBatch.loop->pair != NULL) && mxu_usable());
	tempBatch.halves = (tempBatch.pairs && ((tempBatch.width % (tempBatch.loop->block * 2)) == 0) && (tempBatch.width >= (uint32_t)(tempBatch.loop->block * 4)));
	tempBatch.lines  = 0;
	tempBatch.mixes  = 0;

	for(; tempLine != tempEnd; tempLine++, inSrc += inSrcPitch) {
		uint8_t* tempPlace = tempDest;
		if(tempState == _SCALE_MIX)
			tempPlace = (tempHidden + tempUsed); // It is not shown by itself.
		else if((tempLeft == 0) || ((tempPos >> 16) != tempLine))
			continue;
		if((tempBatch.lines == _SCALE_BATCH) || (tempUsed == (_SCALE_HIDDEN * _SCALE_DEST_MAX * 2)) || (tempBatch.mixes >= _SCALE_BATCH)) {
			_scale_batch_end(&tempBatch, inSrc, ((tempLine + 1) != tempEnd ? (inSrc + inSrcPitch) : NULL));
			tempUsed = 0;
			if(tempState == _SCALE_MIX)
				tempPlace = tempHidden;
		}
		tempBatch.src[tempBatch.lines]  = inSrc;
		tempBatch.dest[tempBatch.lines] = tempPlace;
		tempBatch.lines++;
		if(tempState != 0) {
			// Either the line that was written last becomes the average of this one and itself, or the one between both was left.
			tempBatch.mix[tempBatch.mixes].dest = (tempDest - tempPitch);
			tempBatch.mix[tempBatch.mixes].a    = (tempState == _SCALE_MIX ? (tempDest - tempPitch) : (tempDest - (2 * tempPitch)));
			tempBatch.mix[tempBatch.mixes].b    = tempPlace;
			tempBatch.mixes++;
			if(tempState == _SCALE_MIX) {
				tempUsed += (_SCALE_DEST_MAX * 2);
				tempState = 0;
				continue;
			}
			tempState = 0;
		}
		tempDest += tempPitch;
		tempPos  += tempStep;
		tempLeft--;
		// The same line again, as many times as it is shown.
		while((tempLeft != 0) && ((tempPos >> 16) == tempLine)) {
			tempPos += tempStep;
			tempLeft--;
			if((tempLeft != 0) && ((tempPos >> 16) == (tempLine + 1))) {
				tempState = _SCALE_BLEND; // The last time, it is mixed with the next line of the image.
			} else {
				if(tempBatch.mixes > _SCALE_BATCH) {
					_scale_batch_end(&tempBatch, NULL, NULL);
					tempUsed = 0;
				}
				tempBatch.mix[tempBatch.mixes].dest = tempDest;
				tempBatch.mix[tempBatch.mixes].a    = (tempDest - tempPitch);
				tempBatch.mix[tempBatch.mixes].b    = NULL;
				tempBatch.mixes++;
			}
			tempDest += tempPitch;
		}
		if((tempStep > 0x10000) && ((tempLine + 1) < ioImage->srcLines) && ((tempLeft == 0) || ((tempPos >> 16) > (tempLine + 1))))
			tempState = _SCALE_MIX;
	}
	if((tempBatch.lines | tempBatch.mixes) != 0)
		_scale_batch_end(&tempBatch, NULL, NULL);
	ioImage->state     = tempState;
	ioImage->line      = tempEnd;
	ioImage->dest      = tempDest;
	ioImage->pos       = tempPos;
	ioImage->destLines = tempLeft;
}
