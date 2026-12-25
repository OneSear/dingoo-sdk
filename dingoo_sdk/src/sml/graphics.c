#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <dingoo/cache.h>
#include <dingoo/fastmem.h>
#include <sml/graphics.h>
#include <sml/display.h>
#include <sml/fixmath.h>

#define _GFX_CLIP_NONE 0
#define _GFX_CLIP_PART 1
#define _GFX_CLIP_ALL  2

#define MAX(x, y) ((x) > (y) ? (x) : (y))
#define MIN(x, y) ((x) < (y) ? (x) : (y))
#define ABS(x)    ((x) < 0 ? -(x) : (x))



inline uint16_t _abs_s16(int16_t inVal) { return (inVal >= 0 ? inVal : -inVal); }

inline gfx_color gfx_color_rgb(uint8_t inRed, uint8_t inGreen, uint8_t inBlue) {
	#ifdef SML_COLOR_32BIT
	return (inRed << 16) | (inGreen << 8) | (inBlue);
	#else
	return ((inRed & 0xF8) << 8) | ((inGreen & 0xFC) << 3) | ((inBlue & 0xF8) >> 3);
	#endif
}

inline gfx_color gfx_color_rand(uint8_t inRed, uint8_t inGreen, uint8_t inBlue) {
	return gfx_color_rgb((inRed + (rand() % (256 - inRed))), (inGreen + (rand() % (256 - inGreen))), (inBlue + (rand() % (256 - inBlue))));
}



// A word that holds one or two pixels.
typedef uint32_t __attribute__((may_alias)) _gfx_word_t;

// Writes the same color to inCount pixels that follow each other.
static void _gfx_fill(gfx_color* outDest, gfx_color inColor, int32_t inCount) {
	if(inCount <= 0)
		return;

	#ifdef SML_COLOR_32BIT
	uint32_t tempColor = inColor;
	#else
	uint32_t tempColor = (((uint32_t)inColor << 16) | inColor);
	if((uintptr_t)outDest & 2) {
		*(outDest++) = inColor;
		inCount--;
	}
	#endif

	_gfx_word_t* tempDest  = (_gfx_word_t*)outDest;
	int32_t      tempCount = ((inCount * sizeof(gfx_color)) >> 2);
	if(tempCount >= (DCACHE_PREPARE_MIN >> 2)) {
		for(; (uintptr_t)tempDest & (DCACHE_LINE_SIZE - 1); tempCount--)
			*(tempDest++) = tempColor;
		for(; tempCount >= 8; tempCount -= 8, tempDest += 8) {
			__dcache_line_prepare(tempDest);
			tempDest[0] = tempColor;
			tempDest[1] = tempColor;
			tempDest[2] = tempColor;
			tempDest[3] = tempColor;
			tempDest[4] = tempColor;
			tempDest[5] = tempColor;
			tempDest[6] = tempColor;
			tempDest[7] = tempColor;
		}
	}
	for(; tempCount >= 8; tempCount -= 8, tempDest += 8) {
		tempDest[0] = tempColor;
		tempDest[1] = tempColor;
		tempDest[2] = tempColor;
		tempDest[3] = tempColor;
		tempDest[4] = tempColor;
		tempDest[5] = tempColor;
		tempDest[6] = tempColor;
		tempDest[7] = tempColor;
	}
	for(; tempCount > 0; tempCount--)
		*(tempDest++) = tempColor;

	#ifndef SML_COLOR_32BIT
	if(inCount & 1)
		*(gfx_color*)tempDest = inColor;
	#endif
}

// Writes a pixel, unless the one of the texture is transparent.
#ifdef SML_COLOR_32BIT
	#define _gfx_store_unless(inPtr, inValue, inTest, inKey) do { if((inTest) != (inKey)) *(inPtr) = (inValue); } while(0)
#else
	#define _gfx_store_unless __store_16bit_unless
#endif

// Copies inCount pixels that follow each other.
static inline void _gfx_copy(gfx_color* outDest, const gfx_color* inSrc, int32_t inCount) {
	inCount *= (sizeof(gfx_color) >> 1);
	if(inCount < __COPY_16BIT_MAX)
		__copy_16bit(outDest, inSrc, inCount);
	else
		memcpy(outDest, inSrc, (inCount << 1));
}



gfx_texture  gfx_frame_buffer = { NULL, 0, 0 };
gfx_texture* gfx_render_target = &gfx_frame_buffer;
display*     _gfx_display = NULL;

bool gfx_init(display* inDisplay) {
	_gfx_display = inDisplay;
	gfx_frame_buffer.address = inDisplay->buffer;
	gfx_frame_buffer.width   = inDisplay->width;
	gfx_frame_buffer.height  = inDisplay->height;
	return true;
}

void gfx_term() {
	_gfx_display = NULL;
	gfx_frame_buffer.address = NULL;
}



bool gfx_render_target_set(gfx_texture* inTexture) {
	if(inTexture == NULL) {
		gfx_render_target = &gfx_frame_buffer;
		return true;
	}

	if((inTexture->width & 0xF) != 0)
		return false;
	gfx_render_target = inTexture;
	return true;
}

void gfx_render_target_clear(gfx_color inColor) {
	_gfx_fill(gfx_render_target->address, inColor, (gfx_render_target->width * gfx_render_target->height));
}

void gfx_render_target_swap() {
	if(gfx_render_target != &gfx_frame_buffer)
		return;
	void* tempBuffer = display_flip(_gfx_display);
	if(tempBuffer != NULL)
		gfx_frame_buffer.address = tempBuffer;
}


gfx_texture* gfx_tex_allocate(uint32_t width, uint32_t height) {
	gfx_texture* tempTexture = NULL;
	tempTexture = (gfx_texture*)malloc(sizeof(gfx_texture) + (width * height * sizeof(gfx_color)));
	if (tempTexture == NULL) {
		return NULL;
	}
	tempTexture->address = (void*)((uintptr_t)tempTexture + sizeof(gfx_texture));
	tempTexture->width = width;
	tempTexture->height = height;

	return tempTexture;
}

// Reads a TGA file with 16, 24 or 32 bits per pixel, compressed or not.
static gfx_texture* _gfx_tga_read(FILE* inFile) {
	uint8_t tempHeader[18];
	if(fread(tempHeader, 18, 1, inFile) != 1)
		return NULL;

	uint32_t tempWidth     = (tempHeader[12] | (tempHeader[13] << 8));
	uint32_t tempHeight    = (tempHeader[14] | (tempHeader[15] << 8));
	uint32_t tempPixelSize = ((tempHeader[16] + 7) >> 3);
	bool     tempPacked    = (tempHeader[2] == 10);
	if(((tempHeader[2] != 2) && !tempPacked) || (tempPixelSize < 2) || (tempPixelSize > 4))
		return NULL;

	// The identification field and the palette, if there are any, come before the pixels.
	uint32_t tempSkip = tempHeader[0];
	if(tempHeader[1] != 0)
		tempSkip += ((tempHeader[5] | (tempHeader[6] << 8)) * ((tempHeader[7] + 7) >> 3));
	if(tempSkip != 0)
		fseek(inFile, tempSkip, SEEK_CUR);

	gfx_texture* tempTexture = gfx_tex_allocate(tempWidth, tempHeight);
	if(tempTexture == NULL)
		return NULL;

	// The lines are stored from bottom to top, unless this bit is set.
	gfx_color* tempLine   = (gfx_color*)tempTexture->address;
	int32_t    tempStride = tempWidth;
	if((tempHeader[17] & 0x20) == 0) {
		tempLine  += ((tempHeight - 1) * tempWidth);
		tempStride = -tempStride;
	}

	uint8_t   tempPacket[128 * 4]; // A packet holds at most 128 pixels, and may run on to the next line.
	uint32_t  tempLeft = (tempWidth * tempHeight);
	uint32_t  tempX    = 0;
	while(tempLeft != 0) {
		uint32_t tempCount  = 128;
		bool     tempRepeat = false; // The packet is made of a single pixel, to be repeated.
		if(tempPacked) {
			uint8_t tempPacketHeader = 0;
			fread(&tempPacketHeader, 1, 1, inFile);
			tempCount  = ((tempPacketHeader & 0x7F) + 1);
			tempRepeat = ((tempPacketHeader & 0x80) != 0);
		}
		if(tempCount > tempLeft)
			tempCount = tempLeft;
		tempLeft -= tempCount;

		// The pixels missing from a truncated file are black.
		uint32_t tempSize = ((tempRepeat ? 1 : tempCount) * tempPixelSize);
		uint32_t tempRead = fread(tempPacket, 1, tempSize, inFile);
		if(tempRead != tempSize)
			memset(&tempPacket[tempRead], 0, (tempSize - tempRead));

		uint8_t*  tempPtr   = tempPacket;
		gfx_color tempColor = 0;
		for(; tempCount != 0; tempCount--) {
			if(tempPtr != &tempPacket[tempSize]) {
				if(tempPixelSize == 2) {
					uint32_t tempValue = (tempPtr[0] | (tempPtr[1] << 8));
					uint8_t  tempRed   = ((tempValue >> 7) & 0xF8);
					uint8_t  tempGreen = ((tempValue >> 2) & 0xF8);
					uint8_t  tempBlue  = ((tempValue << 3) & 0xF8);
					tempColor = gfx_color_rgb((tempRed | (tempRed >> 5)), (tempGreen | (tempGreen >> 5)), (tempBlue | (tempBlue >> 5)));
				} else {
					tempColor = gfx_color_rgb(tempPtr[2], tempPtr[1], tempPtr[0]);
				}
				tempPtr += tempPixelSize;
			}
			tempLine[tempX++] = tempColor;
			if(tempX == tempWidth) {
				tempX     = 0;
				tempLine += tempStride;
			}
		}
	}

	return tempTexture;
}

gfx_texture* _gfx_tex_load_tga(FILE* tempFile) {
	if(tempFile == NULL)
		return NULL;

	gfx_texture* tempTexture = _gfx_tga_read(tempFile);
	fclose(tempFile);
	return tempTexture;
}

gfx_texture* gfx_tex_load_tga(const char* inPath) {
	if(inPath == NULL)
		return NULL;

	FILE* tempFile = fopen(inPath, "rb");
	return _gfx_tex_load_tga(tempFile);
}

gfx_texture* gfx_tex_load_tga_from_buffer(uint8_t* buffer, size_t size) {
	if(buffer == NULL)
		return NULL;

	FILE* tempFile = fmemopen(buffer, size, "rb");
	return _gfx_tex_load_tga(tempFile);
}

bool gfx_tex_save_tga(const char* inPath, gfx_texture* inTexture) {
	if((inPath == NULL) || (inTexture == NULL) || (inTexture->address == NULL))
		return false;

	// The whole image is written at once if there is enough memory, otherwise one line at a time.
	uint32_t tempLines    = inTexture->height;
	uint32_t tempLineSize = (inTexture->width * 3);
	uint8_t* tempBuffer   = (uint8_t*)malloc(tempLines * tempLineSize);
	if(tempBuffer == NULL) {
		tempLines  = 1;
		tempBuffer = (uint8_t*)malloc(tempLineSize);
		if(tempBuffer == NULL)
			return false;
	}

	FILE* tempFile = fopen(inPath, "wb");
	if(tempFile == NULL) {
		free(tempBuffer);
		return false;
	}

	uint8_t tempHeader[18] = { 0 };
	tempHeader[2]  = 2; // True color, not compressed.
	tempHeader[12] = inTexture->width;
	tempHeader[13] = (inTexture->width >> 8);
	tempHeader[14] = inTexture->height;
	tempHeader[15] = (inTexture->height >> 8);
	tempHeader[16] = 24;
	tempHeader[17] = 0x20; // From top to bottom.
	fwrite(tempHeader, 18, 1, tempFile);

	uint32_t   i, j;
	gfx_color* tempTexPtr = inTexture->address;
	for(j = 0; j < inTexture->height; j += tempLines) {
		uint8_t* tempPtr = tempBuffer;
		for(i = (tempLines * inTexture->width); i != 0; i--, tempTexPtr++, tempPtr += 3) {
			#ifdef SML_COLOR_32BIT
			tempPtr[0]  = (*tempTexPtr);
			tempPtr[1]  = (*tempTexPtr >> 8);
			tempPtr[2]  = (*tempTexPtr >> 16);
			#else
			tempPtr[0]  = ((*tempTexPtr << 3) & 0xF8);
			tempPtr[0] |= (tempPtr[0] >> 5);
			tempPtr[1]  = ((*tempTexPtr >> 3) & 0xFC);
			tempPtr[1] |= (tempPtr[1] >> 6);
			tempPtr[2]  = ((*tempTexPtr >> 8) & 0xF8);
			tempPtr[2] |= (tempPtr[2] >> 5);
			#endif
		}
		fwrite(tempBuffer, tempLineSize, tempLines, tempFile);
	}

	fclose(tempFile);
	free(tempBuffer);

	return true;
}

void gfx_tex_delete(gfx_texture* inTexture) {
	if (inTexture == NULL)
		return;

	free(inTexture);
}



inline void gfx_point_draw(int16_t inX, int16_t inY, gfx_color inColor) {
	if((inX < 0) || (inX >= gfx_render_target->width) || (inY < 0) || (inY >= gfx_render_target->height))
		return;
	gfx_color* tempPtr = (gfx_color*)(gfx_render_target->address);
	tempPtr[(inY * gfx_render_target->width) + inX] = inColor;
}



void _gfx_line_draw_h(int32_t inX0, int32_t inX1, int32_t inY, gfx_color inColor) {
	if((inY < 0) || (inY >= gfx_render_target->height))
		return;

	int32_t tempStart = MAX(MIN(inX0, inX1), 0);
	int32_t tempEnd   = MIN(MAX(inX0, inX1), gfx_render_target->width);

	gfx_color* tempLine = &((gfx_color*)gfx_render_target->address)[inY * gfx_render_target->width];
	_gfx_fill(&tempLine[tempStart], inColor, (tempEnd - tempStart));
}

void _gfx_line_draw_v(int32_t inX, int32_t inY0, int32_t inY1, gfx_color inColor) {
	if((inX < 0) || (inX >= gfx_render_target->width))
		return;

	int32_t tempY   = MAX(MIN(inY0, inY1), 0);
	int32_t tempEnd = MIN(MAX(inY0, inY1), gfx_render_target->height);

	gfx_color* tempPtr = &((gfx_color*)gfx_render_target->address)[(tempY * gfx_render_target->width) + inX];
	for(; tempY < tempEnd; tempY++, tempPtr += gfx_render_target->width)
		*tempPtr = inColor;
}

void _gfx_line_draw(int16_t inX0, int16_t inY0, int16_t inX1, int16_t inY1, gfx_color inColor) {
	gfx_color* tempBuffer = (gfx_color*)gfx_render_target->address;
	int32_t tempDrawX, tempDrawY;
	if(ABS(inY1 - inY0) >= ABS(inX1 - inX0)) {
		int32_t tempX[2] = { inX0, inX1 };
		if(inY0 > inY1) {
			tempX[0] = inX1;
			tempX[1] = inX0;
			inY0 = inY0 ^ inY1;
			inY1 = inY0 ^ inY1;
			inY0 = inY0 ^ inY1;
		} else if(inY0 == inY1)
			return;
		tempX[0] <<= 16;
		tempX[1] <<= 16;
		tempX[0] += 0x00008000;
		tempX[1] += 0x00008000;
		int32_t tempDx = (tempX[1] - tempX[0]) / (inY1 - inY0);
		tempDrawY = inY0;
		tempDrawX = tempX[0];
		tempBuffer = &tempBuffer[tempDrawY * gfx_render_target->width];
		for(; tempDrawY < inY1; tempDrawY++, tempBuffer = &tempBuffer[gfx_render_target->width], tempDrawX += tempDx)
			tempBuffer[tempDrawX >> 16] = inColor;
	} else {
		int32_t tempY[2] = { inY0, inY1 };
		if(inX0 > inX1) {
			inX0 = inX0 ^ inX1;
			inX1 = inX0 ^ inX1;
			inX0 = inX0 ^ inX1;
			tempY[0] = inY1;
			tempY[1] = inY0;
		} else if(inX0 == inX1)
			return;
		tempY[0] <<= 16;
		tempY[1] <<= 16;
		tempY[0] += 0x00008000;
		tempY[1] += 0x00008000;
		int32_t tempDy = (tempY[1] - tempY[0]) / (inX1 - inX0);
		tempDrawX = inX0;
		tempDrawY = tempY[0];
		for(; tempDrawX < inX1; tempDrawX++, tempDrawY += tempDy)
			tempBuffer[((tempDrawY >> 16) * gfx_render_target->width) + tempDrawX] = inColor;
	}
}

void _gfx_line_draw_clipped(int16_t inX0, int16_t inY0, int16_t inX1, int16_t inY1, gfx_color inColor) {
	gfx_color* tempBuffer = (gfx_color*)gfx_render_target->address;
	int32_t tempDrawX, tempDrawY;
	if(ABS(inY1 - inY0) >= ABS(inX1 - inX0)) {
		int32_t tempX[2] = { inX0, inX1 };
		if(inY0 > inY1) {
			tempX[0] = inX1;
			tempX[1] = inX0;
			inY0 = inY0 ^ inY1;
			inY1 = inY0 ^ inY1;
			inY0 = inY0 ^ inY1;
		} else if(inY0 == inY1)
			return;
		tempX[0] <<= 16;
		tempX[1] <<= 16;
		tempX[0] += 0x00008000;
		tempX[1] += 0x00008000;
		int32_t tempDx = (tempX[1] - tempX[0]) / (inY1 - inY0);
		tempDrawY = inY0;
		tempDrawX = tempX[0];
		if(tempDrawY < 0) {
			tempDrawX -= (tempDrawY * tempDx);
			tempDrawY = 0;
		}
		if(inY1 > gfx_render_target->height)
			inY1 = gfx_render_target->height;
		tempBuffer = &tempBuffer[tempDrawY * gfx_render_target->width];
		if(tempDx >= 0) {
			for(; (tempDrawY < inY1) && (tempDrawX < 0); tempDrawY++, tempBuffer = &tempBuffer[gfx_render_target->width], tempDrawX += tempDx);
			for(; (tempDrawY < inY1) && (tempDrawX < (gfx_render_target->width << 16)); tempDrawY++, tempBuffer = &tempBuffer[gfx_render_target->width], tempDrawX += tempDx)
				tempBuffer[tempDrawX >> 16] = inColor;
		} else {
			for(; (tempDrawY < inY1) && (tempDrawX >= (gfx_render_target->width << 16)); tempDrawY++, tempBuffer = &tempBuffer[gfx_render_target->width], tempDrawX += tempDx);
			for(; (tempDrawY < inY1) && (tempDrawX >= 0); tempDrawY++, tempBuffer = &tempBuffer[gfx_render_target->width], tempDrawX += tempDx)
				tempBuffer[tempDrawX >> 16] = inColor;
		}
	} else {
		int32_t tempY[2] = { inY0, inY1 };
		if(inX0 > inX1) {
			inX0 = inX0 ^ inX1;
			inX1 = inX0 ^ inX1;
			inX0 = inX0 ^ inX1;
			tempY[0] = inY1;
			tempY[1] = inY0;
		} else if(inX0 == inX1)
			return;
		tempY[0] <<= 16;
		tempY[1] <<= 16;
		tempY[0] += 0x00008000;
		tempY[1] += 0x00008000;
		int32_t tempDy = (tempY[1] - tempY[0]) / (inX1 - inX0);
		tempDrawX = inX0;
		tempDrawY = tempY[0];
		if(tempDrawX < 0) {
			tempDrawY -= (tempDrawX * tempDy);
			tempDrawX = 0;
		}
		if(inX1 > gfx_render_target->width)
			inX1 = gfx_render_target->width;
		if(tempDy >= 0) {
			for(; (tempDrawX < inX1) && (tempDrawY < 0); tempDrawX++, tempDrawY += tempDy);
			for(; (tempDrawX < inX1) && (tempDrawY < (gfx_render_target->height << 16)); tempDrawX++, tempDrawY += tempDy)
				tempBuffer[((tempDrawY >> 16) * gfx_render_target->width) + tempDrawX] = inColor;
		} else {
			for(; (tempDrawX < inX1) && (tempDrawY >= (gfx_render_target->height << 16)); tempDrawX++, tempDrawY += tempDy);
			for(; (tempDrawX < inX1) && (tempDrawY >= 0); tempDrawX++, tempDrawY += tempDy)
				tempBuffer[((tempDrawY >> 16) * gfx_render_target->width) + tempDrawX] = inColor;
		}
	}
}

uint8_t _gfx_line_clip(int16_t inX0, int16_t inY0, int16_t inX1, int16_t inY1) {
	if((inX0 < 0) && (inX1 < 0))
		return _GFX_CLIP_ALL;
	if((inX0 >= gfx_render_target->width) && (inX1 >= gfx_render_target->width))
		return _GFX_CLIP_ALL;
	if((inY0 < 0) && (inY1 < 0))
		return _GFX_CLIP_ALL;
	if((inY0 >= gfx_render_target->height) && (inY1 >= gfx_render_target->height))
		return _GFX_CLIP_ALL;

	if((inX0 < 0) || (inX1 < 0))
		return _GFX_CLIP_PART;
	if((inX0 >= gfx_render_target->width) || (inX1 >= gfx_render_target->width))
		return _GFX_CLIP_PART;
	if((inY0 < 0) || (inY1 < 0))
		return _GFX_CLIP_PART;
	if((inY0 >= gfx_render_target->height) || (inY1 >= gfx_render_target->height))
		return _GFX_CLIP_PART;

	return _GFX_CLIP_NONE;
}

void gfx_line_draw(int16_t inX0, int16_t inY0, int16_t inX1, int16_t inY1, gfx_color inColor) {
	if(inY0 == inY1) {
		_gfx_line_draw_h(inX0, inX1, inY0, inColor);
		return;
	}
	if(inX0 == inX1) {
		_gfx_line_draw_v(inX0, inY0, inY1, inColor);
		return;
	}
	switch(_gfx_line_clip(inX0, inY0, inX1, inY1)) {
		case _GFX_CLIP_NONE:
			_gfx_line_draw(inX0, inY0, inX1, inY1, inColor);
			break;
		case _GFX_CLIP_PART:
			_gfx_line_draw_clipped(inX0, inY0, inX1, inY1, inColor);
			break;
		case _GFX_CLIP_ALL:
			break;
	}
}



// A negative size goes to the left or to the top of inX, inY.
void gfx_rect_draw(int16_t inX, int16_t inY, int16_t inWidth, int16_t inHeight, gfx_color inColor) {
	if((inWidth == 0) || (inHeight == 0))
		return;

	int32_t tempX0 = MIN(inX, (inX + inWidth));
	int32_t tempX1 = MAX(inX, (inX + inWidth));
	int32_t tempY0 = MIN(inY, (inY + inHeight));
	int32_t tempY1 = MAX(inY, (inY + inHeight));

	_gfx_line_draw_h(tempX0, tempX1, tempY0, inColor);
	_gfx_line_draw_h(tempX0, tempX1, (tempY1 - 1), inColor);
	_gfx_line_draw_v(tempX0, tempY0, tempY1, inColor);
	_gfx_line_draw_v((tempX1 - 1), tempY0, tempY1, inColor);
}

void gfx_rect_fill_draw(int16_t inX, int16_t inY, int16_t inWidth, int16_t inHeight, gfx_color inColor) {
	int32_t tempX   = MAX(MIN(inX, (inX + inWidth)), 0);
	int32_t tempY   = MAX(MIN(inY, (inY + inHeight)), 0);
	int32_t tempEnd = MIN(MAX(inY, (inY + inHeight)), gfx_render_target->height);
	int32_t tempWidth = (MIN(MAX(inX, (inX + inWidth)), gfx_render_target->width) - tempX);

	gfx_color* tempLine = &((gfx_color*)gfx_render_target->address)[(tempY * gfx_render_target->width) + tempX];
	for(; tempY < tempEnd; tempY++, tempLine += gfx_render_target->width)
		_gfx_fill(tempLine, inColor, tempWidth);
}



void gfx_tri_draw(int16_t inX0, int16_t inY0, int16_t inX1, int16_t inY1, int16_t inX2, int16_t inY2, gfx_color inColor) {
	gfx_line_draw(inX0, inY0, inX1, inY1, inColor);
	gfx_line_draw(inX1, inY1, inX2, inY2, inColor);
	gfx_line_draw(inX2, inY2, inX0, inY0, inColor);
}

// Fills the lines from inY to inEndY, between two sides given as 16.16 fixed point.
static void _gfx_tri_fill_lines(int32_t inY, int32_t inEndY, int32_t inX0, int32_t inDx0, int32_t inX1, int32_t inDx1, gfx_color inColor) {
	if(inY < 0) {
		inX0 -= (inY * inDx0);
		inX1 -= (inY * inDx1);
		inY = 0;
	}
	if(inEndY > gfx_render_target->height)
		inEndY = gfx_render_target->height;

	gfx_color* tempLine = &((gfx_color*)gfx_render_target->address)[inY * gfx_render_target->width];
	for(; inY < inEndY; inY++, tempLine += gfx_render_target->width, inX0 += inDx0, inX1 += inDx1) {
		int32_t tempStart = MAX((inX0 >> 16), 0);
		int32_t tempEnd   = MIN((inX1 >> 16), gfx_render_target->width);
		_gfx_fill(&tempLine[tempStart], inColor, (tempEnd - tempStart));
	}
}

static inline void _gfx_swap(int32_t* inA, int32_t* inB) {
	int32_t tempA = *inA;
	*inA = *inB;
	*inB = tempA;
}

void gfx_tri_fill_draw(int16_t inX0, int16_t inY0, int16_t inX1, int16_t inY1, int16_t inX2, int16_t inY2, gfx_color inColor) {
	if((inX0 < 0) && (inX1 < 0) && (inX2 < 0))
		return;
	if((inX0 >= gfx_render_target->width) && (inX1 >= gfx_render_target->width) && (inX2 >= gfx_render_target->width))
		return;

	// Sort the corners from top to bottom.
	int32_t tempX[3] = { inX0, inX1, inX2 };
	int32_t tempY[3] = { inY0, inY1, inY2 };
	if(tempY[0] > tempY[1]) {
		_gfx_swap(&tempX[0], &tempX[1]);
		_gfx_swap(&tempY[0], &tempY[1]);
	}
	if(tempY[0] > tempY[2]) {
		_gfx_swap(&tempX[0], &tempX[2]);
		_gfx_swap(&tempY[0], &tempY[2]);
	}
	if(tempY[1] > tempY[2]) {
		_gfx_swap(&tempX[1], &tempX[2]);
		_gfx_swap(&tempY[1], &tempY[2]);
	}

	// The longest side goes from top to bottom. Is the corner in the middle on its right?
	int32_t tempHeight0 = (tempY[1] - tempY[0]);
	int32_t tempHeight1 = (tempY[2] - tempY[1]);
	int32_t tempHeight  = (tempY[2] - tempY[0]);
	bool    tempRight   = (((int64_t)(tempX[1] - tempX[0]) * tempHeight) > ((int64_t)(tempX[2] - tempX[0]) * tempHeight0));

	int32_t tempDx0 = (tempHeight0 > 0 ? (((tempX[1] - tempX[0]) << 16) / tempHeight0) : 0);
	int32_t tempDx1 = (tempHeight1 > 0 ? (((tempX[2] - tempX[1]) << 16) / tempHeight1) : 0);
	int32_t tempDx  = (tempHeight > 0 ? (((tempX[2] - tempX[0]) << 16) / tempHeight) : 0);

	int32_t tempTop    = ((tempX[0] << 16) + 0x00008000);
	int32_t tempMiddle = ((tempX[1] << 16) + 0x00008000);
	int32_t tempLong   = (tempTop + (tempHeight0 * tempDx));
	if(tempRight) {
		_gfx_tri_fill_lines(tempY[0], tempY[1], tempTop, tempDx, tempTop, tempDx0, inColor);
		_gfx_tri_fill_lines(tempY[1], tempY[2], tempLong, tempDx, tempMiddle, tempDx1, inColor);
	} else {
		_gfx_tri_fill_lines(tempY[0], tempY[1], tempTop, tempDx0, tempTop, tempDx, inColor);
		_gfx_tri_fill_lines(tempY[1], tempY[2], tempMiddle, tempDx1, tempLong, tempDx, inColor);
	}
}



void gfx_tex_draw(int16_t inX, int16_t inY, gfx_texture* inTexture) {
	if(inTexture == NULL)
		return;

	// Part of the texture that is on the screen.
	int32_t tempLeft   = (inX < 0 ? -inX : 0);
	int32_t tempTop    = (inY < 0 ? -inY : 0);
	int32_t tempWidth  = (MIN(inTexture->width, (gfx_render_target->width - inX)) - tempLeft);
	int32_t tempHeight = (MIN(inTexture->height, (gfx_render_target->height - inY)) - tempTop);
	if((tempWidth <= 0) || (tempHeight <= 0))
		return;

	gfx_color* tempDest = &((gfx_color*)gfx_render_target->address)[((inY + tempTop) * gfx_render_target->width) + (inX + tempLeft)];
	gfx_color* tempSrc  = &((gfx_color*)inTexture->address)[(tempTop * inTexture->width) + tempLeft];

	// The lines follow each other in memory when both widths are the same.
	if((tempWidth == inTexture->width) && (tempWidth == gfx_render_target->width)) {
		tempWidth *= tempHeight;
		tempHeight = 1;
	}

	int32_t tempDestStride = gfx_render_target->width;
	int32_t tempSrcStride  = inTexture->width;
	for(; tempHeight != 0; tempHeight--, tempDest += tempDestStride, tempSrc += tempSrcStride)
		_gfx_copy(tempDest, tempSrc, tempWidth);
}



gfx_font* gfx_font_load(const char* inPath, gfx_color inKey) {
	gfx_texture* tempTexture = gfx_tex_load_tga(inPath);
	if(tempTexture == NULL)
		return NULL;

	gfx_font* tempFont = (gfx_font*)malloc(sizeof(gfx_font));
	if(tempFont == NULL) {
		free(tempTexture);
		return NULL;
	}

	tempFont->texture  = tempTexture;
	tempFont->colorKey = inKey;
	tempFont->colorize = false;

	return tempFont;
}

gfx_font* gfx_font_load_from_buffer(uint8_t* buffer, size_t size, gfx_color inKey) {
	gfx_texture* tempTexture = gfx_tex_load_tga_from_buffer(buffer, size);
	if(tempTexture == NULL)
		return NULL;

	gfx_font* tempFont = (gfx_font*)malloc(sizeof(gfx_font));
	if(tempFont == NULL) {
		free(tempTexture);
		return NULL;
	}

	tempFont->texture  = tempTexture;
	tempFont->colorKey = inKey;
	tempFont->colorize = false;

	return tempFont;
}

void gfx_font_delete(gfx_font* inFont) {
	if(inFont == NULL)
		return;

	if(inFont->texture != NULL)
		free(inFont->texture);

	free(inFont);
}



void gfx_font_color_set(gfx_font* inFont, gfx_color inColor) {
	inFont->colorize = true;
	inFont->fontColor = inColor;
}

void gfx_font_color_clear(gfx_font* inFont) {
	inFont->colorize = false;
}



uint16_t gfx_font_width(gfx_font* inFont, char* inString) {
	if((inFont == NULL) || (inString == NULL) || (inFont->texture == NULL))
		return 0;
	uintptr_t i, tempCur, tempMax;

	for(i = 0, tempCur = 0, tempMax = 0; inString[i] != '\0'; i++) {
		if(inString[i] == '\t')
			tempCur += 4;
		else if((inString[i] == '\r') || (inString[i] == '\n'))
			tempCur = 0;
		else
			tempCur++;
		if(tempCur > tempMax) tempMax = tempCur;
	}
	tempMax *= (inFont->texture->width >> 4);
	return tempMax;
}

uint16_t gfx_font_height(gfx_font* inFont) {
	if(inFont == NULL  || inFont->texture == NULL)
		return 0;
	return (inFont->texture->height >> 4);
}

void gfx_font_print_char(int16_t inX, int16_t inY, gfx_font* inFont, char inChar) {
	char tempStr[2] = { inChar, '\0' };
	gfx_font_print(inX, inY, inFont, tempStr);
}

void gfx_font_print(int16_t inX, int16_t inY, gfx_font* inFont, char* inString) {
	if((inFont == NULL) || (inString == NULL) || (inFont->texture == NULL))
		return;

	int32_t  tempStride = inFont->texture->width;
	int32_t  tempWidth  = (inFont->texture->width >> 4);
	int32_t  tempHeight = (inFont->texture->height >> 4);
	int32_t  tempX      = inX;
	int32_t  tempY      = inY;
	uint8_t* tempChar;

	for(tempChar = (uint8_t*)inString; *tempChar != '\0'; tempChar++) {
		if(*tempChar == ' ') {
			tempX += tempWidth;
			continue;
		}
		if(*tempChar == '\t') {
			tempX += (tempWidth << 2);
			continue;
		}
		if(*tempChar == '\r') {
			tempX = inX;
			continue;
		}
		if(*tempChar == '\n') {
			tempX = inX;
			tempY += tempHeight;
			continue;
		}

		// Part of the character that is on the screen.
		int32_t tempLeft  = MAX(-tempX, 0);
		int32_t tempTop   = MAX(-tempY, 0);
		int32_t tempCols  = (MIN(tempWidth, (gfx_render_target->width - tempX)) - tempLeft);
		int32_t tempLines = (MIN(tempHeight, (gfx_render_target->height - tempY)) - tempTop);
		if((tempCols > 0) && (tempLines > 0)) {
			gfx_color* tempDest = &((gfx_color*)gfx_render_target->address)[((tempY + tempTop) * gfx_render_target->width) + (tempX + tempLeft)];
			gfx_color* tempSrc  = &((gfx_color*)inFont->texture->address)[((((*tempChar >> 4) * tempHeight) + tempTop) * tempStride) + ((*tempChar & 0x0F) * tempWidth) + tempLeft];
			uint32_t   tempKey  = inFont->colorKey;
			// The inverse of the texture is mixed with the color, if there is one.
			uint32_t   tempInvert = (inFont->colorize ? 0xFFFFFFFF : 0x00000000);
			uint32_t   tempColor  = (inFont->colorize ? inFont->fontColor : 0);
			int32_t    tempDestSkip = (gfx_render_target->width - tempCols);
			int32_t    tempSrcSkip  = (tempStride - tempCols);
			for(; tempLines != 0; tempLines--, tempDest += tempDestSkip, tempSrc += tempSrcSkip) {
				int32_t i;
				for(i = tempCols; i >= 4; i -= 4, tempSrc += 4, tempDest += 4) {
					uint32_t a = tempSrc[0];
					uint32_t b = tempSrc[1];
					uint32_t c = tempSrc[2];
					uint32_t d = tempSrc[3];
					_gfx_store_unless(&tempDest[0], ((a ^ tempInvert) | tempColor), a, tempKey);
					_gfx_store_unless(&tempDest[1], ((b ^ tempInvert) | tempColor), b, tempKey);
					_gfx_store_unless(&tempDest[2], ((c ^ tempInvert) | tempColor), c, tempKey);
					_gfx_store_unless(&tempDest[3], ((d ^ tempInvert) | tempColor), d, tempKey);
				}
				for(; i != 0; i--, tempSrc++, tempDest++) {
					uint32_t a = *tempSrc;
					_gfx_store_unless(tempDest, ((a ^ tempInvert) | tempColor), a, tempKey);
				}
			}
		}
		tempX += tempWidth;
	}
}

void gfx_font_print_center(int16_t inY, gfx_font* inFont, char* inString) {
	gfx_font_print_center_ex(inY, gfx_render_target->width, 0, inFont, inString);
}

void gfx_font_print_center_ex(int16_t inY, int16_t areaWidth, int16_t offsetX, gfx_font* inFont, char* inString) {
	int16_t tempX = ((areaWidth - gfx_font_width(inFont, inString)) >> 1) + offsetX;
	gfx_font_print(tempX, inY, inFont, inString);
}

void gfx_font_print_fromright(int16_t inX, int16_t inY, gfx_font* inFont, char* inString) {
	int16_t tempX = inX - gfx_font_width(inFont, inString);
	gfx_font_print(tempX, inY, inFont, inString);
}
