#include <stdlib.h>
#include <string.h>
#include <dingoo/slcd.h>
#include <dingoo/cache.h>
#include <dingoo/fastblit.h>
#include <dingoo/mxu.h>
#include <sml/display.h>
#include <sml/scale.h>

// The functions of scale.h are only in the programs that call display_create() for an image they may have to stretch: see display.h
// and display_create.c. Without them, display_flip() shows any image by itself, but it takes longer.
#pragma weak scale_begin
#pragma weak scale_lines
#pragma weak scale_place
#pragma weak scale_seek
#pragma weak _scale_colors_size
#pragma weak _scale_colors_update
#pragma weak _scale_lines_colors
#pragma weak _scale_line_masks
#pragma weak _scale_line_mix

static inline bool _display_scale_here() {
	return (scale_begin != NULL);
}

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
	 16, 255, 255, 255
	};



// Most of the pixels are made 16 at a time, as many as a line of the cache holds.
#define _DISPLAY_BLOCK (DCACHE_LINE_SIZE >> 1)

// Memory that _display_mxu_start() needs: 256 colors, from the start of a line of the cache.
#define _DISPLAY_COLORS_SIZE ((256 * 4) + DCACHE_LINE_SIZE)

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

// Area of the screen that an image covers, in its middle. All around it, the screen is black.
typedef struct {
	uint32_t width;
	uint32_t height;
} _display_area_t;

static void _display_area_set(_display_area_t* outArea, uint32_t inWidth, uint32_t inHeight, uint32_t inFlags) {
	bool tempRotate = ((inFlags & DISPLAY_ROTATE) != 0);
	outArea->width  = (tempRotate ? inHeight : inWidth);
	outArea->height = (tempRotate ? inWidth : inHeight);
	if((inFlags & DISPLAY_STRETCH) == 0)
		return;
	uint32_t tempWidth = SCREEN_WIDTH, tempHeight = SCREEN_HEIGHT;
	if(inFlags & _DISPLAY_SIZE_MASK) {
		tempWidth  = _DISPLAY_SIZE_WIDTH(inFlags);
		tempHeight = _DISPLAY_SIZE_HEIGHT(inFlags);
	}
	// With DISPLAY_KEEP_HEIGHT, the height of the image stays as it is: this is the width of the area when it is rotated.
	bool tempKeep = ((inFlags & DISPLAY_KEEP_HEIGHT) != 0);
	if(!tempKeep || !tempRotate)
		outArea->width = tempWidth;
	if(!tempKeep || tempRotate)
		outArea->height = tempHeight;
}

// First pixel of this area.
static inline uint16_t* _display_area_start(uint16_t* inScreen, const _display_area_t* inArea) {
	return &inScreen[(((SCREEN_HEIGHT - inArea->height) >> 1) * SCREEN_WIDTH) + ((SCREEN_WIDTH - inArea->width) >> 1)];
}

// What is black around an image is only drawn once with DISPLAY_KEEP_HEIGHT, DISPLAY_SIZE() or DISPLAY_LINES, until something
// else is shown. The firmware may give several memories for the screen in turn: this is known for each of them.
#define _DISPLAY_BLACK_COUNT 4
typedef struct {
	const void* screen; // Memory of the screen.
	uint32_t    area;   // It is black all around this area, whose width is in the high half: 0 when nothing is known.
} _display_black_t;
static _display_black_t _display_black[_DISPLAY_BLACK_COUNT];
static uint32_t         _display_black_next = 0;
static bool             _display_black_some = false; // Is anything known? Most programs never use these flags.

static bool _display_black_once(uint32_t inFlags) {
	return ((inFlags & DISPLAY_LINES) || ((inFlags & DISPLAY_STRETCH) && (inFlags & (DISPLAY_KEEP_HEIGHT | _DISPLAY_SIZE_MASK))));
}

// What is known of the memory of the screen at inScreen. A new one takes the place of the oldest one.
static _display_black_t* _display_black_of(const void* inScreen) {
	uint32_t i;
	for(i = 0; i < _DISPLAY_BLACK_COUNT; i++) {
		if(_display_black[i].screen == inScreen)
			return &_display_black[i];
	}
	_display_black_t* tempOut = &_display_black[_display_black_next];
	_display_black_next = ((_display_black_next + 1) % _DISPLAY_BLACK_COUNT);
	tempOut->screen = inScreen;
	tempOut->area   = 0;
	return tempOut;
}

// Forgets all of them.
static void _display_black_forget() {
	if(_display_black_some)
		memset(_display_black, 0, sizeof(_display_black));
	_display_black_some = false;
}

// Makes the screen black around this area, which an image is about to cover, unless it is known to be so. inOnce is what
// _display_black_once() tells of this image: with it, what is drawn is remembered.
static void _display_black_draw(uint16_t* outScreen, const _display_area_t* inArea, bool inOnce) {
	uint32_t          tempArea  = ((inArea->width << 16) | inArea->height);
	_display_black_t* tempBlack = NULL;
	if(inOnce || _display_black_some) {
		tempBlack = _display_black_of(outScreen);
		if(inOnce && (tempBlack->area == tempArea))
			return;
		tempBlack->area = (inOnce ? tempArea : 0);
		_display_black_some = true;
	}

	uint32_t  tempTop    = ((SCREEN_HEIGHT - inArea->height) >> 1);
	uint32_t  tempBottom = (tempTop + inArea->height);
	uint32_t  tempLeft   = ((SCREEN_WIDTH - inArea->width) >> 1);
	uint32_t  tempRight  = (tempLeft + inArea->width);
	uint16_t* tempLine   = &outScreen[tempTop * SCREEN_WIDTH];
	uint16_t* tempEnd    = &outScreen[tempBottom * SCREEN_WIDTH];
	memset(outScreen, 0x00, (tempTop * SCREEN_WIDTH * 2));
	memset(tempEnd, 0x00, ((SCREEN_HEIGHT - tempBottom) * SCREEN_WIDTH * 2));
	if(inArea->width == SCREEN_WIDTH)
		return;
	for(; tempLine != tempEnd; tempLine += SCREEN_WIDTH) {
		memset(tempLine, 0x00, (tempLeft * 2));
		memset(&tempLine[tempRight], 0x00, ((SCREEN_WIDTH - tempRight) * 2));
	}
}

// Is this an image that the functions of scale.h show, much faster than what follows and without the memory above? It is
// stretched, but neither flipped nor rotated, and they know both widths. When it is smoothed, a line of the image makes two
// lines of the screen at most, and one line out of two at most is mixed with the one before it: beyond that, the linear filter
// does better.
static bool _display_scaled(uint32_t inWidth, uint32_t inHeight, uint32_t inFlags, const _display_area_t* inArea) {
	if(!_display_scale_here() || ((inFlags & (DISPLAY_STRETCH | DISPLAY_HFLIP | DISPLAY_VFLIP | DISPLAY_ROTATE)) != DISPLAY_STRETCH))
		return false;
	if((inFlags & DISPLAY_FILTER_LINEAR) == 0)
		return ((inWidth == SCALE_256_SRC) && (inArea->width == SCALE_256_DEST));
	if((inArea->height > (inHeight * 2)) || (inHeight > (inArea->height * 2)))
		return false;
	scale_image tempImage;
	return scale_begin(&tempImage, NULL, 0, inArea->width, inArea->height, inWidth, inHeight, true);
}

// With DISPLAY_LINES, can the lines go straight to the screen? If not, the image is first kept in memory.
static bool _display_lines_direct(uint32_t inWidth, uint32_t inHeight, uint32_t inFlags, const _display_area_t* inArea) {
	if(!_display_scale_here() || (inFlags & (DISPLAY_HFLIP | DISPLAY_VFLIP | DISPLAY_ROTATE)))
		return false;
	if((inFlags & DISPLAY_STRETCH) && (inFlags & DISPLAY_FILTER_LINEAR))
		return _display_scaled(inWidth, inHeight, inFlags, inArea);
	return true;
}

// The image that display_lines() draws.
static struct {
	const display*  owner;  // The display it is for, or NULL when no line has been given yet.
	uint32_t*       colors; // For _display_mxu_start(), if it needs them.
	const uint32_t* smooth; // From _display_smooth_colors().
	uint32_t        pos;    // Position of the first pixel in a line, and
	uint32_t        step;   // from one pixel to the next one, when the nearest ones are shown: see _display_axis_t.
	scale_image     scale;
} _display_lines;

// Images of 8 bits that scale.c smoothes and makes wider or narrower: it does it right from their colors, which takes less time than
// making RGB565 pixels before.
extern uint32_t _scale_colors_size(const scale_image* inImage);
extern void     _scale_colors_update(const scale_image* inImage, uint32_t* ioColors, const uint16_t* inPalette, bool inAll);
extern void     _scale_lines_colors(scale_image* ioImage, const uint8_t* inSrc, int32_t inSrcPitch, uint32_t inCount, const uint32_t* inColors);

// Tables that _scale_colors_update() makes, for all the displays that display_create() has made. They are kept for the next image:
// most of the time, few colors have changed.
static struct {
	void*                       memory;
	uint32_t                    size;   // Bytes at colors, which is the start of a line of the cache.
	uint32_t*                   colors;
	const struct _scale_loop_t* loop;   // The widths they are for, or NULL when there is nothing in them yet.
} _display_smooth;

// Does scale.c show this image from its colors? This gets the memory for that. Without it, the image is only slower.
static bool _display_smooth_create(uint32_t inWidth, uint32_t inHeight, uint32_t inFlags, const _display_area_t* inArea) {
	scale_image tempImage;
	if((_display_format_size[inFlags & 0xF] != 8) || ((~inFlags & (DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR)) != 0) || !_display_scaled(inWidth, inHeight, inFlags, inArea))
		return false;
	(void)scale_begin(&tempImage, NULL, 0, inArea->width, inArea->height, inWidth, inHeight, true);
	uint32_t tempSize = _scale_colors_size(&tempImage);
	if(tempSize <= _display_smooth.size)
		return (tempSize != 0);
	void* tempMemory = malloc(tempSize + DCACHE_LINE_SIZE);
	if(tempMemory == NULL)
		return false;
	free(_display_smooth.memory);
	_display_smooth.memory = tempMemory;
	_display_smooth.size   = tempSize;
	_display_smooth.colors = (uint32_t*)(((uintptr_t)tempMemory + (DCACHE_LINE_SIZE - 1)) & ~(DCACHE_LINE_SIZE - 1));
	_display_smooth.loop   = NULL;
	_display_lines.owner   = NULL; // The lines that this image still needs will find the new ones.
	return true;
}

// The tables for an image, whose widths are the ones of inScale, or NULL if its pixels have to be converted before.
static const uint32_t* _display_smooth_colors(const scale_image* inScale, const display* inDisplay) {
	uint32_t        tempFormat  = (inDisplay->flags & 0xF);
	const uint16_t* tempPalette = (inDisplay->palette == NULL ? _display_lut[tempFormat] : (const uint16_t*)inDisplay->palette);
	if((_display_smooth.size == 0) || (_display_format_size[tempFormat] != 8))
		return NULL;
	uint32_t tempSize = _scale_colors_size(inScale);
	if((tempSize == 0) || (tempSize > _display_smooth.size))
		return NULL;
	_scale_colors_update(inScale, _display_smooth.colors, tempPalette, (_display_smooth.loop != inScale->loop));
	_display_smooth.loop = inScale->loop;
	return _display_smooth.colors;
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



// Are these the arguments of a display that display_create() can make?
static bool _display_arguments_valid(uint32_t inWidth, uint32_t inHeight, uint32_t inStride, uint32_t inFlags, const void* inBuffer, const void* inPalette) {
	uint32_t tempFormat = (inFlags & 0xF);
	bool     tempRotate = ((inFlags & DISPLAY_ROTATE) != 0);
	if((inWidth == 0) || (inHeight == 0) || ((inStride != 0) && (inStride < inWidth)))
		return false;
	if((tempFormat == DISPLAY_FORMAT_NONE) || (tempFormat > DISPLAY_FORMAT_LAST))
		return false;

	if((inFlags & DISPLAY_STRETCH) == 0) {
		if((inWidth > (tempRotate ? SCREEN_HEIGHT : SCREEN_WIDTH)) || (inHeight > (tempRotate ? SCREEN_WIDTH : SCREEN_HEIGHT)))
			return false;
	} else {
		if((inFlags & DISPLAY_KEEP_HEIGHT) && (inHeight > (tempRotate ? SCREEN_WIDTH : SCREEN_HEIGHT)))
			return false;
		if(inFlags & _DISPLAY_SIZE_MASK) {
			// The filters make 16 pixels at a time, which are a column of the screen for a display that is rotated.
			uint32_t tempWidth  = _DISPLAY_SIZE_WIDTH(inFlags);
			uint32_t tempHeight = _DISPLAY_SIZE_HEIGHT(inFlags);
			if((tempWidth == 0) || (tempWidth > SCREEN_WIDTH) || (tempHeight == 0) || (tempHeight > SCREEN_HEIGHT))
				return false;
			if(((tempWidth % _DISPLAY_BLOCK) != 0) || (tempRotate && ((tempHeight % _DISPLAY_BLOCK) != 0)))
				return false;
		}
	}

	// The memory of the application, which it can't give when the pixels go straight to the screen.
	if((inBuffer != NULL) && ((inFlags & (DISPLAY_LINES | DISPLAY_DIRECT)) || ((uintptr_t)inBuffer & 0x3)))
		return false;
	if(((tempFormat == DISPLAY_FORMAT_CLUT4) || (tempFormat == DISPLAY_FORMAT_CLUT8)) && ((uintptr_t)inPalette & 0x3))
		return false;
	if((inFlags & DISPLAY_DIRECT) == 0)
		return true;
	return ((tempFormat == DISPLAY_FORMAT_RGB565) && ((inFlags & (DISPLAY_LINES | DISPLAY_HFLIP | DISPLAY_VFLIP | DISPLAY_ROTATE)) == 0)
		&& (inWidth == SCREEN_WIDTH) && (inHeight == SCREEN_HEIGHT) && ((inStride == 0) || (inStride == SCREEN_WIDTH)));
}

// Gets the memory that display_flip() and display_lines() need for a display. All the displays share it.
static bool _display_memory_create(const display* inDisplay, const _display_area_t* inArea) {
	uint32_t tempFlags = inDisplay->flags;
	if((_display_work == NULL) && _display_work_needed(tempFlags) && !_display_scaled(inDisplay->width, inDisplay->height, tempFlags, inArea)) {
		_display_work = _display_work_create();
		if(_display_work == NULL)
			return false;
	}
	bool tempSmooth = _display_smooth_create(inDisplay->width, inDisplay->height, tempFlags, inArea);
	if(((tempFlags & 0xF) != DISPLAY_FORMAT_RGB565) || (tempFlags & (DISPLAY_FILTER_LINEAR | DISPLAY_ROTATE))) {
		// The answer takes a while: better now than when the first image is shown.
		if(mxu_usable() && (tempFlags & DISPLAY_LINES) && !tempSmooth && (_display_lines.colors == NULL) && (_display_format_size[tempFlags & 0xF] == 8))
			_display_lines.colors = malloc(_DISPLAY_COLORS_SIZE); // Without it, these images are only slower.
	}
	return true;
}

// Gives its palette to a display: the one of the application, or its own one, if its format needs one.
static bool _display_palette_create(display* ioDisplay, void* inPalette) {
	uint32_t tempFormat = (ioDisplay->flags & 0xF);
	uint32_t tempSize   = 0;
	if(tempFormat == DISPLAY_FORMAT_CLUT4)
		tempSize = (16 * 2);
	else if(tempFormat == DISPLAY_FORMAT_CLUT8)
		tempSize = (256 * 2);
	if((tempSize != 0) && (inPalette != NULL)) {
		ioDisplay->palette = inPalette;
		ioDisplay->flags  |= DISPLAY_PALETTE_STATIC;
		return true;
	}
	// Without a palette from the application, DISPLAY_PALETTE_STATIC has no effect.
	ioDisplay->flags &= ~DISPLAY_PALETTE_STATIC;
	if(tempSize == 0)
		return true;
	ioDisplay->palette = calloc(1, tempSize);
	return (ioDisplay->palette != NULL);
}

// Gives its pixels to a display: the screen, those of the application, or its own ones.
static bool _display_buffer_create(display* ioDisplay, void* inBuffer, const _display_area_t* inArea) {
	uint32_t tempFlags = ioDisplay->flags;
	ioDisplay->flags |= DISPLAY_BUFFER_STATIC;
	if(tempFlags & DISPLAY_DIRECT) {
		ioDisplay->buffer = _lcd_get_frame();
		return true;
	}
	if(inBuffer != NULL) {
		ioDisplay->buffer = inBuffer;
		return true;
	}
	if((tempFlags & DISPLAY_LINES) && _display_lines_direct(ioDisplay->width, ioDisplay->height, tempFlags, inArea))
		return true; // There are none: the lines go straight to the screen.

	// Without a buffer from the application, DISPLAY_BUFFER_STATIC has no effect.
	ioDisplay->flags &= ~DISPLAY_BUFFER_STATIC;
	size_t tempSize = _display_buffer_size(ioDisplay);
	if(tempFlags & DISPLAY_LINES)
		tempSize = (((ioDisplay->width * ioDisplay->height * 2) + 3) & ~3); // display_lines() makes RGB565 pixels, one line right after the other.
	ioDisplay->buffer = __image_malloc(tempSize);
	if(ioDisplay->buffer == NULL)
		return false;
	memset(ioDisplay->buffer, 0, tempSize);
	return true;
}

display* _display_create_plain(uint16_t inWidth, uint16_t inHeight, uint16_t inStride, uint32_t inFlags, void* inBuffer, void* inPalette) {
	if(!_display_arguments_valid(inWidth, inHeight, inStride, inFlags, inBuffer, inPalette))
		return NULL;

	display* tempDisplay = (display*)malloc(sizeof(display));
	if(tempDisplay == NULL)
		return NULL;
	_display_black_forget(); // The program may have shown something else by other means.
	tempDisplay->width   = inWidth;
	tempDisplay->height  = inHeight;
	tempDisplay->stride  = (inStride == 0 ? inWidth : inStride);
	tempDisplay->flags   = inFlags;
	tempDisplay->buffer  = NULL;
	tempDisplay->palette = NULL;

	// display_delete() undoes any part of this.
	uint32_t        tempFormat = (inFlags & 0xF);
	_display_area_t tempArea;
	_display_area_set(&tempArea, inWidth, inHeight, inFlags);
	_display_work_count++;
	_display_lut_ref[tempFormat]++;
	if(((_display_lut_ref[tempFormat] == 1) && !_display_lut_create(tempFormat)) || !_display_memory_create(tempDisplay, &tempArea)
			|| !_display_palette_create(tempDisplay, inPalette) || !_display_buffer_create(tempDisplay, inBuffer, &tempArea)) {
		display_delete(tempDisplay);
		return NULL;
	}
	return tempDisplay;
}

display* display_create_fastest() {
	return display_create(SCREEN_WIDTH, SCREEN_HEIGHT, SCREEN_WIDTH, (DISPLAY_FORMAT_RGB565 | DISPLAY_BUFFER_STATIC), NULL, NULL);
}

void display_delete(display* inDisplay) {
	if(inDisplay == NULL)
		return;
	_display_black_forget();
	if(_display_lines.owner == inDisplay)
		_display_lines.owner = NULL;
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
		free(_display_lines.colors);
		_display_lines.colors = NULL;
		free(_display_smooth.memory);
		_display_smooth.memory = NULL;
		_display_smooth.size   = 0;
	}
	free(inDisplay);
}



void display_clear(display* inDisplay) {
	if(inDisplay == NULL)
		return;
	if((inDisplay->flags & DISPLAY_LINES) == 0)
		memset(inDisplay->buffer, 0x00, _display_buffer_size(inDisplay));
	else if(inDisplay->buffer != NULL)
		memset(inDisplay->buffer, 0x00, (inDisplay->width * inDisplay->height * 2));
	else
		memset(_lcd_get_frame(), 0x00, (SCREEN_WIDTH * SCREEN_HEIGHT * 2));
}



// RGB565 colors. The formats of 16 bits are converted two pixels at a time.
#define _display_rgba5551(inC) (((inC) & 0xFFC0FFC0) | (((inC) >> 5) & 0x00200020) | (((inC) >> 1) & 0x001F001F))
#define _display_abgr1555(inC) ((((inC) << 11) & 0xF800F800) | (((inC) << 1) & 0x07C007C0) | (((inC) >> 10) & 0x001F001F))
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
		case DISPLAY_FORMAT_ABGR1555:
			for(; inCount != 0; inCount--) {
				_display_next(c, (const uint16_t*)inSrc);
				*(outLine++) = _display_abgr1555(c);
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
				__word_at(outLine, 0) = _display_rgba5551(a);
				__word_at(outLine, 1) = _display_rgba5551(b);
				inSrc += 8);
			break;
		case DISPLAY_FORMAT_ABGR1555:
			_display_blocks(if(inCount > 32) __dcache_line_fetch(inSrc + 64),
				a = ((const _display_pair_t*)inSrc)[0].value;
				b = ((const _display_pair_t*)inSrc)[1].value;
				__word_at(outLine, 0) = _display_abgr1555(a);
				__word_at(outLine, 1) = _display_abgr1555(b);
				inSrc += 8);
			break;
		case DISPLAY_FORMAT_RGBA4444:
			_display_blocks(if(inCount > 32) __dcache_line_fetch(inSrc + 64),
				a = ((const _display_pair_t*)inSrc)[0].value;
				b = ((const _display_pair_t*)inSrc)[1].value;
				__word_at(outLine, 0) = _display_rgba4444(a);
				__word_at(outLine, 1) = _display_rgba4444(b);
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

// Rotated images: 16 lines make 16 columns of the screen.
extern void _display_mxu_rotate(uint16_t* outDest, int32_t inDestPitch, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inTiles, uint16_t* inDestNext, const uint16_t* inSrcNext);
extern void _display_mxu_rotate_clut8(uint16_t* outDest, int32_t inDestPitch, const uint8_t* inSrc, int32_t inSrcPitch, uint32_t inTiles, uint16_t* inDestNext, const uint8_t* inSrcNext, const uint32_t* inColors);

// How many pixels an image of 8 bits needs for its colors to be worth making.
#define _DISPLAY_MXU_COLORS 1024

// Chooses it. ioColors is some memory for the colors, _DISPLAY_COLORS_SIZE bytes to be kept until the image is shown, or NULL.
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
		case DISPLAY_FORMAT_ABGR1555:
			_display_mxu.convert = _mxu_convert_bgr555;
			break;
		case DISPLAY_FORMAT_RGB888:
			_display_mxu.convert = _mxu_convert_rgb24;
			break;
		case DISPLAY_FORMAT_RGBA8888:
			_display_mxu.convert = _mxu_convert_rgb32;
			break;
		default:
			if((ioColors == NULL) || ((inDisplay->width * inDisplay->height) < _DISPLAY_MXU_COLORS))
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
static void _display_line_shrink(uint16_t* outLine, display* inDisplay, uint32_t inY, uint32_t inPos, uint32_t inStep, uint32_t inCount) __attribute__((noinline));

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
	if((tempSize == 16) && (tempFormat != DISPLAY_FORMAT_RGB565) && (inStep != 0x10000)) {
		_display_line_shrink(outLine, inDisplay, inY, inPos, inStep, inCount);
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



// When a line of 16 bits is shrunk, its pixels are converted once they follow each other, several at a time.
static void _display_line_shrink(uint16_t* outLine, display* inDisplay, uint32_t inY, uint32_t inPos, uint32_t inStep, uint32_t inCount) {
	uint16_t  tempSpace[SCREEN_WIDTH + _DISPLAY_BLOCK];
	uint16_t* tempLine  = (uint16_t*)(((uintptr_t)tempSpace + (DCACHE_LINE_SIZE - 1)) & ~(DCACHE_LINE_SIZE - 1));
	display   tempImage = *inDisplay;
	tempImage.flags  = DISPLAY_FORMAT_RGB565;
	_display_line_read(tempLine, &tempImage, inY, inPos, inStep, inCount);
	tempImage.flags  = inDisplay->flags;
	tempImage.buffer = tempLine;
	tempImage.stride = 0;
	tempImage.height = 1;
	_display_line_read(outLine, &tempImage, 0, 0, 0x10000, inCount);
}



// How the width or the height of the image is spread over the area of the screen it covers.
typedef struct {
	uint32_t count; // Number of pixels of the screen.
	uint32_t pos;   // Position in the image of the first of these pixels, as 16.16 fixed point.
	uint32_t step;  // Distance between two positions: 0x10000 when each pixel of the image makes one of the screen.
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
#ifdef _DISPLAY_MXU
	if((inWidth == _DISPLAY_BLOCK) && ((inHeight % _DISPLAY_BLOCK) == 0) && mxu_usable()) {
		_display_mxu_rotate(outLine, (SCREEN_WIDTH * 2), inColumn, (SCREEN_HEIGHT * 2), (inHeight / _DISPLAY_BLOCK), NULL, NULL);
		return;
	}
#endif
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

#define _DISPLAY_SCALE_MAX 640 // Widest image that scale_lines() makes narrower or wider.

// The first inCount pixels of line inY of an image, as RGB565 ones.
static void _display_line_convert(uint16_t* outLine, display* inDisplay, uint32_t inY, uint32_t inCount) {
#ifdef _DISPLAY_MXU
	if(_display_mxu.convert != NULL) {
		uint32_t       tempPitch = ((inDisplay->stride * _display_format_size[inDisplay->flags & 0xF]) >> 3);
		const uint8_t* tempSrc   = &((const uint8_t*)inDisplay->buffer)[inY * tempPitch];
		if((((uintptr_t)tempSrc & _display_mxu.align) | ((uintptr_t)outLine & (DCACHE_LINE_SIZE - 1)) | (inCount % _DISPLAY_BLOCK)) == 0) {
			_display_mxu.convert(outLine, tempSrc, (inCount / _DISPLAY_BLOCK), ((inY + 1) < inDisplay->height ? (int32_t)tempPitch : 0), _display_mxu.colors);
			return;
		}
	}
#endif
	_display_line_read(outLine, inDisplay, inY, 0, 0x10000, inCount);
}

// See scale.c.
extern void _scale_line_masks(const scale_image* inImage, uint16_t* outLine, const uint16_t* inSrc, int32_t inAfter, uint32_t inHalf, uint32_t inQuarter);
extern void _scale_line_mix(scale_image* ioImage, const uint16_t* inMade);

// Line inY of an image of 16 bits that becomes narrower, smoothed before its pixels are converted: there are fewer of them then.
// ioLine is some memory for such a line, at the start of a line of the cache.
static void _display_line_narrow(uint16_t* outLine, uint16_t* ioLine, const scale_image* inScale, display* inDisplay, uint32_t inY) {
	uint32_t        tempFormat  = (inDisplay->flags & 0xF);
	const uint16_t* tempSrc     = &((const uint16_t*)inDisplay->buffer)[inY * inDisplay->stride];
	int32_t         tempAfter   = ((inY + 1) < inDisplay->height ? (inDisplay->stride * 2) : 0);
	uint32_t        tempHalf    = 0xEEEEEEEE; // RGBA4444
	uint32_t        tempQuarter = 0x33333333;
	if(tempFormat == DISPLAY_FORMAT_RGBA5551) {
		tempHalf    = 0xF7BCF7BC;
		tempQuarter = 0x39CE39CE;
	} else if(tempFormat == DISPLAY_FORMAT_ABGR1555) {
		tempHalf    = 0x7BDE7BDE;
		tempQuarter = 0x1CE71CE7;
	}
	_scale_line_masks(inScale, ioLine, tempSrc, tempAfter, tempHalf, tempQuarter);

	display tempImage;
	tempImage.height  = 1;
	tempImage.stride  = 0;
	tempImage.flags   = tempFormat;
	tempImage.buffer  = ioLine;
	tempImage.palette = NULL;
	_display_line_convert(outLine, &tempImage, 0, inScale->destWidth);
}

// Gives the next line of an image to scale_lines(), once its pixels are RGB565 ones: it is line inY of inDisplay.
static void _display_scale_line(scale_image* ioScale, display* inDisplay, uint32_t inY) {
	uint16_t* tempPlace = scale_place(ioScale);
	if((tempPlace == NULL) && (ioScale->state == 0)) {
		scale_lines(ioScale, NULL, 0, 1); // It is not shown.
		return;
	}
	if(ioScale->srcWidth == ioScale->destWidth) {
		if(tempPlace != NULL) {
			_display_line_convert(tempPlace, inDisplay, inY, ioScale->destWidth);
			scale_lines(ioScale, NULL, 0, 1);
			return;
		}
#ifdef _DISPLAY_MXU
	} else if(!ioScale->linear && (_display_mxu.convert == _mxu_convert_clut8) && (((uintptr_t)tempPlace & (DCACHE_LINE_SIZE - 1)) == 0)) {
		const uint8_t* tempSrc  = &((const uint8_t*)inDisplay->buffer)[inY * inDisplay->stride];
		const uint8_t* tempNext = ((inY + 1) < inDisplay->height ? (tempSrc + inDisplay->stride) : tempSrc);
		_display_mxu_widen(tempPlace, tempSrc, tempNext, _display_mxu.colors);
		scale_lines(ioScale, NULL, 0, 1);
		return;
#endif
	}
	uint16_t  tempSpace[_DISPLAY_SCALE_MAX + _DISPLAY_BLOCK];
	uint16_t* tempLine = (uint16_t*)(((uintptr_t)tempSpace + (DCACHE_LINE_SIZE - 1)) & ~(DCACHE_LINE_SIZE - 1));
	if((_display_format_size[inDisplay->flags & 0xF] == 16) && (ioScale->srcWidth > ioScale->destWidth)) {
		if(tempPlace != NULL) {
			_display_line_narrow(tempPlace, tempLine, ioScale, inDisplay, inY);
			scale_lines(ioScale, NULL, 0, 1);
		} else {
			// The end of tempLine is free: the destination is at most half as wide as _DISPLAY_SCALE_MAX.
			_display_line_narrow(&tempLine[_DISPLAY_SCALE_MAX / 2], tempLine, ioScale, inDisplay, inY);
			_scale_line_mix(ioScale, &tempLine[_DISPLAY_SCALE_MAX / 2]);
		}
		return;
	}
	_display_line_convert(tempLine, inDisplay, inY, ioScale->srcWidth);
	scale_lines(ioScale, tempLine, 0, 1);
}



// Starts the image whose lines display_lines() is given.
static void _display_lines_start(display* inDisplay) {
	uint32_t tempFlags = inDisplay->flags;
	_display_lines.owner  = inDisplay;
	_display_lines.smooth = NULL;
	if(inDisplay->buffer != NULL) {
#ifdef _DISPLAY_MXU
		_display_mxu_start(inDisplay, _display_lines.colors);
#endif
		return; // display_flip() will show it.
	}

	uint16_t*       tempScreen = (uint16_t*)_lcd_get_frame();
	_display_area_t tempArea;
	_display_area_set(&tempArea, inDisplay->width, inDisplay->height, tempFlags);
	_display_black_draw(tempScreen, &tempArea, true);
	bool     tempLinear = ((tempFlags & DISPLAY_STRETCH) && (tempFlags & DISPLAY_FILTER_LINEAR));
	uint32_t tempWidth  = inDisplay->width;
	_display_lines.step = 0;
	if(!tempLinear && (tempWidth != tempArea.width) && !_display_scaled(tempWidth, inDisplay->height, tempFlags, &tempArea)) {
		// scale_lines() then only repeats lines that are already as wide as the area.
		_display_axis_t tempAxis;
		_display_axis_set(&tempAxis, tempWidth, tempArea.width, tempFlags, false);
		_display_lines.pos  = tempAxis.pos;
		_display_lines.step = tempAxis.step;
		tempWidth = tempArea.width;
	}
	(void)scale_begin(&_display_lines.scale, _display_area_start(tempScreen, &tempArea), (SCREEN_WIDTH * 2), tempArea.width, tempArea.height, tempWidth, inDisplay->height, tempLinear);
	_display_lines.smooth = _display_smooth_colors(&_display_lines.scale, inDisplay);
#ifdef _DISPLAY_MXU
	if(_display_lines.smooth == NULL)
		_display_mxu_start(inDisplay, _display_lines.colors);
#endif
}

void display_lines(display* inDisplay, uint32_t inLine, uint32_t inCount, const void* inPixels) {
	if((inDisplay == NULL) || (inPixels == NULL) || ((inDisplay->flags & DISPLAY_LINES) == 0))
		return;
	if((inLine >= inDisplay->height) || (inCount > (inDisplay->height - inLine)))
		return;
	if((_display_lines.owner != inDisplay) || (inLine == 0))
		_display_lines_start(inDisplay);

	scale_image* tempScale  = &_display_lines.scale;
	uint32_t     tempFormat = (inDisplay->flags & 0xF);
	if(inDisplay->buffer == NULL) {
		if(tempScale->line != inLine)
			scale_seek(tempScale, inLine);
		if((tempFormat == DISPLAY_FORMAT_RGB565) && (_display_lines.step == 0)) {
			scale_lines(tempScale, (const uint16_t*)inPixels, (inDisplay->stride * 2), inCount);
			return;
		}
		if(_display_lines.smooth != NULL) {
			_scale_lines_colors(tempScale, (const uint8_t*)inPixels, inDisplay->stride, inCount, _display_lines.smooth);
			return;
		}
	}

	// An image which only has these lines.
	display  tempImage;
	uint32_t i;
	tempImage.width   = inDisplay->width;
	tempImage.height  = inCount;
	tempImage.stride  = inDisplay->stride;
	tempImage.flags   = tempFormat;
	tempImage.buffer  = (void*)inPixels;
	tempImage.palette = inDisplay->palette;
	for(i = 0; i < inCount; i++) {
		if(inDisplay->buffer != NULL) {
			_display_line_convert(&((uint16_t*)inDisplay->buffer)[(inLine + i) * inDisplay->width], &tempImage, i, inDisplay->width);
		} else if(_display_lines.step != 0) {
			uint16_t* tempPlace = scale_place(tempScale);
			if(tempPlace != NULL)
				_display_line_read(tempPlace, &tempImage, i, _display_lines.pos, _display_lines.step, tempScale->destWidth);
			scale_lines(tempScale, NULL, 0, 1);
		} else {
			_display_scale_line(tempScale, &tempImage, i);
		}
	}
}

void display_palette_update(display* inDisplay) {
	// The other functions read the palette each time.
	if((inDisplay == NULL) || (_display_lines.owner != inDisplay) || (inDisplay->palette == NULL))
		return;
	if(_display_lines.smooth != NULL) {
		_display_lines.smooth = _display_smooth_colors(&_display_lines.scale, inDisplay);
		return;
	}
#ifdef _DISPLAY_MXU
	if(_display_mxu.convert == _mxu_convert_clut8)
		_mxu_convert_colors((uint32_t*)_display_mxu.colors, (const uint16_t*)inDisplay->palette);
#endif
}



// Shows an image that is not rotated: each line of the screen comes from one line of the image, or from two with the linear filter.
static void _display_flip_lines(uint16_t* outDest, _display_work_t* ioWork, display* inDisplay, const _display_axis_t* inAxisX, const _display_axis_t* inAxisY, bool inLinear) {
	// Most lines can be made at once, without looking for the way to do it each time: whole lines of the cache, that are not
	// filtered.
	enum { LINE_ANY, LINE_COPY, LINE_RESIZE, LINE_CONVERT, LINE_DOUBLE } tempWay = LINE_ANY;
	uint32_t       tempFormat = (inDisplay->flags & 0xF);
	const uint8_t* tempSrc    = (const uint8_t*)inDisplay->buffer;
	uint32_t       tempPitch  = ((inDisplay->stride * _display_format_size[tempFormat]) >> 3);
	bool           tempWhole  = ((((uintptr_t)outDest & (DCACHE_LINE_SIZE - 1)) == 0) && ((inAxisX->count % _DISPLAY_BLOCK) == 0));
	uint32_t       tempPos    = inAxisY->pos;
	if(!inLinear) {
		if(tempFormat == DISPLAY_FORMAT_RGB565) {
			if(inAxisX->step == 0x10000)
				tempWay = LINE_COPY;
			else if(tempWhole)
				tempWay = LINE_RESIZE;
		}
#ifdef _DISPLAY_MXU
		else if(tempWhole && (_display_mxu.convert != NULL) && ((((uintptr_t)tempSrc | tempPitch) & _display_mxu.align) == 0)) {
			if(inAxisX->step == 0x10000)
				tempWay = LINE_CONVERT;
			else if((inAxisX->step == 0x8000) && (_display_mxu.convert == _mxu_convert_clut8))
				tempWay = LINE_DOUBLE;
		}
#endif
	}
	if((tempWay == LINE_COPY) && (inAxisY->step == 0x10000) && (tempPitch == (SCREEN_WIDTH * 2)) && (inAxisX->count == SCREEN_WIDTH)) {
		// The lines follow each other in both images.
		memcpy(outDest, &tempSrc[(tempPos >> 16) * tempPitch], (inAxisY->count * tempPitch));
		return;
	}

	uint32_t j;
	for(j = 0; j < inAxisY->count; j++, outDest += SCREEN_WIDTH, tempPos += inAxisY->step) {
		// When a line of the image makes several ones of the screen, the next ones are copies.
		if(!inLinear && (j != 0) && ((tempPos >> 16) == ((tempPos - inAxisY->step) >> 16))) {
			memcpy(outDest, (outDest - SCREEN_WIDTH), (inAxisX->count << 1));
			continue;
		}
		if(tempWay == LINE_ANY) {
			_display_line_make(outDest, ioWork, inDisplay, inAxisX, tempPos);
			continue;
		}
		const uint8_t* tempLine = &tempSrc[(tempPos >> 16) * tempPitch];
		if(tempWay == LINE_COPY) {
			memcpy(outDest, tempLine, (inAxisX->count << 1));
			continue;
		}
		if(tempWay == LINE_RESIZE) {
			_display_blocks_16bit(outDest, (const uint16_t*)tempLine, inAxisX->pos, inAxisX->step, inAxisX->count);
			continue;
		}
#ifdef _DISPLAY_MXU
		int32_t tempNext = 0;
		if(((tempPos >> 16) + _display_mxu.next) < inDisplay->height)
			tempNext = (_display_mxu.next * (int32_t)tempPitch);
		if(tempWay == LINE_CONVERT)
			_display_mxu.convert(outDest, tempLine, (inAxisX->count / _DISPLAY_BLOCK), tempNext, _display_mxu.colors);
		else
			_display_mxu_double(outDest, tempLine, (inAxisX->count / _DISPLAY_BLOCK), (tempLine + tempNext), _display_mxu.colors);
#endif
	}
}

// Shows a rotated image: each of its lines makes a column of the screen. As many columns as a line of the cache holds are written
// together.
static void _display_flip_columns(uint16_t* outDest, _display_work_t* ioWork, display* inDisplay, const _display_axis_t* inAxisX, const _display_axis_t* inAxisY) {
	uint32_t tempPos   = inAxisY->pos;
	uint32_t tempCount = (((0 - (uintptr_t)outDest) & (DCACHE_LINE_SIZE - 1)) >> 1);
	uint32_t i, j;
#ifdef _DISPLAY_MXU
	// An image that keeps its size does not have to be copied before. 16 of its lines have to stay in the cache together.
	uint32_t tempFormat = (inDisplay->flags & 0xF);
	bool     tempVFlip  = ((inDisplay->flags & DISPLAY_VFLIP) != 0);
	int32_t  tempPitch  = ((inDisplay->stride * _display_format_size[tempFormat]) >> 3);
	bool     tempTiles  = (((inAxisX->step + 0x10000) & ~0x20000) == 0) && (((inAxisY->step + 0x10000) & ~0x20000) == 0) && ((inAxisX->count % _DISPLAY_BLOCK) == 0) && ((tempPitch % 1024) != 0);
	if(tempFormat == DISPLAY_FORMAT_RGB565)
		tempTiles = (tempTiles && ((((uintptr_t)inDisplay->buffer | tempPitch) & 3) == 0) && mxu_usable());
	else
		tempTiles = (tempTiles && (_display_mxu.convert == _mxu_convert_clut8));
#endif
	for(j = inAxisY->count; j != 0; j -= tempCount, outDest += tempCount) {
		if((tempCount == 0) || (j < inAxisY->count))
			tempCount = _DISPLAY_BLOCK;
		if(tempCount > j)
			tempCount = j;
#ifdef _DISPLAY_MXU
		if(tempTiles && (tempCount == _DISPLAY_BLOCK)) {
			const uint8_t* tempSrc       = &((const uint8_t*)inDisplay->buffer)[(int32_t)(tempPos >> 16) * tempPitch];
			int32_t        tempSrcPitch  = (inAxisY->step == 0x10000 ? tempPitch : -tempPitch);
			uint16_t*      tempOut       = (tempVFlip ? &outDest[(inAxisX->count - 1) * SCREEN_WIDTH] : outDest);
			int32_t        tempOutPitch  = (tempVFlip ? -(SCREEN_WIDTH * 2) : (SCREEN_WIDTH * 2));
			// What comes after these columns, unless they are the last ones.
			bool           tempMore      = (j >= (2 * _DISPLAY_BLOCK));
			const uint8_t* tempSrcNext   = (tempMore ? (tempSrc + (tempSrcPitch * _DISPLAY_BLOCK)) : NULL);
			uint16_t*      tempOutNext   = (tempMore ? (tempOut + _DISPLAY_BLOCK) : NULL);
			if(tempFormat == DISPLAY_FORMAT_RGB565)
				_display_mxu_rotate(tempOut, tempOutPitch, (const uint16_t*)tempSrc, tempSrcPitch, (inAxisX->count / _DISPLAY_BLOCK), tempOutNext, (const uint16_t*)tempSrcNext);
			else
				_display_mxu_rotate_clut8(tempOut, tempOutPitch, tempSrc, tempSrcPitch, (inAxisX->count / _DISPLAY_BLOCK), tempOutNext, tempSrcNext, _display_mxu.colors);
			tempPos += (inAxisY->step * _DISPLAY_BLOCK);
			continue;
		}
#endif
		for(i = 0; i < tempCount; i++, tempPos += inAxisY->step)
			_display_line_make(ioWork->column[i], ioWork, inDisplay, inAxisX, tempPos);
		_display_columns_write(outDest, ioWork->column[0], tempCount, inAxisX->count);
	}
}

// Shows an image that neither memcpy() nor scale.h shows. Returns false if there is not enough memory.
static bool _display_flip_any(uint16_t* outScreen, display* inDisplay, const _display_area_t* inArea) {
	uint32_t tempFlags  = inDisplay->flags;
	bool     tempRotate = ((tempFlags & DISPLAY_ROTATE) != 0);
	bool     tempHFlip  = ((tempFlags & DISPLAY_HFLIP) != 0);
	bool     tempVFlip  = ((tempFlags & DISPLAY_VFLIP) != 0);

	// A display that display_create() has not made gets this memory for each image.
	void*            tempMemory = NULL;
	_display_work_t* tempWork   = NULL;
	if(_display_work_needed(tempFlags)) {
		tempMemory = (_display_work != NULL ? _display_work : _display_work_create());
		if(tempMemory == NULL)
			return false;
		tempWork = (_display_work_t*)(((uintptr_t)tempMemory + (DCACHE_LINE_SIZE - 1)) & ~(DCACHE_LINE_SIZE - 1));
		tempWork->y[0] = 0xFFFFFFFF;
		tempWork->y[1] = 0xFFFFFFFF;
	}

	_display_axis_t tempAxisX, tempAxisY; // Width and height of the image.
	if(tempRotate) {
		// The top of the image goes to the right of the screen, and its left to the top.
		_display_axis_set(&tempAxisX, inDisplay->width, inArea->height, tempFlags, tempVFlip);
		_display_axis_set(&tempAxisY, inDisplay->height, inArea->width, tempFlags, !tempHFlip);
	} else {
		_display_axis_set(&tempAxisX, inDisplay->width, inArea->width, tempFlags, tempHFlip);
		_display_axis_set(&tempAxisY, inDisplay->height, inArea->height, tempFlags, tempVFlip);
	}
#ifdef _DISPLAY_MXU
	if(tempWork != NULL)
		_display_mxu_set(tempWork, inDisplay, &tempAxisX, &tempAxisY, outScreen);
	if(tempAxisY.step >= 0x20000)
		_display_mxu.next = ((int32_t)tempAxisY.step >> 16);
#endif

	uint16_t* tempDest = _display_area_start(outScreen, inArea);
	if(tempRotate)
		_display_flip_columns(tempDest, tempWork, inDisplay, &tempAxisX, &tempAxisY);
	else
		_display_flip_lines(tempDest, tempWork, inDisplay, &tempAxisX, &tempAxisY, ((~tempFlags & (DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR)) == 0));
	if(tempMemory != _display_work)
		free(tempMemory);
	return true;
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
		if(_display_black_some)
			_display_black_of(inDisplay->buffer)->area = 0; // The application has drawn there.
		__dcache_writeback_all();
		_lcd_set_frame();
		inDisplay->buffer = _lcd_get_frame();
		return inDisplay->buffer;
	}

	uint16_t* tempScreen = (uint16_t*)_lcd_get_frame();
	display   tempImage;
	_display_lines.owner = NULL; // The next line will be the one of a new image, whatever is shown now.
	if(tempFlags & DISPLAY_LINES) {
		if(inDisplay->buffer == NULL) {
			__dcache_writeback_all();
			_lcd_set_frame();
			return tempScreen;
		}
		// The image that display_lines() has made.
		tempFormat        = DISPLAY_FORMAT_RGB565;
		tempFlags         = ((tempFlags & ~(uint32_t)0xF) | DISPLAY_FORMAT_RGB565);
		tempImage         = *inDisplay;
		tempImage.stride  = inDisplay->width;
		tempImage.flags   = tempFlags;
		tempImage.palette = NULL;
		inDisplay         = &tempImage;
	}

	_display_area_t tempArea;
	_display_area_set(&tempArea, inDisplay->width, inDisplay->height, tempFlags);
	_display_black_draw(tempScreen, &tempArea, _display_black_once(tempFlags));
	bool tempFull   = ((tempArea.width == SCREEN_WIDTH) && (tempArea.height == SCREEN_HEIGHT));
	bool tempSimple = ((tempFormat == DISPLAY_FORMAT_RGB565) && ((tempFlags & (DISPLAY_HFLIP | DISPLAY_VFLIP | DISPLAY_ROTATE)) == 0));
	bool tempScaled = _display_scaled(inDisplay->width, inDisplay->height, tempFlags, &tempArea);
	scale_image     tempScale;
	const uint32_t* tempSmooth = NULL;
	if(tempScaled) {
		(void)scale_begin(&tempScale, _display_area_start(tempScreen, &tempArea), (SCREEN_WIDTH * 2), tempArea.width, tempArea.height, inDisplay->width, inDisplay->height, ((tempFlags & DISPLAY_FILTER_LINEAR) != 0));
		tempSmooth = _display_smooth_colors(&tempScale, inDisplay);
	}
#ifdef _DISPLAY_MXU
	uint32_t tempColors[_DISPLAY_COLORS_SIZE / 4];
	if(tempSmooth == NULL)
		_display_mxu_start(inDisplay, tempColors);
#endif
	if(tempSimple && tempFull && (inDisplay->width == SCREEN_WIDTH) && (inDisplay->height == SCREEN_HEIGHT) && (inDisplay->stride == SCREEN_WIDTH)) {
		memcpy(tempScreen, inDisplay->buffer, (SCREEN_WIDTH * SCREEN_HEIGHT * 2));
	} else if(tempSmooth != NULL) {
		_scale_lines_colors(&tempScale, (const uint8_t*)inDisplay->buffer, inDisplay->stride, inDisplay->height, tempSmooth);
	} else if(tempScaled) {
		if(tempFormat == DISPLAY_FORMAT_RGB565) {
			scale_lines(&tempScale, (const uint16_t*)inDisplay->buffer, (inDisplay->stride * 2), inDisplay->height);
		} else {
			uint32_t i;
			for(i = 0; i < inDisplay->height; i++)
				_display_scale_line(&tempScale, inDisplay, i);
		}
	} else if(!_display_flip_any(tempScreen, inDisplay, &tempArea)) {
		return NULL;
	}

	__dcache_writeback_all();
	_lcd_set_frame();
	return inDisplay->buffer;
}
