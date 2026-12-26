#include <stdlib.h>
#include <string.h>
#include <dingoo/slcd.h>
#include <dingoo/cache.h>
#include <dingoo/fastblit.h>
#include <sml/display.h>

#define SCREEN_WIDTH  320
#define SCREEN_HEIGHT 240

// RGB565 color of each value of a pixel, for the formats of 4 and 8 bits that have no palette.
uint16_t* _display_lut[16] = {
	NULL, NULL, NULL, NULL,
	NULL, NULL, NULL, NULL,
	NULL, NULL, NULL, NULL,
	NULL, NULL, NULL, NULL
	};

uintptr_t _display_lut_ref[16] = {
	0, 0, 0, 0,
	0, 0, 0, 0,
	0, 0, 0, 0,
	0, 0, 0, 0
	};

uint8_t _display_format_size[16] = {
	  0,   4,   8,   4,
	  8,   8,  16,  24,
	  8,  16,  16,  32,
	255, 255, 255, 255
	};



// Most of the pixels are made 16 at a time, as many as a line of the cache holds.
#define _DISPLAY_BLOCK (DCACHE_LINE_SIZE >> 1)

// What display_flip() needs to filter or to rotate an image. The arrays start with a line of the cache.
typedef struct {
	uint32_t line[2][SCREEN_WIDTH]; // Last two lines of the image, as wide as the screen: most of them are needed several times.
	uint32_t source[SCREEN_WIDTH + 8]; // A line of the image. One more pixel is read, but it has no weight.
	uint16_t left[SCREEN_WIDTH];
	uint16_t right[SCREEN_WIDTH];
	uint16_t column[_DISPLAY_BLOCK][SCREEN_HEIGHT];
	uint32_t y[2]; // Which lines of the image are in line[].
} _display_work_t;

static bool _display_work_needed(uint32_t inFlags) {
	return ((inFlags & DISPLAY_ROTATE) || ((~inFlags & (DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR)) == 0));
}

static void* _display_work_create() {
	return malloc(sizeof(_display_work_t) + DCACHE_LINE_SIZE);
}

// The one of all the displays that display_create() has made.
static void*    _display_work       = NULL;
static uint32_t _display_work_count = 0;



// Widens a component of inBits bits to 8 bits, by repeating its bits.
static uint32_t _display_component(uint32_t inValue, uint32_t inShift, uint32_t inBits) {
	uint32_t tempOut = (((inValue >> inShift) << (8 - inBits)) & 0xFF);
	for(; inBits < 8; inBits <<= 1)
		tempOut |= (tempOut >> inBits);
	return tempOut;
}

// Creates the table of a format, if it needs one.
static bool _display_lut_create(uint32_t inFormat) {
	uint32_t tempCount = 256;
	uint32_t tempRedShift = 0, tempGreenShift = 0, tempBlueShift = 0;
	uint32_t tempBits = 8, tempBlueBits;
	switch(inFormat) {
		case DISPLAY_FORMAT_GRAY4:
			tempCount = 16;
			tempBits  = 4;
			break;
		case DISPLAY_FORMAT_GRAY8:
			break;
		case DISPLAY_FORMAT_RGB332:
			tempRedShift   = 5;
			tempGreenShift = 2;
			tempBits       = 3;
			break;
		case DISPLAY_FORMAT_RGBA2222:
			tempRedShift   = 6;
			tempGreenShift = 4;
			tempBlueShift  = 2;
			tempBits       = 2;
			break;
		default:
			return true;
	}
	tempBlueBits = (inFormat == DISPLAY_FORMAT_RGB332 ? 2 : tempBits);

	uint16_t* tempLut = (uint16_t*)malloc(tempCount * sizeof(uint16_t));
	if(tempLut == NULL)
		return false;
	uint32_t i;
	for(i = 0; i < tempCount; i++) {
		uint32_t tempRed   = _display_component(i, tempRedShift, tempBits);
		uint32_t tempGreen = _display_component(i, tempGreenShift, tempBits);
		uint32_t tempBlue  = _display_component(i, tempBlueShift, tempBlueBits);
		tempLut[i] = (((tempRed & 0xF8) << 8) | ((tempGreen & 0xFC) << 3) | (tempBlue >> 3));
	}
	_display_lut[inFormat] = tempLut;
	return true;
}



inline uintptr_t _display_buffer_size(display* inDisplay) {
	if(inDisplay == NULL)
		return 0;
	uintptr_t tempBufferSize;
	tempBufferSize = (inDisplay->stride * inDisplay->height);
	tempBufferSize *= _display_format_size[inDisplay->flags & 0xF];
	tempBufferSize = ((tempBufferSize + 7) >> 3);
	if(tempBufferSize & 3)
		tempBufferSize += (4 - (tempBufferSize & 3));
	return tempBufferSize;
}



display* display_create(uint16_t inWidth, uint16_t inHeight, uint16_t inStride, uint32_t inFlags, void* inBuffer, void* inPalette) {
	if((inWidth == 0) || (inHeight == 0))
		return NULL;
	if(((inFlags & 0xF) == 0) || ((inFlags & 0xF) > DISPLAY_FORMAT_LAST))
		return NULL;
	if((inStride != 0) && (inStride < inWidth))
		return NULL;

	if((inFlags & DISPLAY_STRETCH) == 0) {
		if(inFlags & DISPLAY_ROTATE) {
			if((inWidth > SCREEN_HEIGHT) || (inHeight > SCREEN_WIDTH))
				return NULL;
		} else if((inWidth > SCREEN_WIDTH) || (inHeight > SCREEN_HEIGHT))
			return NULL;
	}

	if(inFlags & DISPLAY_DIRECT) {
		if(((inFlags & 0xF) != DISPLAY_FORMAT_RGB565) || (inFlags & (DISPLAY_HFLIP | DISPLAY_VFLIP | DISPLAY_ROTATE)))
			return NULL;
		if((inWidth != SCREEN_WIDTH) || (inHeight != SCREEN_HEIGHT) || ((inStride != 0) && (inStride != SCREEN_WIDTH)))
			return NULL;
		if(inBuffer != NULL)
			return NULL;
	}

	display* tempDisplay = (display*)malloc(sizeof(display));
	if(tempDisplay == NULL)
		return NULL;
	tempDisplay->width   = inWidth;
	tempDisplay->height  = inHeight;
	tempDisplay->stride  = (inStride == 0 ? inWidth : inStride);
	tempDisplay->flags   = inFlags;
	tempDisplay->buffer  = NULL;
	tempDisplay->palette = NULL;
	if(inFlags & DISPLAY_DIRECT)
		tempDisplay->flags |= DISPLAY_BUFFER_STATIC;

	_display_work_count++;
	_display_lut_ref[inFlags & 0xF]++;
	if((_display_lut_ref[inFlags & 0xF] == 1) && !_display_lut_create(inFlags & 0xF)) {
		display_delete(tempDisplay);
		return NULL;
	}
	if((_display_work == NULL) && _display_work_needed(inFlags)) {
		_display_work = _display_work_create();
		if(_display_work == NULL) {
			display_delete(tempDisplay);
			return NULL;
		}
	}

	if((((inFlags & 0xF) == DISPLAY_FORMAT_CLUT4) || ((inFlags & 0xF) == DISPLAY_FORMAT_CLUT8)) && (inPalette != NULL)) {
		if((uintptr_t)inPalette & 0x3) {
			display_delete(tempDisplay);
			return NULL;
		}
		tempDisplay->palette = inPalette;
		tempDisplay->flags |= DISPLAY_PALETTE_STATIC;
	} else {
		// Without a palette from the application, DISPLAY_PALETTE_STATIC has no effect.
		tempDisplay->flags &= ~DISPLAY_PALETTE_STATIC;
		switch(tempDisplay->flags & 0xF) {
			case DISPLAY_FORMAT_CLUT4:
				tempDisplay->palette = malloc(32);
				if(tempDisplay->palette == NULL) {
					display_delete(tempDisplay);
					return NULL;
				}
				break;
			case DISPLAY_FORMAT_CLUT8:
				tempDisplay->palette = malloc(512);
				if(tempDisplay->palette == NULL) {
					display_delete(tempDisplay);
					return NULL;
				}
				break;
			default:
				tempDisplay->palette = NULL;
		}
	}

	if(inFlags & DISPLAY_DIRECT) {
		tempDisplay->buffer = _lcd_get_frame();
	} else if(inBuffer != NULL) {
		if((uintptr_t)inBuffer & 0x3) {
			display_delete(tempDisplay);
			return NULL;
		}
		tempDisplay->buffer = inBuffer;
		tempDisplay->flags |= DISPLAY_BUFFER_STATIC;
	} else {
		// Without a buffer from the application, DISPLAY_BUFFER_STATIC has no effect.
		tempDisplay->flags &= ~DISPLAY_BUFFER_STATIC;
		size_t tempSize = _display_buffer_size(tempDisplay);
		tempDisplay->buffer = __image_malloc(tempSize);
		if(tempDisplay->buffer == NULL) {
			display_delete(tempDisplay);
			return NULL;
		}
		memset(tempDisplay->buffer, 0, tempSize);
	}

	return tempDisplay;
}

display* display_create_fastest() {
	return display_create(SCREEN_WIDTH, SCREEN_HEIGHT, SCREEN_WIDTH, (DISPLAY_FORMAT_RGB565 | DISPLAY_BUFFER_STATIC), NULL, NULL);
}

void display_delete(display* inDisplay) {
	if(inDisplay == NULL)
		return;
	if((inDisplay->flags & DISPLAY_PALETTE_STATIC) == 0)
		free(inDisplay->palette);
	if((inDisplay->flags & DISPLAY_BUFFER_STATIC) == 0)
		free(inDisplay->buffer);
	_display_lut_ref[inDisplay->flags & 0xF]--;
	if(_display_lut_ref[inDisplay->flags & 0xF] == 0) {
		free(_display_lut[inDisplay->flags & 0xF]);
		_display_lut[inDisplay->flags & 0xF] = NULL;
	}
	if(--_display_work_count == 0) {
		free(_display_work);
		_display_work = NULL;
	}
	free(inDisplay);
}



void display_clear(display* inDisplay) {
	if(inDisplay == NULL)
		return;
	memset(inDisplay->buffer, 0x00, _display_buffer_size(inDisplay));
}



// RGB565 colors. The formats of 16 bits are converted two pixels at a time.
#define _display_rgba5551(inC) (((inC) & 0xFFC0FFC0) | (((inC) >> 5) & 0x00200020) | (((inC) >> 1) & 0x001F001F))
#define _display_rgb888(inPtr) ((((inPtr)[0] & 0xF8) << 8) | (((inPtr)[1] & 0xFC) << 3) | ((inPtr)[2] >> 3))

static inline uint32_t _display_rgba4444(uint32_t inC) {
	inC = ((inC & 0xF000F000) | ((inC & 0x0F000F00) >> 1) | ((inC & 0x00F000F0) >> 3));
	return (inC | ((inC >> 4) & 0x08610861));
}

// Only the low half of the result is the color.
static inline uint32_t _display_rgba8888(uint32_t inC) {
	uint32_t tempRedBlue = (inC & 0x00F800F8);
	return ((tempRedBlue << 8) | (tempRedBlue >> 19) | ((inC >> 5) & 0x07E0));
}

// Two pixels of 16 bits, which may not be aligned.
typedef struct {
	uint32_t value;
} __attribute__((packed, may_alias)) _display_pair_t;

// Pixels every inStep, from inPos.
#define _display_next(outValue, inSrc) \
	outValue = (inSrc)[inPos >> 16]; \
	inPos += inStep

// Makes any number of pixels, one by one.
static void _display_pixels(uint16_t* outLine, const uint8_t* inSrc, uint32_t inFormat, const uint16_t* inPalette, uint32_t inPos, uint32_t inStep, uint32_t inCount) {
	const uint8_t* tempSrc;
	uint32_t       i, c;
	switch(inFormat) {
		case DISPLAY_FORMAT_GRAY4:
		case DISPLAY_FORMAT_CLUT4:
			// The first of the two pixels of a byte is in its high half.
			for(; inCount != 0; inCount--, inPos += inStep) {
				i = (inPos >> 16);
				c = (inSrc[i >> 1] >> ((~i & 1) << 2));
				*(outLine++) = inPalette[c & 0xF];
			}
			break;
		case DISPLAY_FORMAT_RGB565:
			for(; inCount != 0; inCount--) {
				_display_next(c, (const uint16_t*)inSrc);
				*(outLine++) = c;
			}
			break;
		case DISPLAY_FORMAT_RGBA5551:
			for(; inCount != 0; inCount--) {
				_display_next(c, (const uint16_t*)inSrc);
				*(outLine++) = _display_rgba5551(c);
			}
			break;
		case DISPLAY_FORMAT_RGBA4444:
			for(; inCount != 0; inCount--) {
				_display_next(c, (const uint16_t*)inSrc);
				*(outLine++) = _display_rgba4444(c);
			}
			break;
		case DISPLAY_FORMAT_RGB888:
			for(; inCount != 0; inCount--, inPos += inStep) {
				tempSrc = &inSrc[(inPos >> 16) * 3];
				*(outLine++) = _display_rgb888(tempSrc);
			}
			break;
		case DISPLAY_FORMAT_RGBA8888:
			for(; inCount != 0; inCount--) {
				_display_next(c, (const uint32_t*)inSrc);
				*(outLine++) = _display_rgba8888(c);
			}
			break;
		default:
			for(; inCount != 0; inCount--) {
				_display_next(c, inSrc);
				*(outLine++) = inPalette[c];
			}
			break;
	}
}

// Makes pixels 16 at a time: when they are a line of the cache, it does not have to be read from memory, since it is entirely
// written. What inAhead reads ahead is always inside of the line of the image.
#define _display_blocks_any(inAhead, inFour) \
	do { \
		uint16_t* tempEnd = (outLine + _DISPLAY_BLOCK); \
		inAhead; \
		do { \
			inFour; \
			outLine += 4; \
		} while(outLine != tempEnd); \
		inCount -= _DISPLAY_BLOCK; \
	} while(inCount != 0)
#define _display_blocks(inAhead, inFour) \
	_display_blocks_any(__dcache_line_prepare(outLine); inAhead, inFour)
#define _display_line_check() \
	if(((uintptr_t)outLine & (DCACHE_LINE_SIZE - 1)) == 0) \
		__dcache_line_prepare(outLine)

// Keeps the compiler from using the first of these values before the last one is read, which would only wait for the memory.
#define _display_loaded(inA, inB, inC, inD) \
	__asm__ __volatile__("" : "+r"(inA), "+r"(inB), "+r"(inC), "+r"(inD))
#define _display_four(inA, inB, inC, inD) \
	outLine[0] = (inA); \
	outLine[1] = (inB); \
	outLine[2] = (inC); \
	outLine[3] = (inD)

// Pixels that follow each other in the image.
static void _display_blocks_copy(uint16_t* outLine, const uint8_t* inSrc, uint32_t inFormat, const uint16_t* inPalette, uint32_t inCount) {
	const uint32_t* tempSrc = (const uint32_t*)inSrc;
	uint32_t        a, b, c, d, tempAhead;
	switch(inFormat) {
		case DISPLAY_FORMAT_GRAY4:
		case DISPLAY_FORMAT_CLUT4:
			_display_blocks((void)0,
				a = inSrc[0];
				c = inSrc[1];
				b = (a & 0xF);
				d = (c & 0xF);
				a = inPalette[a >> 4];
				b = inPalette[b];
				c = inPalette[c >> 4];
				d = inPalette[d];
				_display_four(a, b, c, d);
				inSrc += 2);
			break;
		case DISPLAY_FORMAT_RGBA5551:
			_display_blocks(if(inCount > 32) __dcache_line_fetch(inSrc + 64),
				a = ((const _display_pair_t*)inSrc)[0].value;
				b = ((const _display_pair_t*)inSrc)[1].value;
				((_display_pair_t*)outLine)[0].value = _display_rgba5551(a);
				((_display_pair_t*)outLine)[1].value = _display_rgba5551(b);
				inSrc += 8);
			break;
		case DISPLAY_FORMAT_RGBA4444:
			_display_blocks(if(inCount > 32) __dcache_line_fetch(inSrc + 64),
				a = ((const _display_pair_t*)inSrc)[0].value;
				b = ((const _display_pair_t*)inSrc)[1].value;
				((_display_pair_t*)outLine)[0].value = _display_rgba4444(a);
				((_display_pair_t*)outLine)[1].value = _display_rgba4444(b);
				inSrc += 8);
			break;
		case DISPLAY_FORMAT_RGB888:
			_display_blocks(tempAhead = (inCount > 32 ? 64 : 0),
				__dcache_line_fetch(inSrc + tempAhead);
				_display_four(_display_rgb888(inSrc), _display_rgb888(inSrc + 3), _display_rgb888(inSrc + 6), _display_rgb888(inSrc + 9));
				inSrc += 12);
			break;
		case DISPLAY_FORMAT_RGBA8888:
			_display_blocks(tempAhead = (inCount > 32 ? 16 : 0),
				__dcache_line_fetch(tempSrc + tempAhead);
				a = tempSrc[0];
				b = tempSrc[1];
				c = tempSrc[2];
				d = tempSrc[3];
				_display_four(_display_rgba8888(a), _display_rgba8888(b), _display_rgba8888(c), _display_rgba8888(d));
				tempSrc += 4);
			break;
		default:
			_display_blocks(if(inCount > 48) __dcache_line_fetch(inSrc + 48),
				a = inSrc[0];
				b = inSrc[1];
				c = inSrc[2];
				d = inSrc[3];
				a = inPalette[a];
				b = inPalette[b];
				c = inPalette[c];
				d = inPalette[d];
				_display_four(a, b, c, d);
				inSrc += 4);
			break;
	}
}

#define _display_next_four(inSrc) \
	_display_next(a, inSrc); \
	_display_next(b, inSrc); \
	_display_next(c, inSrc); \
	_display_next(d, inSrc)

static void _display_blocks_palette(uint16_t* outLine, const uint8_t* inSrc, const uint16_t* inPalette, uint32_t inPos, uint32_t inStep, uint32_t inCount) {
	uint32_t a, b, c, d, tempAhead = (inStep * 24);
	_display_blocks(if(inCount > 32) __dcache_line_fetch(&inSrc[(inPos + tempAhead) >> 16]),
		_display_next_four(inSrc);
		a = inPalette[a];
		b = inPalette[b];
		c = inPalette[c];
		d = inPalette[d];
		_display_four(a, b, c, d));
}

static void _display_blocks_16bit(uint16_t* outLine, const uint16_t* inSrc, uint32_t inPos, uint32_t inStep, uint32_t inCount) {
	uint32_t a, b, c, d, tempAhead = (inStep * 24);
	if((inStep == 0x8000) && ((inPos & 0x8000) == 0)) {
		// Each pixel of the image makes two.
		inSrc += (inPos >> 16);
		_display_blocks(if(inCount > 32) __dcache_line_fetch(inSrc + 16),
			a = inSrc[0];
			b = inSrc[1];
			_display_four(a, a, b, b);
			inSrc += 2);
		return;
	}
	_display_blocks(if(inCount > 32) __dcache_line_fetch(&inSrc[(inPos + tempAhead) >> 16]),
		_display_next_four(inSrc);
		_display_four(a, b, c, d));
}

static void _display_line_expand(uint16_t* outLine, display* inDisplay, uint32_t inY, uint32_t inPos, uint32_t inStep, uint32_t inCount) __attribute__((noinline));

// Reads inCount pixels of line inY of the image as RGB565. The first one is at inPos, the next ones every inStep, both given
// as 16.16 fixed point.
static void _display_line_read(uint16_t* outLine, display* inDisplay, uint32_t inY, uint32_t inPos, uint32_t inStep, uint32_t inCount) {
	uint32_t        tempFormat  = (inDisplay->flags & 0xF);
	uint32_t        tempSize    = _display_format_size[tempFormat];
	uint32_t        tempStart   = (inY * inDisplay->stride);
	const uint8_t*  tempSrc     = &((const uint8_t*)inDisplay->buffer)[(tempStart * tempSize) >> 3];
	const uint16_t* tempPalette = (inDisplay->palette == NULL ? _display_lut[tempFormat] : (const uint16_t*)inDisplay->palette);
	uint32_t        tempCount;
	if((tempFormat == DISPLAY_FORMAT_RGB565) && (inStep == 0x10000)) {
		memcpy(outLine, &tempSrc[(inPos >> 16) << 1], (inCount << 1));
		return;
	}
	if((tempFormat != DISPLAY_FORMAT_RGB565) && (inStep != 0x10000) && ((inStep + 0x10000) < 0x20000) && ((tempSize != 8) || (inStep == 0x8000))) {
		_display_line_expand(outLine, inDisplay, inY, inPos, inStep, inCount);
		return;
	}
	if(tempSize == 4) // Two pixels per byte: a line may start in the middle of one.
		inPos += ((tempStart & 1) << 16);

	while(inCount != 0) {
		// One by one up to a line of the cache, and for the last ones.
		tempCount = (((0 - (uintptr_t)outLine) & (DCACHE_LINE_SIZE - 1)) >> 1);
		if(inCount < (tempCount + _DISPLAY_BLOCK))
			tempCount = inCount;
		if(tempCount != 0) {
			_display_pixels(outLine, tempSrc, tempFormat, tempPalette, inPos, inStep, tempCount);
			outLine += tempCount;
			inPos   += (tempCount * inStep);
			inCount -= tempCount;
			continue;
		}

		tempCount = (inCount & ~(_DISPLAY_BLOCK - 1));
		if((inStep == 0x10000) && ((tempSize != 4) || ((inPos & 0x10000) == 0))) {
			_display_blocks_copy(outLine, &tempSrc[((inPos >> 16) * tempSize) >> 3], tempFormat, tempPalette, tempCount);
		} else if(tempSize == 8) {
			_display_blocks_palette(outLine, tempSrc, tempPalette, inPos, inStep, tempCount);
		} else if(tempFormat == DISPLAY_FORMAT_RGB565) {
			_display_blocks_16bit(outLine, (const uint16_t*)tempSrc, inPos, inStep, tempCount);
		} else {
			// The other formats are seldom shrunk.
			tempCount = _DISPLAY_BLOCK;
			__dcache_line_prepare(outLine);
			_display_pixels(outLine, tempSrc, tempFormat, tempPalette, inPos, inStep, tempCount);
		}
		outLine += tempCount;
		inPos   += (tempCount * inStep);
		inCount -= tempCount;
	}
}

// When a line is stretched or flipped, its pixels are first converted once.
static void _display_line_expand(uint16_t* outLine, display* inDisplay, uint32_t inY, uint32_t inPos, uint32_t inStep, uint32_t inCount) {
	uint16_t  tempSpace[SCREEN_WIDTH + _DISPLAY_BLOCK];
	uint16_t* tempLine  = (uint16_t*)(((uintptr_t)tempSpace + (DCACHE_LINE_SIZE - 1)) & ~(DCACHE_LINE_SIZE - 1));
	uint32_t  tempFirst = (inPos >> 16);
	uint32_t  tempLast  = ((inPos + ((inCount - 1) * inStep)) >> 16);
	uint32_t  tempCount = (tempLast - tempFirst);
	if(tempFirst > tempLast) {
		tempCount = (tempFirst - tempLast);
		tempFirst = tempLast;
	}
	_display_line_read(tempLine, inDisplay, inY, (tempFirst << 16), 0x10000, (tempCount + 1));

	display tempImage;
	tempImage.stride  = 0;
	tempImage.flags   = DISPLAY_FORMAT_RGB565;
	tempImage.buffer  = tempLine;
	tempImage.palette = NULL;
	_display_line_read(outLine, &tempImage, 0, (inPos - (tempFirst << 16)), inStep, inCount);
}



// How the width or the height of the image is spread over the screen.
typedef struct {
	uint32_t offset; // First pixel of the screen.
	uint32_t count;  // Number of pixels of the screen.
	uint32_t pos;    // Position in the image of the first of these pixels, as 16.16 fixed point.
	uint32_t step;   // Distance between two positions: 0x10000 when each pixel of the image makes one of the screen.
} _display_axis_t;

static void _display_axis_set(_display_axis_t* outAxis, uint32_t inSize, uint32_t inScreen, uint32_t inFlags, bool inReverse) {
	outAxis->count = (inSize < inScreen ? inSize : inScreen);
	outAxis->pos   = 0;
	outAxis->step  = 0x10000;
	if((inFlags & DISPLAY_STRETCH) && (inSize != inScreen)) {
		outAxis->count = inScreen;
		outAxis->step  = ((inSize << 16) / inScreen);
		outAxis->pos   = (outAxis->step >> 1);
		if(inFlags & DISPLAY_FILTER_LINEAR) {
			// Each position is then the one of the first of the two pixels to be mixed.
			if(inSize > inScreen) {
				outAxis->pos -= 0x8000;
			} else {
				outAxis->step = (((inSize - 1) << 16) / inScreen);
				outAxis->pos  = 0;
			}
		}
	}
	outAxis->offset = ((inScreen - outAxis->count) >> 1);
	if(inReverse) {
		outAxis->pos  += ((outAxis->count - 1) * outAxis->step);
		outAxis->step  = -outAxis->step;
	}
}



// Linear filter: the components of a color are spread over 32 bits, to be mixed together by a single multiplication.
// The weight of the second color goes from 0 to 32.
#define _DISPLAY_SPREAD_MASK 0x07E0F81F
#define _DISPLAY_FRACT_ROUND 0x0400
#define _display_spread(inColor) (((inColor) | ((inColor) << 16)) & _DISPLAY_SPREAD_MASK)
#define _display_pack(inSpread) ((inSpread) | ((inSpread) >> 16))
#define _display_mix(inA, inB, inFract) (((((inA) << 5) + (((inB) - (inA)) * (inFract)) + 0x02008010) >> 5) & _DISPLAY_SPREAD_MASK)

static const uint32_t* _display_linear_read(_display_work_t* ioWork, display* inDisplay, const _display_axis_t* inAxis, uint32_t inY) {
	uint32_t* tempLine = ioWork->line[inY & 1];
	if(ioWork->y[inY & 1] == inY)
		return tempLine;
	ioWork->y[inY & 1] = inY;

	uint32_t i, a, b, c, d;
	uint32_t tempCount = inAxis->count;
	uint32_t tempPos   = inAxis->pos;
	uint32_t tempStep  = inAxis->step;
	if(((tempPos | tempStep) & 0xFFFF) == 0) {
		_display_line_read(ioWork->left, inDisplay, inY, tempPos, tempStep, tempCount);
		for(i = 0; i < tempCount; i += 4) {
			a = ioWork->left[i];
			b = ioWork->left[i + 1];
			c = ioWork->left[i + 2];
			d = ioWork->left[i + 3];
			tempLine[i]     = _display_spread(a);
			tempLine[i + 1] = _display_spread(b);
			tempLine[i + 2] = _display_spread(c);
			tempLine[i + 3] = _display_spread(d);
		}
	} else if(inDisplay->width <= tempCount) {
		// Each pixel of the image is needed several times.
		_display_line_read(ioWork->left, inDisplay, inY, 0, 0x10000, inDisplay->width);
		for(i = 0; i < inDisplay->width; i += 4) {
			a = ioWork->left[i];
			b = ioWork->left[i + 1];
			c = ioWork->left[i + 2];
			d = ioWork->left[i + 3];
			ioWork->source[i]     = _display_spread(a);
			ioWork->source[i + 1] = _display_spread(b);
			ioWork->source[i + 2] = _display_spread(c);
			ioWork->source[i + 3] = _display_spread(d);
		}
		// A weight of 32 for the second color becomes one of 0 for the next position.
		tempPos += _DISPLAY_FRACT_ROUND;
		for(i = 0; i < tempCount; i += 2) {
			const uint32_t* tempSource = &ioWork->source[tempPos >> 16];
			uint32_t        tempFract0 = ((tempPos >> 11) & 31);
			a = tempSource[0];
			b = tempSource[1];
			tempPos   += tempStep;
			tempSource = &ioWork->source[tempPos >> 16];
			uint32_t        tempFract1 = ((tempPos >> 11) & 31);
			c = tempSource[0];
			d = tempSource[1];
			tempPos   += tempStep;
			tempLine[i]     = _display_mix(a, b, tempFract0);
			tempLine[i + 1] = _display_mix(c, d, tempFract1);
		}
	} else {
		_display_line_read(ioWork->left, inDisplay, inY, tempPos, tempStep, tempCount);
		_display_line_read(ioWork->right, inDisplay, inY, (tempPos + 0x10000), tempStep, tempCount);
		for(i = 0; i < tempCount; i += 2) {
			uint32_t tempFract0, tempFract1;
			a = ioWork->left[i];
			b = ioWork->right[i];
			c = ioWork->left[i + 1];
			d = ioWork->right[i + 1];
			_display_loaded(a, b, c, d);
			a = _display_spread(a);
			b = _display_spread(b);
			c = _display_spread(c);
			d = _display_spread(d);
			tempFract0 = (((tempPos & 0xFFFF) + _DISPLAY_FRACT_ROUND) >> 11);
			tempPos   += tempStep;
			tempFract1 = (((tempPos & 0xFFFF) + _DISPLAY_FRACT_ROUND) >> 11);
			tempPos   += tempStep;
			tempLine[i]     = _display_mix(a, b, tempFract0);
			tempLine[i + 1] = _display_mix(c, d, tempFract1);
		}
	}
	return tempLine;
}

// Makes one line of pixels for the screen, from position inPos in the height of the image.
static void _display_line_make(uint16_t* outLine, _display_work_t* ioWork, display* inDisplay, const _display_axis_t* inAxis, uint32_t inPos) {
	if((~inDisplay->flags & (DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR)) != 0) {
		_display_line_read(outLine, inDisplay, (inPos >> 16), inAxis->pos, inAxis->step, inAxis->count);
		return;
	}

	// The whole width of the screen, always a multiple of 16 pixels.
	uint32_t        a, b, c, d, e, f, g, h;
	uint32_t        inCount   = inAxis->count;
	const uint32_t* tempLine0 = _display_linear_read(ioWork, inDisplay, inAxis, ((inPos + _DISPLAY_FRACT_ROUND) >> 16));
	uint32_t        tempFract = (((inPos + _DISPLAY_FRACT_ROUND) >> 11) & 31);
	if(tempFract == 0) {
		_display_blocks_any(_display_line_check(),
			a = tempLine0[0];
			b = tempLine0[1];
			c = tempLine0[2];
			d = tempLine0[3];
			_display_four(_display_pack(a), _display_pack(b), _display_pack(c), _display_pack(d));
			tempLine0 += 4);
	} else {
		const uint32_t* tempLine1 = _display_linear_read(ioWork, inDisplay, inAxis, ((inPos >> 16) + 1));
		_display_blocks_any(_display_line_check(),
			a = tempLine0[0];
			b = tempLine0[1];
			c = tempLine0[2];
			d = tempLine0[3];
			e = tempLine1[0];
			f = tempLine1[1];
			g = tempLine1[2];
			h = tempLine1[3];
			_display_loaded(a, b, c, d);
			_display_loaded(e, f, g, h);
			a = _display_mix(a, e, tempFract);
			b = _display_mix(b, f, tempFract);
			c = _display_mix(c, g, tempFract);
			d = _display_mix(d, h, tempFract);
			_display_four(_display_pack(a), _display_pack(b), _display_pack(c), _display_pack(d));
			tempLine0 += 4;
			tempLine1 += 4);
	}
}

// Same result for a 640x480 RGB565 image, much faster: each pixel of the screen is the average of 4 pixels. Each word of the
// image holds two of them.
#define _display_half(outPixel, inIndex) \
	a = tempSrc0[inIndex]; \
	b = tempSrc1[inIndex]; \
	c = ((a & _DISPLAY_SPREAD_MASK) + (b & _DISPLAY_SPREAD_MASK) + 0x00401002); \
	d = (((a >> 5) & 0x07C0F83F) + ((b >> 5) & 0x07C0F83F)); \
	c = (((c + (d >> 11) + (d << 21)) >> 2) & _DISPLAY_SPREAD_MASK); \
	outPixel = _display_pack(c)

static void _display_half_rgb565(uint16_t* outLine, display* inDisplay) {
	const uint32_t* tempLine   = (const uint32_t*)inDisplay->buffer;
	uint32_t        tempStride = (inDisplay->stride >> 1);
	uint32_t        i, a, b, c, d;
	for(i = 0; i < SCREEN_HEIGHT; i++, tempLine += (tempStride << 1)) {
		const uint32_t* tempSrc0 = tempLine;
		const uint32_t* tempSrc1 = &tempLine[tempStride];
		uint32_t        inCount  = SCREEN_WIDTH, tempAhead;
		_display_blocks_any(_display_line_check(); tempAhead = (inCount > _DISPLAY_BLOCK ? 8 : 0),
			__dcache_line_fetch(tempSrc0 + tempAhead);
			_display_half(outLine[0], 0);
			_display_half(outLine[1], 1);
			__dcache_line_fetch(tempSrc1 + tempAhead);
			_display_half(outLine[2], 2);
			_display_half(outLine[3], 3);
			tempSrc0 += 4;
			tempSrc1 += 4);
	}
}

// Writes up to 16 columns of the screen, each one from a line of _display_work_t.
#define _display_columns_four(inFirst) \
	a = inColumn[(inFirst) * SCREEN_HEIGHT]; \
	b = inColumn[(inFirst + 1) * SCREEN_HEIGHT]; \
	c = inColumn[(inFirst + 2) * SCREEN_HEIGHT]; \
	d = inColumn[(inFirst + 3) * SCREEN_HEIGHT]; \
	_display_loaded(a, b, c, d); \
	outLine[inFirst]     = a; \
	outLine[inFirst + 1] = b; \
	outLine[inFirst + 2] = c; \
	outLine[inFirst + 3] = d

static void _display_columns_write(uint16_t* outLine, const uint16_t* inColumn, uint32_t inWidth, uint32_t inHeight) {
	uint32_t i, a, b, c, d;
	for(; inHeight != 0; inHeight--, outLine += SCREEN_WIDTH, inColumn++) {
		if(inWidth == _DISPLAY_BLOCK) {
			__dcache_line_prepare(outLine);
			_display_columns_four(0);
			_display_columns_four(4);
			_display_columns_four(8);
			_display_columns_four(12);
		} else {
			for(i = 0; i < inWidth; i++)
				outLine[i] = inColumn[i * SCREEN_HEIGHT];
		}
	}
}

void* display_flip(display* inDisplay) {
	if(inDisplay == NULL)
		return NULL;

	uint32_t tempFlags  = inDisplay->flags;
	uint32_t tempFormat = (tempFlags & 0xF);
	if((tempFormat == DISPLAY_FORMAT_NONE) || (tempFormat > DISPLAY_FORMAT_LAST))
		return NULL;
	if((_display_format_size[tempFormat] <= 8) && (inDisplay->palette == NULL) && (_display_lut[tempFormat] == NULL))
		return NULL;

	if(tempFlags & DISPLAY_DIRECT) {
		__dcache_writeback_all();
		_lcd_set_frame();
		inDisplay->buffer = _lcd_get_frame();
		return inDisplay->buffer;
	}

	uint16_t* tempScreen = (uint16_t*)_lcd_get_frame();
	bool      tempSimple = ((tempFormat == DISPLAY_FORMAT_RGB565) && ((tempFlags & (DISPLAY_HFLIP | DISPLAY_VFLIP | DISPLAY_ROTATE)) == 0));
	bool      tempLinear = ((tempFlags & DISPLAY_STRETCH) && (tempFlags & DISPLAY_FILTER_LINEAR));
	if(tempSimple && (inDisplay->width == SCREEN_WIDTH) && (inDisplay->height == SCREEN_HEIGHT) && (inDisplay->stride == SCREEN_WIDTH)) {
		memcpy(tempScreen, inDisplay->buffer, (SCREEN_WIDTH * SCREEN_HEIGHT * 2));
	} else if(tempSimple && tempLinear && (inDisplay->width == (SCREEN_WIDTH << 1)) && (inDisplay->height == (SCREEN_HEIGHT << 1)) && ((inDisplay->stride & 1) == 0)) {
		_display_half_rgb565(tempScreen, inDisplay);
	} else {
		bool     tempRotate = ((tempFlags & DISPLAY_ROTATE) != 0);
		bool     tempHFlip  = ((tempFlags & DISPLAY_HFLIP) != 0);
		bool     tempVFlip  = ((tempFlags & DISPLAY_VFLIP) != 0);
		uint32_t i, j;

		// A display that display_create() has not made gets this memory for each image.
		void*            tempMemory = NULL;
		_display_work_t* tempWork   = NULL;
		if(_display_work_needed(tempFlags)) {
			tempMemory = (_display_work != NULL ? _display_work : _display_work_create());
			if(tempMemory == NULL)
				return NULL;
			tempWork = (_display_work_t*)(((uintptr_t)tempMemory + (DCACHE_LINE_SIZE - 1)) & ~(DCACHE_LINE_SIZE - 1));
			tempWork->y[0] = 0xFFFFFFFF;
			tempWork->y[1] = 0xFFFFFFFF;
		}

		_display_axis_t tempAxisX, tempAxisY; // Width and height of the image.
		_display_axis_t *tempScreenX = &tempAxisX, *tempScreenY = &tempAxisY;
		if(tempRotate) {
			// The top of the image goes to the right of the screen, and its left to the top.
			_display_axis_set(&tempAxisX, inDisplay->width, SCREEN_HEIGHT, tempFlags, tempVFlip);
			_display_axis_set(&tempAxisY, inDisplay->height, SCREEN_WIDTH, tempFlags, !tempHFlip);
			tempScreenX = &tempAxisY;
			tempScreenY = &tempAxisX;
		} else {
			_display_axis_set(&tempAxisX, inDisplay->width, SCREEN_WIDTH, tempFlags, tempHFlip);
			_display_axis_set(&tempAxisY, inDisplay->height, SCREEN_HEIGHT, tempFlags, tempVFlip);
		}

		// Around an image smaller than the screen, everything is black.
		uint32_t tempTop    = tempScreenY->offset;
		uint32_t tempBottom = (tempTop + tempScreenY->count);
		uint32_t tempLeft   = tempScreenX->offset;
		uint32_t tempRight  = (tempLeft + tempScreenX->count);
		memset(tempScreen, 0x00, (tempTop * SCREEN_WIDTH * 2));
		memset(&tempScreen[tempBottom * SCREEN_WIDTH], 0x00, ((SCREEN_HEIGHT - tempBottom) * SCREEN_WIDTH * 2));
		if(tempScreenX->count != SCREEN_WIDTH) {
			for(j = tempTop; j < tempBottom; j++) {
				memset(&tempScreen[j * SCREEN_WIDTH], 0x00, (tempLeft * 2));
				memset(&tempScreen[(j * SCREEN_WIDTH) + tempRight], 0x00, ((SCREEN_WIDTH - tempRight) * 2));
			}
		}

		uint16_t* tempDest = &tempScreen[(tempTop * SCREEN_WIDTH) + tempLeft];
		uint32_t  tempPos  = tempAxisY.pos;
		if(!tempRotate) {
			for(j = 0; j < tempAxisY.count; j++, tempDest += SCREEN_WIDTH, tempPos += tempAxisY.step) {
				// When a line of the image makes several ones of the screen, the next ones are copies.
				if(!tempLinear && (j != 0) && ((tempPos >> 16) == ((tempPos - tempAxisY.step) >> 16)))
					memcpy(tempDest, (tempDest - SCREEN_WIDTH), (tempAxisX.count << 1));
				else
					_display_line_make(tempDest, tempWork, inDisplay, &tempAxisX, tempPos);
			}
		} else {
			// Each line of the image makes a column of the screen. As many columns as a line of the cache holds are written together.
			uint32_t tempCount = (((0 - (uintptr_t)tempDest) & (DCACHE_LINE_SIZE - 1)) >> 1);
			for(j = tempAxisY.count; j != 0; j -= tempCount, tempDest += tempCount) {
				if((tempCount == 0) || (j < tempAxisY.count))
					tempCount = _DISPLAY_BLOCK;
				if(tempCount > j)
					tempCount = j;
				for(i = 0; i < tempCount; i++, tempPos += tempAxisY.step)
					_display_line_make(tempWork->column[i], tempWork, inDisplay, &tempAxisX, tempPos);
				_display_columns_write(tempDest, tempWork->column[0], tempCount, tempAxisX.count);
			}
		}
		if(tempMemory != _display_work)
			free(tempMemory);
	}

	__dcache_writeback_all();
	_lcd_set_frame();
	return inDisplay->buffer;
}
