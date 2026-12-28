#include <stdlib.h>
#include <string.h>
#include <dingoo/slcd.h>
#include <dingoo/cache.h>
#include <dingoo/fastblit.h>
#include <dingoo/mxu.h>
#include <sml/display.h>
#include <sml/scale.h>

#define SCREEN_WIDTH  320
#define SCREEN_HEIGHT 240

// With -DNO_MXU, mxu_usable() is always false: the code for the MXU would only take memory.
#if defined(MPU_JZ4740) && !defined(NO_MXU)
	#define _DISPLAY_MXU
#endif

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
#ifdef _DISPLAY_MXU
	// For the MXU, see _display_mxu_set().
	uint32_t  weight[SCREEN_WIDTH]; // Of the second of the two pixels that make each one of the screen: right[] tells the first one.
	uint32_t* pixels; // A line of the image, for _display_mxu_stretch().
	uint16_t* colors; // The same one before that, when it can't be used where it is.
	int32_t   next;   // From a line of the image to the one which is needed after it: 1 or -1.
	bool      mxu;    // Does the MXU filter this image?
#endif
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

// Black bands that display_flip() has left above and below an image, with DISPLAY_KEEP_HEIGHT: they are only drawn again once
// something else was shown. The firmware may give several memories for the screen in turn: this is known for each of them.
#define _DISPLAY_BANDS_COUNT 4
typedef struct {
	const void* screen; // Memory of the screen.
	uint32_t    lines;  // Black lines at its top, in the high half, and at its bottom: 0 when nothing is known.
} _display_bands_t;
static _display_bands_t _display_bands[_DISPLAY_BANDS_COUNT];
static uint32_t         _display_bands_next = 0;
static bool             _display_bands_some = false; // Is anything known? Most programs never use DISPLAY_KEEP_HEIGHT.

// What is known of the memory of the screen at inScreen. A new one takes the place of the oldest one.
static _display_bands_t* _display_bands_of(const void* inScreen) {
	uint32_t i;
	for(i = 0; i < _DISPLAY_BANDS_COUNT; i++) {
		if(_display_bands[i].screen == inScreen)
			return &_display_bands[i];
	}
	_display_bands_t* tempOut = &_display_bands[_display_bands_next];
	_display_bands_next = ((_display_bands_next + 1) % _DISPLAY_BANDS_COUNT);
	tempOut->screen = inScreen;
	tempOut->lines  = 0;
	return tempOut;
}

// Forgets all of them.
static void _display_bands_forget() {
	if(_display_bands_some)
		memset(_display_bands, 0, sizeof(_display_bands));
	_display_bands_some = false;
}

// Clears the lines of the screen above inTop and from inBottom on, unless inBlack tells that they are black already. Returns
// what to remember of them.
static uint32_t _display_bands_draw(uint16_t* outScreen, uint32_t inTop, uint32_t inBottom, uint32_t inBlack) {
	uint32_t tempLines = ((inTop << 16) | (SCREEN_HEIGHT - inBottom));
	if(tempLines != inBlack) {
		memset(outScreen, 0x00, (inTop * SCREEN_WIDTH * 2));
		memset(&outScreen[inBottom * SCREEN_WIDTH], 0x00, ((SCREEN_HEIGHT - inBottom) * SCREEN_WIDTH * 2));
	}
	return tempLines;
}

#if SCALE_256_DEST != SCREEN_WIDTH
	#error "scale.h widens images to the width of the screen"
#endif

// Is this a display that _scale_256() shows, much faster than what follows and without the memory above? Its lines have 256
// pixels, and it is stretched, but neither flipped nor rotated. When its height is stretched and smoothed, a line of the image
// makes two lines of the screen at most: more lines, or fewer lines than the image has, are left to the linear filter.
static bool _display_wide(uint32_t inWidth, uint32_t inHeight, uint32_t inFlags) {
	if(inWidth != SCALE_256_SRC)
		return false;
	if((inFlags & (DISPLAY_STRETCH | DISPLAY_HFLIP | DISPLAY_VFLIP | DISPLAY_ROTATE)) != DISPLAY_STRETCH)
		return false;
	if(inFlags & DISPLAY_KEEP_HEIGHT)
		return (inHeight <= SCREEN_HEIGHT);
	if(inFlags & DISPLAY_FILTER_LINEAR)
		return ((inHeight >= (SCREEN_HEIGHT / 2)) && (inHeight <= SCREEN_HEIGHT));
	return true;
}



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
	} else if((inFlags & DISPLAY_KEEP_HEIGHT) && (inHeight > ((inFlags & DISPLAY_ROTATE) ? SCREEN_WIDTH : SCREEN_HEIGHT)))
		return NULL;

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
	_display_bands_forget(); // The program may have shown something else by other means.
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
	if((_display_work == NULL) && _display_work_needed(inFlags) && !_display_wide(inWidth, inHeight, inFlags)) {
		_display_work = _display_work_create();
		if(_display_work == NULL) {
			display_delete(tempDisplay);
			return NULL;
		}
	}
	if(((inFlags & 0xF) != DISPLAY_FORMAT_RGB565) || (inFlags & DISPLAY_FILTER_LINEAR))
		(void)mxu_usable(); // The answer takes a while: better now than when the first image is shown.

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
	_display_bands_forget();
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

#ifdef _DISPLAY_MXU
// How display_flip() makes RGB565 pixels with the ones of an image, with the MXU.
static struct {
	mxu_convert_t*  convert; // For the format of the image, or NULL if the functions above have to do it.
	const uint32_t* colors;  // The colors of an image of 8 bits, for this function.
	uint32_t        align;   // The bits that have to be 0 in the address of the pixels.
	int32_t         next;    // From a line of the image to the one that is read after it, in lines.
} _display_mxu;

// Stretched images of 8 bits, with the same colors: each pixel makes two, or 256 make 320. See display_mxu.S.
extern void _display_mxu_double(uint16_t* outLine, const uint8_t* inSrc, uint32_t inLines, const uint8_t* inNext, const uint32_t* inColors);
extern void _display_mxu_widen(uint16_t* outLine, const uint8_t* inSrc, const uint8_t* inNext, const uint32_t* inColors);

// How many pixels an image of 8 bits needs for its colors to be worth making.
#define _DISPLAY_MXU_COLORS 1024

// Chooses it. ioColors is some memory for the colors, that display_flip() keeps until the image is shown.
static void _display_mxu_start(const display* inDisplay, uint32_t* ioColors) {
	uint32_t        tempFormat  = (inDisplay->flags & 0xF);
	const uint16_t* tempPalette = (inDisplay->palette == NULL ? _display_lut[tempFormat] : (const uint16_t*)inDisplay->palette);
	_display_mxu.convert = NULL;
	_display_mxu.align   = 3;
	_display_mxu.next    = 1;
	if((tempFormat == DISPLAY_FORMAT_RGB565) || !mxu_usable())
		return;
	switch(tempFormat) {
		case DISPLAY_FORMAT_GRAY4:
		case DISPLAY_FORMAT_CLUT4:
		case DISPLAY_FORMAT_RGBA4444:
			break;
		case DISPLAY_FORMAT_RGBA5551:
			_display_mxu.convert = _mxu_convert_rgba5551;
			break;
		case DISPLAY_FORMAT_RGB888:
			_display_mxu.convert = _mxu_convert_rgb24;
			break;
		case DISPLAY_FORMAT_RGBA8888:
			_display_mxu.convert = _mxu_convert_rgb32;
			break;
		default:
			if((inDisplay->width * inDisplay->height) < _DISPLAY_MXU_COLORS)
				break;
			ioColors = (uint32_t*)(((uintptr_t)ioColors + (DCACHE_LINE_SIZE - 1)) & ~(DCACHE_LINE_SIZE - 1));
			_mxu_convert_colors(ioColors, tempPalette);
			_display_mxu.convert = _mxu_convert_clut8;
			_display_mxu.colors  = ioColors;
			_display_mxu.align   = 0;
			break;
	}
}
#endif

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
	if((inStep == 0xC000) && ((inPos & 0xFFFF) == 0x6000) && (((uintptr_t)&inSrc[inPos >> 16] & 3) == 0)) {
		// 3 pixels of the image make 4: the first one, the second one twice, and the third one.
		const _display_pair_t* tempSrc = (const _display_pair_t*)&inSrc[inPos >> 16];
		do {
			uint32_t i;
			__dcache_line_prepare(outLine);
			if(inCount > 32)
				__dcache_line_fetch(tempSrc + 12);
			for(i = 0; i < 2; i++) {
				a = tempSrc[0].value;
				b = tempSrc[1].value;
				c = tempSrc[2].value;
				((_display_pair_t*)outLine)[0].value = a;
				((_display_pair_t*)outLine)[1].value = ((a >> 16) | (b << 16));
				((_display_pair_t*)outLine)[2].value = ((b >> 16) | (c << 16));
				((_display_pair_t*)outLine)[3].value = c;
				tempSrc += 3;
				outLine += 8;
			}
			inCount -= _DISPLAY_BLOCK;
		} while(inCount != 0);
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
	if((tempFormat != DISPLAY_FORMAT_RGB565) && (inStep != 0x10000) && ((inStep + 0x10000) < 0x20000) && ((tempSize != 8) || (inStep == 0x8000) || (inStep == 0xC000))) {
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
			const uint8_t* tempPixels = &tempSrc[((inPos >> 16) * tempSize) >> 3];
#ifdef _DISPLAY_MXU
			if((_display_mxu.convert != NULL) && (((uintptr_t)tempPixels & _display_mxu.align) == 0)) {
				int32_t tempNext = 0;
				if((inY + _display_mxu.next) < inDisplay->height)
					tempNext = ((_display_mxu.next * (int32_t)(inDisplay->stride * tempSize)) >> 3);
				_display_mxu.convert(outLine, tempPixels, (tempCount / _DISPLAY_BLOCK), tempNext, _display_mxu.colors);
			} else
#endif
				_display_blocks_copy(outLine, tempPixels, tempFormat, tempPalette, tempCount);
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
	tempImage.height  = 1;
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

#ifdef _DISPLAY_MXU
// The same filter, with the MXU: see display_mxu.S. It gives the same pixels.
extern void _display_mxu_spread(uint32_t* outPixels, const uint16_t* inSrc, uint32_t inCount, const uint16_t* inNext);
extern void _display_mxu_stretch(uint32_t* outLine, const uint32_t* inPixels, const uint16_t* inIndex, const uint32_t* inWeight, uint32_t inCount);
extern void _display_mxu_mix(uint16_t* outLine, const uint32_t* inLine0, const uint32_t* inLine1, uint32_t inCount, uint32_t inFract);
extern void _display_mxu_mix_rgb565(uint16_t* outLine, const uint16_t* inLine0, const uint16_t* inLine1, uint32_t inCount, uint32_t inFract, const uint16_t* inNext);

// Prepares ioWork for an image: its mxu member tells if the MXU filters it.
static void _display_mxu_set(_display_work_t* ioWork, display* inDisplay, const _display_axis_t* inAxisX, const _display_axis_t* inAxisY, const uint16_t* inScreen) {
	// A line of the image, with one more pixel, is spread over source[], or over the columns when the image is not rotated:
	// images of up to twice the width of the screen are then possible.
	uint32_t tempWidth = SCREEN_WIDTH;
	ioWork->pixels = ioWork->source;
	ioWork->colors = ioWork->left;
	if((inDisplay->flags & DISPLAY_ROTATE) == 0) {
		tempWidth      = (SCREEN_WIDTH * 2);
		ioWork->pixels = (uint32_t*)ioWork->column;
		ioWork->colors = (uint16_t*)&ioWork->pixels[tempWidth + 8];
	}
	ioWork->mxu = ((inDisplay->flags & DISPLAY_STRETCH) && (inDisplay->flags & DISPLAY_FILTER_LINEAR) && (inDisplay->width <= tempWidth) && (((uintptr_t)inScreen & 3) == 0) && mxu_usable());
	if(!ioWork->mxu)
		return;

	// The line of the image which is needed after another one.
	ioWork->next = ((int32_t)inAxisY->step < 0 ? -1 : 1);
	if(inDisplay->width == inAxisX->count)
		return;
	// Each pixel of the screen comes from the one of the image that right[] tells and from the next one, which has this weight.
	uint32_t i;
	uint32_t tempPos  = (inAxisX->pos + _DISPLAY_FRACT_ROUND);
	uint32_t tempStep = inAxisX->step;
	for(i = 0; i < inAxisX->count; i++, tempPos += tempStep) {
		ioWork->right[i]  = (tempPos >> 16);
		ioWork->weight[i] = (((tempPos >> 11) & 31) * 0x00010201);
	}
}

// Where a line of the image is, or NULL if it must first be converted, or moved: the MXU reads words, of 8 pixels at once.
static const uint16_t* _display_mxu_place(display* inDisplay, uint32_t inY) {
	const uint16_t* tempLine = &((const uint16_t*)inDisplay->buffer)[inY * inDisplay->stride];
	if(((inDisplay->flags & 0xF) != DISPLAY_FORMAT_RGB565) || ((((uintptr_t)tempLine & 3) | (inDisplay->width & 7)) != 0))
		return NULL;
	return tempLine;
}

// A line of the image, as wide as the screen, for _display_mxu_mix().
static const uint32_t* _display_mxu_read(_display_work_t* ioWork, display* inDisplay, const _display_axis_t* inAxis, uint32_t inY) {
	uint32_t* tempLine = ioWork->line[inY & 1];
	if(ioWork->y[inY & 1] == inY)
		return tempLine;
	ioWork->y[inY & 1] = inY;

	const uint16_t* tempSrc  = _display_mxu_place(inDisplay, inY);
	const uint16_t* tempNext = tempSrc;
	if(tempSrc == NULL) {
		_display_line_read(ioWork->colors, inDisplay, inY, 0, 0x10000, inDisplay->width);
		tempSrc = tempNext = ioWork->colors;
	} else if((inY + ioWork->next) < inDisplay->height)
		tempNext += (ioWork->next * inDisplay->stride);
	_display_mxu_spread(ioWork->pixels, tempSrc, inDisplay->width, tempNext);
	_display_mxu_stretch(tempLine, ioWork->pixels, ioWork->right, ioWork->weight, inAxis->count);
	return tempLine;
}

// RGB565 pixels of a line of the image, for one which is as wide as the screen and which _display_mxu_place() does not give.
static const uint16_t* _display_mxu_line(_display_work_t* ioWork, display* inDisplay, const _display_axis_t* inAxis, uint32_t inY) {
	uint16_t* tempLine = ((inY & 1) ? ioWork->right : ioWork->left);
	if(ioWork->y[inY & 1] != inY) {
		ioWork->y[inY & 1] = inY;
		_display_line_read(tempLine, inDisplay, inY, inAxis->pos, inAxis->step, inAxis->count);
	}
	return tempLine;
}

static void _display_mxu_make(uint16_t* outLine, _display_work_t* ioWork, display* inDisplay, const _display_axis_t* inAxis, uint32_t inPos) {
	uint32_t tempY     = ((inPos + _DISPLAY_FRACT_ROUND) >> 16);
	uint32_t tempFract = (((inPos + _DISPLAY_FRACT_ROUND) >> 11) & 31);
	if(inDisplay->width != inAxis->count) {
		const uint32_t* tempLine0 = _display_mxu_read(ioWork, inDisplay, inAxis, tempY);
		const uint32_t* tempLine1 = NULL;
		if(tempFract != 0)
			tempLine1 = _display_mxu_read(ioWork, inDisplay, inAxis, (tempY + 1));
		_display_mxu_mix(outLine, tempLine0, tempLine1, inAxis->count, tempFract);
	} else if(tempFract == 0) {
		_display_line_read(outLine, inDisplay, tempY, inAxis->pos, inAxis->step, inAxis->count);
	} else {
		const uint16_t* tempLine0 = _display_mxu_place(inDisplay, tempY);
		const uint16_t* tempLine1 = _display_mxu_place(inDisplay, (tempY + 1));
		const uint16_t* tempNext  = tempLine1;
		if((tempLine0 == NULL) || (tempLine1 == NULL) || (inAxis->step != 0x10000)) {
			tempLine0 = _display_mxu_line(ioWork, inDisplay, inAxis, tempY);
			tempLine1 = _display_mxu_line(ioWork, inDisplay, inAxis, (tempY + 1));
			tempNext  = tempLine1;
		} else {
			// The line of the image which comes after both of them.
			uint32_t tempAfter = (ioWork->next < 0 ? (tempY - 1) : (tempY + 2));
			if(tempAfter < inDisplay->height)
				tempNext = &((const uint16_t*)inDisplay->buffer)[tempAfter * inDisplay->stride];
		}
		_display_mxu_mix_rgb565(outLine, tempLine0, tempLine1, inAxis->count, tempFract, tempNext);
	}
}
#endif

// Makes one line of pixels for the screen, from position inPos in the height of the image.
static void _display_line_make(uint16_t* outLine, _display_work_t* ioWork, display* inDisplay, const _display_axis_t* inAxis, uint32_t inPos) {
	if((~inDisplay->flags & (DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR)) != 0) {
		_display_line_read(outLine, inDisplay, (inPos >> 16), inAxis->pos, inAxis->step, inAxis->count);
		return;
	}
#ifdef _DISPLAY_MXU
	if(ioWork->mxu) {
		_display_mxu_make(outLine, ioWork, inDisplay, inAxis, inPos);
		return;
	}
#endif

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

// Images of 256 pixels per line, as many emulators draw them, on the 320 pixels of the screen: see scale.h for what each
// pixel is. This is part of display.c because display_flip() needs it.
//
// Each group of 4 pixels makes 5. Pixels are read 8 at a time, as 16-bit values, so that an image may start anywhere: the
// two groups are then computed together, one in each half of a word. A line is 4 blocks of 64 pixels, each of which makes
// 80 pixels: 5 lines of the cache. The first pixel of a word is its low half, as on both consoles.

#define _SCALE_BLOCK_SRC  (SCALE_256_SRC / 4)  // Pixels of a block of the image,
#define _SCALE_BLOCK_DEST (SCALE_256_DEST / 4) // and of the destination.
#define _SCALE_LINE_SIZE  (SCALE_256_DEST * 2) // Bytes of a line of the destination.

// Colors of two pixels, one in each half of a word.
#define _SCALE_HALF_MASK    0xF7DEF7DE // What a shift by 1 bit has to keep of each of red, green and blue,
#define _SCALE_QUARTER_MASK 0x39E739E7 // and what a shift by 2 bits leaves of them.
// Average of two colors, rounded up.
#define _scale_half(inA, inB)    (((inA) | (inB)) - ((((inA) ^ (inB)) & _SCALE_HALF_MASK) >> 1))
// A quarter of inA, rounded down, and three quarters of inB, rounded up. Each of red, green and blue of inB is first reduced
// by its own quarter, which leaves room for the quarter of inA.
#define _scale_quarter(inA, inB) (((inB) - (((inB) >> 2) & _SCALE_QUARTER_MASK)) + (((inA) >> 2) & _SCALE_QUARTER_MASK))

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

// Reads 8 pixels, s0 to s7, into a to h. A value read from memory can only be used 4 cycles later: none is used before the
// last one is read, and the last ones are used last.
#define _scale_read(inSrc) \
	a = (inSrc)[0]; \
	e = (inSrc)[4]; \
	b = (inSrc)[1]; \
	f = (inSrc)[5]; \
	d = (inSrc)[3]; \
	h = (inSrc)[7]; \
	c = (inSrc)[2]; \
	g = (inSrc)[6]; \
	_display_loaded(a, e, b, f); \
	_display_loaded(d, h, c, g)

// Nearest pixels: s0 s1 s1 s2 s3, twice. inBefore and inMiddle are what to ask to the cache meanwhile.
#define _scale_nearest_8(inSrc, outDest, inBefore, inMiddle) \
	do { \
		uint32_t a, b, c, d, e, f, g, h; \
		inBefore; \
		_scale_read(inSrc); \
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

// Smoothed pixels. The second group is in the low half of each word and the first one in its high half:
// x = (s4, s0), y = (s5, s1), p = (s7, s3) and q = (s6, s2) make u = (d6, d1), m = (d7, d2) and v = (d8, d3).
#define _scale_linear_mix() \
	x = (e | (a << 16)); \
	y = (f | (b << 16)); \
	__asm__ __volatile__("" : "+r"(x), "+r"(y)); /* s2 and s6, read last, come after these. */ \
	p = (h | (d << 16)); \
	q = (g | (c << 16)); \
	u = _scale_quarter(x, y); \
	m = _scale_half(y, q); \
	v = _scale_quarter(p, q)

// For a destination at a multiple of 4 bytes. A word is written for the pixel in its high half, then the right pixel takes
// the place of its low half: this saves a shift.
#define _scale_linear_8(inSrc, outDest, inBefore, inMiddle) \
	do { \
		uint32_t a, b, c, d, e, f, g, h, m, p, q, u, v, x, y; \
		inBefore; \
		_scale_read(inSrc); \
		_scale_linear_mix(); \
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

// For any destination.
#define _scale_linear_8_anywhere(inSrc, outDest) \
	do { \
		uint32_t a, b, c, d, e, f, g, h, m, p, q, u, v, x, y; \
		_scale_read(inSrc); \
		_scale_linear_mix(); \
		(outDest)[0] = a; \
		(outDest)[1] = (u >> 16); \
		(outDest)[2] = (m >> 16); \
		(outDest)[3] = (v >> 16); \
		(outDest)[4] = d; \
		(outDest)[5] = e; \
		(outDest)[6] = u; \
		(outDest)[7] = m; \
		(outDest)[8] = v; \
		(outDest)[9] = h; \
	} while(0)

// A function that makes inLines lines that follow each other in the image, 64 pixels at a time. inAfter is the distance, in
// bytes, from the last of them to the line of the image that will be read next, or 0 if there is none.
//
// The lines of the cache that a block fills are reserved rather than read from memory, each one before its first pixel is
// written: all of those that are entirely in the line, which are 20 if the line starts with one, else 19. The image is
// asked for one block in advance, the start of the next line with the last block of a line, and never further than the last
// pixel to read. The memory does one thing at a time: these requests are as far from each other as a block allows, and those
// for the image come right after one for the destination, which is the one that makes the processor wait.
#define _SCALE_LINES(inName, inEight) \
	static void inName(fastmem_half_t* outDest, int32_t inDestPitch, const fastmem_half_t* inSrc, int32_t inSrcPitch, uint32_t inLines, int32_t inAfter) { \
		int32_t tempNext = (inSrcPitch - ((SCALE_256_SRC - _SCALE_BLOCK_SRC) * 2)); /* From the last block of a line to the next line. */ \
		do { \
			const fastmem_half_t* tempEnd  = (inSrc + SCALE_256_SRC); \
			uint8_t*              tempLine = (uint8_t*)(((uintptr_t)outDest + (DCACHE_LINE_SIZE - 1)) & ~(uintptr_t)(DCACHE_LINE_SIZE - 1)); \
			/* Where tempLine is for the last block, if the fifth line of that block is not entirely in the line. */ \
			uint8_t*              tempLast = (tempLine == (uint8_t*)outDest ? NULL : (tempLine + (_SCALE_LINE_SIZE - (_SCALE_BLOCK_DEST * 2)))); \
			if(--inLines == 0) /* With nothing to read after it, the last block asks for itself. */ \
				tempNext = (inAfter == 0 ? 0 : (inAfter - ((SCALE_256_SRC - _SCALE_BLOCK_SRC) * 2))); \
			do { \
				const uint8_t* tempAhead = ((const uint8_t*)inSrc + ((inSrc + _SCALE_BLOCK_SRC) == tempEnd ? tempNext : (_SCALE_BLOCK_SRC * 2))); \
				inEight(inSrc, outDest, _scale_prepare(tempLine, 0); _scale_fetch(tempAhead, 31), (void)0); \
				inEight(inSrc + 8, outDest + 10, (void)0, _scale_prepare(tempLine, 32); _scale_fetch(tempAhead, 63)); \
				inEight(inSrc + 16, outDest + 20, (void)0, _scale_fetch(tempAhead, 0)); \
				inEight(inSrc + 24, outDest + 30, (void)0, _scale_prepare(tempLine, 64)); \
				inEight(inSrc + 32, outDest + 40, (void)0, _scale_prepare(tempLine, 96); _scale_fetch(tempAhead, 95)); \
				inEight(inSrc + 40, outDest + 50, (void)0, (void)0); \
				inEight(inSrc + 48, outDest + 60, (void)0, if(tempLine != tempLast) _scale_prepare(tempLine, 128); _scale_fetch(tempAhead, 127)); \
				inEight(inSrc + 56, outDest + 70, (void)0, (void)0); \
				inSrc    += _SCALE_BLOCK_SRC; \
				outDest  += _SCALE_BLOCK_DEST; \
				tempLine += (_SCALE_BLOCK_DEST * 2); \
			} while(inSrc != tempEnd); \
			inSrc   = (const fastmem_half_t*)((const uint8_t*)inSrc + (inSrcPitch - (SCALE_256_SRC * 2))); \
			outDest = (fastmem_half_t*)((uint8_t*)outDest + (inDestPitch - _SCALE_LINE_SIZE)); \
		} while(inLines != 0); \
	}

_SCALE_LINES(_scale_nearest_lines, _scale_nearest_8)
_SCALE_LINES(_scale_linear_lines_aligned, _scale_linear_8)

static void _scale_linear_lines(fastmem_half_t* outDest, int32_t inDestPitch, const fastmem_half_t* inSrc, int32_t inSrcPitch, uint32_t inLines, int32_t inAfter) {
	if((((uintptr_t)outDest | (uintptr_t)inDestPitch) & 3) == 0) {
		_scale_linear_lines_aligned(outDest, inDestPitch, inSrc, inSrcPitch, inLines, inAfter);
		return;
	}
	// Seldom: lines that start in the middle of a word are written one pixel at a time, after the cache has read them.
	for(; inLines != 0; inLines--) {
		uint32_t i;
		for(i = 0; i < (SCALE_256_SRC / 8); i++)
			_scale_linear_8_anywhere(inSrc + (8 * i), outDest + (10 * i));
		inSrc   = (const fastmem_half_t*)((const uint8_t*)inSrc + inSrcPitch);
		outDest = (fastmem_half_t*)((uint8_t*)outDest + inDestPitch);
	}
}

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
	_display_loaded(a, b, c, d); \
	_display_loaded(e, f, g, h); \
	__word_at(outLine, inIndex)       = _scale_half(a, b); \
	__word_at(outLine, (inIndex) + 1) = _scale_half(c, d); \
	__word_at(outLine, (inIndex) + 2) = _scale_half(e, f); \
	__word_at(outLine, (inIndex) + 3) = _scale_half(g, h)

// outLine becomes the average of two lines of the destination, rounded up. Both were just made: they are in the cache.
static void _scale_average(fastmem_half_t* outLine, const fastmem_half_t* inA, const fastmem_half_t* inB) {
	uint32_t i, a, b, c, d, e, f, g, h;
	if((((uintptr_t)outLine | (uintptr_t)inA | (uintptr_t)inB) & 3) != 0) {
		for(i = 0; i < SCALE_256_DEST; i += 2) {
			a = inA[i];
			b = inB[i];
			c = inA[i + 1];
			d = inB[i + 1];
			_display_loaded(a, b, c, d);
			outLine[i]     = _scale_half(a, b);
			outLine[i + 1] = _scale_half(c, d);
		}
		return;
	}
	bool tempWhole = (((uintptr_t)outLine & (DCACHE_LINE_SIZE - 1)) == 0);
	for(i = 0; i < (SCALE_256_DEST / 2); i += 8) {
		if(tempWhole)
			__dcache_line_prepare(&__word_at(outLine, i));
		_scale_average_4(i);
		_scale_average_4(i + 4);
	}
}

// Makes inDestLines lines of 320 pixels with inSrcLines lines of 256 pixels: the ones of inDisplay if it is not NULL, which may
// have any format, or else the ones of inSrc, whose format is RGB565.
static void _scale_256(uint16_t* outDest, int32_t inDestPitch, uint32_t inDestLines, display* inDisplay, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inSrcLines, bool inLinear) {
	if((inDestLines == 0) || (inSrcLines == 0) || (inDestLines > 0xFFFF) || (inSrcLines > 0xFFFF))
		return;
	uint16_t  tempSpace[SCALE_256_SRC + _DISPLAY_BLOCK];
	uint16_t* tempLine = (uint16_t*)(((uintptr_t)tempSpace + (DCACHE_LINE_SIZE - 1)) & ~(DCACHE_LINE_SIZE - 1));

	// Line of the image that each line of the destination shows, as _display_axis_set() chooses it.
	uint32_t tempStep = 0x10000, tempPos = 0;
	if(inDestLines != inSrcLines) {
		tempStep = ((inSrcLines << 16) / inDestLines);
		tempPos  = (tempStep >> 1);
	}

	uint8_t* tempDest  = (uint8_t*)outDest;
	uint8_t* tempEnd   = (tempDest + ((int32_t)inDestLines * inDestPitch));
	bool     tempBlend = false; // Is the line before tempDest still to be made, with the lines around it?
	while(tempDest != tempEnd) {
		// Lines of the destination that show lines that follow each other in the image.
		uint32_t tempFirst = (tempPos >> 16);
		uint32_t tempCount = 0;
		do {
			tempCount++;
			tempPos += tempStep;
		} while((inDisplay == NULL) && ((tempDest + ((int32_t)tempCount * inDestPitch)) != tempEnd) && ((tempPos >> 16) == (tempFirst + tempCount)));
		const uint8_t* tempSrc = ((const uint8_t*)inSrc + ((int32_t)tempFirst * inSrcPitch));
		// The line of the image that will be read after these ones, for them to ask the cache for it: the one that the next
		// line of the destination shows, or the one after it if that is the last of these lines again.
		int32_t tempAfter = 0;
		if((tempDest + ((int32_t)tempCount * inDestPitch)) != tempEnd) {
			uint32_t tempLast = (tempFirst + tempCount - 1);
			uint32_t tempNext = (tempPos >> 16);
			if(tempNext == tempLast)
				tempNext++;
			if(tempNext < inSrcLines)
				tempAfter = ((int32_t)(tempNext - tempLast) * inSrcPitch);
		}
		if(inDisplay != NULL) { // A single line.
#ifdef _DISPLAY_MXU
			if(!inLinear && (_display_mxu.convert == _mxu_convert_clut8) && (((uintptr_t)tempDest & (DCACHE_LINE_SIZE - 1)) == 0)) {
				_display_mxu_widen((uint16_t*)tempDest, tempSrc, (tempSrc + tempAfter), _display_mxu.colors);
				tempCount = 0;
				tempDest += inDestPitch;
			} else
#endif
			{
				// It is first converted.
				_display_line_read(tempLine, inDisplay, tempFirst, 0, 0x10000, SCALE_256_SRC);
				tempSrc   = (const uint8_t*)tempLine;
				tempAfter = 0;
			}
		}
		if(tempBlend) {
			// The first one, then the line that was left: the average of the lines around it, while they are in the cache.
			_scale_linear_lines((fastmem_half_t*)tempDest, inDestPitch, (const fastmem_half_t*)tempSrc, inSrcPitch, 1, (tempCount > 1 ? inSrcPitch : tempAfter));
			_scale_average((fastmem_half_t*)(tempDest - inDestPitch), (const fastmem_half_t*)(tempDest - (2 * inDestPitch)), (const fastmem_half_t*)tempDest);
			tempBlend = false;
			tempDest += inDestPitch;
			tempSrc  += inSrcPitch;
			tempCount--;
		}
		if(tempCount != 0) {
			if(inLinear)
				_scale_linear_lines((fastmem_half_t*)tempDest, inDestPitch, (const fastmem_half_t*)tempSrc, inSrcPitch, tempCount, tempAfter);
			else
				_scale_nearest_lines((fastmem_half_t*)tempDest, inDestPitch, (const fastmem_half_t*)tempSrc, inSrcPitch, tempCount, tempAfter);
			tempDest += ((int32_t)tempCount * inDestPitch);
		}

		// Then the last of these lines of the image, as many times as it is shown again.
		while((tempDest != tempEnd) && ((tempPos >> 16) == ((tempPos - tempStep) >> 16))) {
			tempPos += tempStep;
			// Smoothed: the last time, it is mixed with the next line of the image, once that one is made.
			if(inLinear && ((tempDest + inDestPitch) != tempEnd) && ((tempPos >> 16) == (((tempPos - tempStep) >> 16) + 1))) {
				tempBlend = true;
				tempDest += inDestPitch;
				break;
			}
			memcpy(tempDest, (tempDest - inDestPitch), _SCALE_LINE_SIZE);
			tempDest += inDestPitch;
		}
	}
}

void scale_256_nearest(uint16_t* outDest, int32_t inDestPitch, uint32_t inDestLines, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inSrcLines) {
	_scale_256(outDest, inDestPitch, inDestLines, NULL, inSrc, inSrcPitch, inSrcLines, false);
}

void scale_256_linear(uint16_t* outDest, int32_t inDestPitch, uint32_t inDestLines, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inSrcLines) {
	_scale_256(outDest, inDestPitch, inDestLines, NULL, inSrc, inSrcPitch, inSrcLines, true);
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
		if(_display_bands_some)
			_display_bands_of(inDisplay->buffer)->lines = 0; // The application has drawn there.
		__dcache_writeback_all();
		_lcd_set_frame();
		inDisplay->buffer = _lcd_get_frame();
		return inDisplay->buffer;
	}

	uint16_t* tempScreen = (uint16_t*)_lcd_get_frame();
	// Black bands that this memory of the screen already has: they are forgotten, unless this image leaves them there.
	_display_bands_t* tempBands = NULL;
	uint32_t          tempBlack = 0;
	if(_display_bands_some || (tempFlags & DISPLAY_KEEP_HEIGHT)) {
		tempBands = _display_bands_of(tempScreen);
		tempBlack = tempBands->lines;
		tempBands->lines = 0;
	}

	bool      tempSimple = ((tempFormat == DISPLAY_FORMAT_RGB565) && ((tempFlags & (DISPLAY_HFLIP | DISPLAY_VFLIP | DISPLAY_ROTATE)) == 0));
	bool      tempLinear = ((tempFlags & DISPLAY_STRETCH) && (tempFlags & DISPLAY_FILTER_LINEAR));
#ifdef _DISPLAY_MXU
	uint32_t  tempColors[256 + (DCACHE_LINE_SIZE / 4)];
	_display_mxu_start(inDisplay, tempColors);
#endif
	if(tempSimple && (inDisplay->width == SCREEN_WIDTH) && (inDisplay->height == SCREEN_HEIGHT) && (inDisplay->stride == SCREEN_WIDTH)) {
		memcpy(tempScreen, inDisplay->buffer, (SCREEN_WIDTH * SCREEN_HEIGHT * 2));
	} else if(tempSimple && tempLinear && ((tempFlags & DISPLAY_KEEP_HEIGHT) == 0) && (inDisplay->width == (SCREEN_WIDTH << 1)) && (inDisplay->height == (SCREEN_HEIGHT << 1)) && ((inDisplay->stride & 1) == 0)) {
		_display_half_rgb565(tempScreen, inDisplay);
	} else if(_display_wide(inDisplay->width, inDisplay->height, tempFlags)) {
		uint32_t tempLines = SCREEN_HEIGHT, tempTop = 0;
		if(tempFlags & DISPLAY_KEEP_HEIGHT) {
			tempLines = inDisplay->height;
			tempTop   = ((SCREEN_HEIGHT - tempLines) >> 1);
			tempBands->lines = _display_bands_draw(tempScreen, tempTop, (tempTop + tempLines), tempBlack);
			_display_bands_some = true;
		}
		_scale_256(&tempScreen[tempTop * SCREEN_WIDTH], (SCREEN_WIDTH * 2), tempLines, (tempFormat == DISPLAY_FORMAT_RGB565 ? NULL : inDisplay), (const uint16_t*)inDisplay->buffer, ((inDisplay->stride * _display_format_size[tempFormat]) >> 3), inDisplay->height, tempLinear);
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
		// With DISPLAY_KEEP_HEIGHT, the height of the image is not stretched.
		bool     tempKeep   = ((tempFlags & DISPLAY_STRETCH) && (tempFlags & DISPLAY_KEEP_HEIGHT));
		uint32_t tempFlagsY = (tempKeep ? (tempFlags & ~DISPLAY_STRETCH) : tempFlags);
		if(tempRotate) {
			// The top of the image goes to the right of the screen, and its left to the top.
			_display_axis_set(&tempAxisX, inDisplay->width, SCREEN_HEIGHT, tempFlags, tempVFlip);
			_display_axis_set(&tempAxisY, inDisplay->height, SCREEN_WIDTH, tempFlagsY, !tempHFlip);
			tempScreenX = &tempAxisY;
			tempScreenY = &tempAxisX;
		} else {
			_display_axis_set(&tempAxisX, inDisplay->width, SCREEN_WIDTH, tempFlags, tempHFlip);
			_display_axis_set(&tempAxisY, inDisplay->height, SCREEN_HEIGHT, tempFlagsY, tempVFlip);
		}
#ifdef _DISPLAY_MXU
		if(tempWork != NULL)
			_display_mxu_set(tempWork, inDisplay, &tempAxisX, &tempAxisY, tempScreen);
		if(tempAxisY.step >= 0x20000)
			_display_mxu.next = ((int32_t)tempAxisY.step >> 16);
#endif

		// Around an image smaller than the screen, everything is black. With DISPLAY_KEEP_HEIGHT, the bands above and below an
		// image that is not rotated are only drawn if they are not there yet.
		uint32_t tempTop    = tempScreenY->offset;
		uint32_t tempBottom = (tempTop + tempScreenY->count);
		uint32_t tempLeft   = tempScreenX->offset;
		uint32_t tempRight  = (tempLeft + tempScreenX->count);
		tempKeep  = (tempKeep && !tempRotate);
		tempBlack = _display_bands_draw(tempScreen, tempTop, tempBottom, (tempKeep ? tempBlack : 0));
		if(tempKeep) {
			tempBands->lines = tempBlack;
			_display_bands_some = true;
		}
		if(tempScreenX->count != SCREEN_WIDTH) {
			for(j = tempTop; j < tempBottom; j++) {
				memset(&tempScreen[j * SCREEN_WIDTH], 0x00, (tempLeft * 2));
				memset(&tempScreen[(j * SCREEN_WIDTH) + tempRight], 0x00, ((SCREEN_WIDTH - tempRight) * 2));
			}
		}

		uint16_t* tempDest = &tempScreen[(tempTop * SCREEN_WIDTH) + tempLeft];
		uint32_t  tempPos  = tempAxisY.pos;
		if(!tempRotate) {
			// Most lines can be made at once, without looking for the way to do it each time: whole lines of the cache, that are not
			// filtered.
			enum { LINE_ANY, LINE_COPY, LINE_RESIZE, LINE_CONVERT, LINE_DOUBLE } tempWay = LINE_ANY;
			const uint8_t* tempSrc   = (const uint8_t*)inDisplay->buffer;
			uint32_t       tempPitch = ((inDisplay->stride * _display_format_size[tempFormat]) >> 3);
			bool           tempWhole = ((((uintptr_t)tempDest & (DCACHE_LINE_SIZE - 1)) == 0) && ((tempAxisX.count % _DISPLAY_BLOCK) == 0));
			if(!tempLinear) {
				if(tempFormat == DISPLAY_FORMAT_RGB565) {
					if(tempAxisX.step == 0x10000)
						tempWay = LINE_COPY;
					else if(tempWhole)
						tempWay = LINE_RESIZE;
				}
#ifdef _DISPLAY_MXU
				else if(tempWhole && (_display_mxu.convert != NULL) && ((((uintptr_t)tempSrc | tempPitch) & _display_mxu.align) == 0)) {
					if(tempAxisX.step == 0x10000)
						tempWay = LINE_CONVERT;
					else if((tempAxisX.step == 0x8000) && (_display_mxu.convert == _mxu_convert_clut8))
						tempWay = LINE_DOUBLE;
				}
#endif
			}
			for(j = 0; j < tempAxisY.count; j++, tempDest += SCREEN_WIDTH, tempPos += tempAxisY.step) {
				// When a line of the image makes several ones of the screen, the next ones are copies.
				if(!tempLinear && (j != 0) && ((tempPos >> 16) == ((tempPos - tempAxisY.step) >> 16))) {
					memcpy(tempDest, (tempDest - SCREEN_WIDTH), (tempAxisX.count << 1));
					continue;
				}
				if(tempWay == LINE_ANY) {
					_display_line_make(tempDest, tempWork, inDisplay, &tempAxisX, tempPos);
					continue;
				}
				const uint8_t* tempLine = &tempSrc[(tempPos >> 16) * tempPitch];
				if(tempWay == LINE_COPY) {
					memcpy(tempDest, tempLine, (tempAxisX.count << 1));
					continue;
				}
				if(tempWay == LINE_RESIZE) {
					_display_blocks_16bit(tempDest, (const uint16_t*)tempLine, tempAxisX.pos, tempAxisX.step, tempAxisX.count);
					continue;
				}
#ifdef _DISPLAY_MXU
				int32_t tempNext = 0;
				if(((tempPos >> 16) + _display_mxu.next) < inDisplay->height)
					tempNext = (_display_mxu.next * (int32_t)tempPitch);
				if(tempWay == LINE_CONVERT)
					_display_mxu.convert(tempDest, tempLine, (tempAxisX.count / _DISPLAY_BLOCK), tempNext, _display_mxu.colors);
				else
					_display_mxu_double(tempDest, tempLine, (tempAxisX.count / _DISPLAY_BLOCK), (tempLine + tempNext), _display_mxu.colors);
#endif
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
