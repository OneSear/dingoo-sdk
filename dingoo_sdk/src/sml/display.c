#include <stdlib.h>
#include <string.h>
#include <dingoo/slcd.h>
#include <dingoo/cache.h>
#include <sml/display.h>

#define SCREEN_WIDTH  320
#define SCREEN_HEIGHT 240

uint16_t* g_pGameDecodeBuf = NULL;

bool _display_buffer_allocated = false;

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

	_display_lut_ref[inFlags & 0xF]++;
	if((_display_lut_ref[inFlags & 0xF] == 1) && !_display_lut_create(inFlags & 0xF)) {
		display_delete(tempDisplay);
		return NULL;
	}

	if((((inFlags & 0xF) == DISPLAY_FORMAT_CLUT4) || ((inFlags & 0xF) == DISPLAY_FORMAT_CLUT8)) && (inPalette != NULL)) {
		if((uintptr_t)inPalette & 0x3) {
			display_delete(tempDisplay);
			return NULL;
		}
		tempDisplay->palette = inPalette;
		tempDisplay->flags |= DISPLAY_PALETTE_STATIC;
	} else {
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
		if(inBuffer == g_pGameDecodeBuf) {
			if(_display_buffer_allocated) {
				display_delete(tempDisplay);
				return NULL;
			}
			_display_buffer_allocated = true;
		}
		tempDisplay->buffer = inBuffer;
		tempDisplay->flags |= DISPLAY_BUFFER_STATIC;
	} else {
		uintptr_t tempBuffSize = _display_buffer_size(tempDisplay);
		if(inFlags & DISPLAY_BUFFER_STATIC) {
			if((_display_buffer_allocated) || (tempBuffSize > (SCREEN_WIDTH * SCREEN_HEIGHT * 2))) {
				display_delete(tempDisplay);
				return NULL;
			}
			tempDisplay->buffer = g_pGameDecodeBuf;
			_display_buffer_allocated = true;
		} else {
			tempDisplay->buffer = malloc(tempBuffSize);
			if(tempDisplay->buffer == NULL) {
				display_delete(tempDisplay);
				return NULL;
			}
		}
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
	else if(inDisplay->buffer == g_pGameDecodeBuf)
		_display_buffer_allocated = false;
	_display_lut_ref[inDisplay->flags & 0xF]--;
	if(_display_lut_ref[inDisplay->flags & 0xF] == 0) {
		free(_display_lut[inDisplay->flags & 0xF]);
		_display_lut[inDisplay->flags & 0xF] = NULL;
	}
	free(inDisplay);
}



void display_clear(display* inDisplay) {
	if(inDisplay == NULL)
		return;
	memset(inDisplay->buffer, 0x00, _display_buffer_size(inDisplay));
}



// Reads inCount pixels of line inY of the image as RGB565. The first one is at inPos, the next ones every inStep, both given
// as 16.16 fixed point.
static void _display_line_read(uint16_t* outLine, display* inDisplay, uint32_t inY, uint32_t inPos, uint32_t inStep, uint32_t inCount) {
	uint32_t  tempFormat  = (inDisplay->flags & 0xF);
	uint32_t  tempStart   = (inY * inDisplay->stride);
	uint16_t* tempPalette = (inDisplay->palette == NULL ? _display_lut[tempFormat] : (uint16_t*)inDisplay->palette);
	uint8_t*  tempSrc8    = (uint8_t*)inDisplay->buffer;
	uint16_t* tempSrc16   = &((uint16_t*)inDisplay->buffer)[tempStart];
	uint32_t* tempSrc32   = &((uint32_t*)inDisplay->buffer)[tempStart];
	uint32_t  i, c;
	switch(tempFormat) {
		case DISPLAY_FORMAT_GRAY4:
		case DISPLAY_FORMAT_CLUT4:
			// Two pixels per byte: a line may start in the middle of one.
			tempSrc8 += (tempStart >> 1);
			inPos    += ((tempStart & 1) << 16);
			for(; inCount != 0; inCount--, inPos += inStep) {
				i = (inPos >> 16);
				c = tempSrc8[i >> 1];
				*(outLine++) = tempPalette[(i & 1) ? (c & 0xF) : (c >> 4)];
			}
			break;
		case DISPLAY_FORMAT_GRAY8:
		case DISPLAY_FORMAT_CLUT8:
		case DISPLAY_FORMAT_RGB332:
		case DISPLAY_FORMAT_RGBA2222:
			tempSrc8 += tempStart;
			for(; inCount != 0; inCount--, inPos += inStep)
				*(outLine++) = tempPalette[tempSrc8[inPos >> 16]];
			break;
		case DISPLAY_FORMAT_RGB565:
			if(inStep == 0x10000) {
				memcpy(outLine, &tempSrc16[inPos >> 16], (inCount << 1));
				break;
			}
			for(; inCount != 0; inCount--, inPos += inStep)
				*(outLine++) = tempSrc16[inPos >> 16];
			break;
		case DISPLAY_FORMAT_RGBA5551:
			for(; inCount != 0; inCount--, inPos += inStep) {
				c = tempSrc16[inPos >> 16];
				*(outLine++) = ((c & 0xFFC0) | ((c >> 5) & 0x0020) | ((c >> 1) & 0x001F));
			}
			break;
		case DISPLAY_FORMAT_RGBA4444:
			for(; inCount != 0; inCount--, inPos += inStep) {
				c = tempSrc16[inPos >> 16];
				*(outLine++) = ((c & 0xF000) | ((c >> 4) & 0x0800) | ((c >> 1) & 0x0780) | ((c >> 5) & 0x0060) | ((c >> 3) & 0x001E) | ((c >> 7) & 0x0001));
			}
			break;
		case DISPLAY_FORMAT_RGB888:
			tempSrc8 += (tempStart * 3);
			for(; inCount != 0; inCount--, inPos += inStep) {
				i = ((inPos >> 16) * 3);
				*(outLine++) = (((tempSrc8[i] & 0xF8) << 8) | ((tempSrc8[i + 1] & 0xFC) << 3) | (tempSrc8[i + 2] >> 3));
			}
			break;
		case DISPLAY_FORMAT_RGBA8888:
			for(; inCount != 0; inCount--, inPos += inStep) {
				c = tempSrc32[inPos >> 16];
				*(outLine++) = (((c & 0xF8) << 8) | ((c >> 5) & 0x07E0) | ((c >> 19) & 0x001F));
			}
			break;
	}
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
#define _display_spread(inColor) (((inColor) | ((inColor) << 16)) & _DISPLAY_SPREAD_MASK)
#define _display_pack(inSpread) ((inSpread) | ((inSpread) >> 16))
#define _display_fract(inPos) ((((inPos) & 0xFFFF) + 0x0400) >> 11)
#define _display_mix(inA, inB, inFract) (((((inA) << 5) + (((inB) - (inA)) * (inFract)) + 0x02008010) >> 5) & _DISPLAY_SPREAD_MASK)

// Last two lines of the image, resized to the width of the screen: most of them are needed several times.
static uint32_t _display_linear_line[2][SCREEN_WIDTH];
static uint32_t _display_linear_y[2];

static uint32_t* _display_linear_read(display* inDisplay, const _display_axis_t* inAxis, uint32_t inY) {
	uint32_t* tempLine = _display_linear_line[inY & 1];
	if(_display_linear_y[inY & 1] == inY)
		return tempLine;
	_display_linear_y[inY & 1] = inY;

	static uint16_t tempLeft[SCREEN_WIDTH], tempRight[SCREEN_WIDTH];
	uint32_t i, a, b, tempPos = inAxis->pos;
	_display_line_read(tempLeft, inDisplay, inY, inAxis->pos, inAxis->step, inAxis->count);
	if(((inAxis->pos | inAxis->step) & 0xFFFF) == 0) {
		for(i = 0; i < inAxis->count; i++) {
			a = tempLeft[i];
			tempLine[i] = _display_spread(a);
		}
		return tempLine;
	}
	_display_line_read(tempRight, inDisplay, inY, (inAxis->pos + 0x10000), inAxis->step, inAxis->count);
	for(i = 0; i < inAxis->count; i++, tempPos += inAxis->step) {
		a = tempLeft[i];
		b = tempRight[i];
		a = _display_spread(a);
		b = _display_spread(b);
		tempLine[i] = _display_mix(a, b, _display_fract(tempPos));
	}
	return tempLine;
}

// Makes one line of pixels for the screen, from position inPos in the height of the image.
static void _display_line_make(uint16_t* outLine, display* inDisplay, const _display_axis_t* inAxis, uint32_t inPos) {
	if((inDisplay->flags & (DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR)) != (DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR)) {
		_display_line_read(outLine, inDisplay, (inPos >> 16), inAxis->pos, inAxis->step, inAxis->count);
		return;
	}

	uint32_t  i, c, tempFract = _display_fract(inPos);
	uint32_t* tempLine0 = _display_linear_read(inDisplay, inAxis, (inPos >> 16));
	uint32_t* tempLine1 = (tempFract == 0 ? tempLine0 : _display_linear_read(inDisplay, inAxis, ((inPos >> 16) + 1)));
	for(i = 0; i < inAxis->count; i++) {
		c = _display_mix(tempLine0[i], tempLine1[i], tempFract);
		outLine[i] = _display_pack(c);
	}
}

// Same result for a 640x480 RGB565 image, much faster: each pixel of the screen is the average of 4 pixels.
static void _display_half_rgb565(uint16_t* outScreen, display* inDisplay) {
	uint32_t* tempSrc0   = (uint32_t*)inDisplay->buffer;
	uint32_t  tempStride = (inDisplay->stride >> 1);
	uint32_t  i, j;
	for(j = 0; j < SCREEN_HEIGHT; j++, tempSrc0 += (tempStride << 1)) {
		uint32_t* tempSrc1 = &tempSrc0[tempStride];
		for(i = 0; i < SCREEN_WIDTH; i++) {
			// Each word holds two pixels.
			uint32_t a = tempSrc0[i];
			uint32_t b = tempSrc1[i];
			uint32_t c = (a & _DISPLAY_SPREAD_MASK) + (((a >> 16) | (a << 16)) & _DISPLAY_SPREAD_MASK);
			c += (b & _DISPLAY_SPREAD_MASK) + (((b >> 16) | (b << 16)) & _DISPLAY_SPREAD_MASK);
			c = (((c + 0x00401002) >> 2) & _DISPLAY_SPREAD_MASK);
			*(outScreen++) = _display_pack(c);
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
		uint32_t i, j, k;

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
		_display_linear_y[0] = 0xFFFFFFFF;
		_display_linear_y[1] = 0xFFFFFFFF;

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
					_display_line_make(tempDest, inDisplay, &tempAxisX, tempPos);
			}
		} else {
			// Each line of the image makes a column of the screen. The columns are written 8 by 8, to spare the cache.
			static uint16_t tempLines[8][SCREEN_HEIGHT];
			for(j = 0; j < tempAxisY.count; j += 8, tempDest += 8) {
				uint32_t tempCount = (tempAxisY.count - j);
				if(tempCount > 8)
					tempCount = 8;
				for(k = 0; k < tempCount; k++, tempPos += tempAxisY.step)
					_display_line_make(tempLines[k], inDisplay, &tempAxisX, tempPos);
				uint16_t* tempPtr = tempDest;
				for(i = 0; i < tempAxisX.count; i++, tempPtr += SCREEN_WIDTH) {
					for(k = 0; k < tempCount; k++)
						tempPtr[k] = tempLines[k][i];
				}
			}
		}
	}

	__dcache_writeback_all();
	_lcd_set_frame();
	return inDisplay->buffer;
}
