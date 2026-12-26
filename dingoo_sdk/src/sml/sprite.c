#include <sml/sprite.h>
#include <sml/graphics.h>
#include <dingoo/cache.h>
#include <dingoo/fastmem.h>
#include <dingoo/fastblit.h>

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define _min(x, y) ((x) < (y) ? (x) : (y))



sprite* sprite_create(uint16_t inWidth, uint16_t inHeight) {
	sprite* tempSprite = (sprite*)malloc(sizeof(sprite));
	if(tempSprite == NULL)
		return NULL;

	tempSprite->width       = inWidth;
	tempSprite->height      = inHeight;
	tempSprite->frame_count = 0;
	tempSprite->frame_data  = NULL;

	return tempSprite;
}

void sprite_delete(sprite* inSprite) {
	if(inSprite == NULL)
		return;

	if(inSprite->frame_data != NULL) {
		uintptr_t i;
		for(i = 0; i < inSprite->frame_count; i++)
			free(inSprite->frame_data[i]);
	}

	free(inSprite);
}



sprite* sprite_frame_add(sprite* inSprite, uint16_t* inData) {
	if((inSprite == NULL) || (inData == NULL))
		return false;
	sprite* tempSprite = (sprite*)realloc(inSprite, (sizeof(sprite) + ((inSprite->frame_count + 1) * sizeof(uint16_t*))));
	if(tempSprite == NULL)
		return NULL;
	tempSprite->frame_data = (uint16_t**)((uintptr_t)tempSprite + sizeof(sprite));
	tempSprite->frame_data[tempSprite->frame_count] = inData;
	tempSprite->frame_count += 1;
	return tempSprite;
}

uint16_t _rle_chunk(uint16_t* inBitmap, gfx_color inKey, uint32_t tempMax) {
	uint16_t i = 0;
	if(*inBitmap == inKey) {
		for(i = 1; (i < tempMax) && (inBitmap[i] == inKey); i++);
		return i;
	}
	for(i = 1; (i < tempMax) && (inBitmap[i] != inKey); i++);
	return (0x8000 | i);
}

sprite* sprite_frame_add_bitmap(sprite* inSprite, uint16_t* inBitmap, gfx_color inKey) {
	if((inSprite == NULL) || (inBitmap == NULL))
		return NULL;

	uint16_t* tempFrame = (uint16_t*)malloc(inSprite->width * inSprite->height * 4);
	if(tempFrame == NULL)
		return NULL;

	uint16_t* tempFramePtr  = tempFrame;
	uint16_t* tempBitmapPtr = inBitmap;
	uint16_t* tempBitmapEnd = &inBitmap[inSprite->width * inSprite->height];
	uint32_t  tempChunk;
	while(tempBitmapPtr < tempBitmapEnd) {
		tempChunk = _rle_chunk(tempBitmapPtr, inKey, _min(32767, (((uintptr_t)tempBitmapEnd - (uintptr_t)tempBitmapPtr) >> 1)));
		*(tempFramePtr++) = tempChunk;
		if((tempChunk & 0x8000) != 0) {
			memcpy(tempFramePtr, tempBitmapPtr, ((tempChunk & 0x7FFF) << 1));
			tempFramePtr += (tempChunk & 0x7FFF);
		}
		tempBitmapPtr += (tempChunk & 0x7FFF);
	}

	uintptr_t tempFrameLen = ((uintptr_t)tempFramePtr - (uintptr_t)tempFrame);
	uint16_t* tempFrameAlloc = (uint16_t*)realloc(tempFrame, tempFrameLen);
	if(tempFrameAlloc != NULL)
		tempFrame = tempFrameAlloc;

	sprite* tempOut = sprite_frame_add(inSprite, tempFrame);
	if(tempOut == NULL)
		free(tempFrame);
	return tempOut;
}



uintptr_t sprite_frame_len(sprite* inSprite, uint16_t inFrame) {
	if(inSprite == NULL)
		return 0;
	if(inFrame >= inSprite->frame_count)
		return 0;

	uint16_t* tempPtr = inSprite->frame_data[inFrame];
	uintptr_t tempLen, tempSize, tempChunkSize;
	uintptr_t tempSizeMax = (inSprite->width * inSprite->height);
	for(tempSize = 0, tempLen = 0; tempSize < tempSizeMax; tempLen++) {
		tempChunkSize = (tempPtr[tempLen] & 0x7FFF);
		tempSize += tempChunkSize;
		if((tempPtr[tempLen] & 0x8000) != 0)
			tempLen += tempChunkSize;
	}
	return tempLen;
}



sprite* _sprite_load(FILE* tempFile) {
	if(tempFile == NULL)
		return NULL;

	char tempMagic[8];
	fread(tempMagic, 1, 8, tempFile);
	if(strcmp(tempMagic, "dsprite") != 0) {
		fclose(tempFile);
		return NULL;
	}

	uint16_t tempWidth, tempHeight, tempFrames;
	fread(&tempWidth, 2, 1, tempFile);
	fread(&tempHeight, 2, 1, tempFile);
	fread(&tempFrames, 2, 1, tempFile);

	fseek(tempFile, 2, SEEK_CUR);

	sprite* tempSprite = sprite_create(tempWidth, tempHeight);
	if(tempSprite == NULL) {
		fclose(tempFile);
		return NULL;
	}

	uintptr_t i;
	uint32_t  tempFrameLen;
	uint16_t* tempFrame;
	sprite* tempSpriteAdd;
	for(i = 0; i < tempFrames; i++) {
		fread(&tempFrameLen, 4, 1, tempFile);
		tempFrame = (uint16_t*)malloc(tempFrameLen << 1);
		if(tempFrame == NULL) {
			sprite_delete(tempSprite);
			fclose(tempFile);
			return NULL;
		}
		if(fread(tempFrame, 2, tempFrameLen, tempFile) != tempFrameLen) {
			free(tempFrame);
			sprite_delete(tempSprite);
			fclose(tempFile);
			return NULL;
		}
		tempSpriteAdd = sprite_frame_add(tempSprite, tempFrame);
		if(tempSpriteAdd == NULL) {
			free(tempFrame);
			sprite_delete(tempSprite);
			fclose(tempFile);
			return NULL;
		}
		tempSprite = tempSpriteAdd;
	}

	fclose(tempFile);

	return tempSprite;
}

sprite* sprite_load(const char* inPath) {
	if(inPath == NULL)
		return NULL;

	FILE* tempFile = fopen(inPath, "rb");
	return _sprite_load(tempFile);
}

sprite* sprite_load_from_buffer(uint8_t* buffer, size_t size) {
	if(buffer == NULL)
		return NULL;

	FILE* tempFile = fmemopen(buffer, size, "rb");
	return _sprite_load(tempFile);
}

bool sprite_save(sprite* inSprite, const char* inPath) {
	if((inSprite == NULL) || (inPath == NULL))
		return false;

	FILE* tempFile = fopen(inPath, "wb");
	if(tempFile == NULL)
		return false;

	char tempMagic[8] = { 'd', 's', 'p', 'r', 'i', 't', 'e', '\0' };
	uint16_t tempPad = 0;
	bool tempDone = (fwrite(tempMagic, 1, 8, tempFile) == 8);
	tempDone &= (fwrite(&(inSprite->width), 2, 1, tempFile) == 1);
	tempDone &= (fwrite(&(inSprite->height), 2, 1, tempFile) == 1);
	tempDone &= (fwrite(&(inSprite->frame_count), 2, 1, tempFile) == 1);
	tempDone &= (fwrite(&tempPad, 2, 1, tempFile) == 1);

	uintptr_t i;
	uint32_t tempFrameLen;
	for(i = 0; tempDone && (i < inSprite->frame_count); i++) {
		tempFrameLen = sprite_frame_len(inSprite, i);
		tempDone &= (fwrite(&tempFrameLen, 4, 1, tempFile) == 1);
		tempDone &= (fwrite(inSprite->frame_data[i], 2, tempFrameLen, tempFile) == tempFrameLen);
	}

	tempDone &= (fclose(tempFile) == 0);
	return tempDone;
}

sprite* sprite_load_from_tga(const char* inPath, gfx_color inKey) {
	gfx_texture* tempTexture = gfx_tex_load_tga(inPath);

	if (tempTexture == NULL)
		return NULL;

	sprite* tempSprite = sprite_create(tempTexture->width, tempTexture->height);

	if (tempSprite == NULL) {
		free(tempTexture);
		return NULL;
	}

	sprite* tempOut = sprite_frame_add_bitmap(tempSprite, tempTexture->address, inKey);
	if (tempOut == NULL)
		sprite_delete(tempSprite);

	free(tempTexture);
	return tempOut;
}

sprite* sprite_load_from_tga_buffer(uint8_t* tgaFileData, size_t bufferSize, gfx_color inKey) {
	gfx_texture* tempTexture = gfx_tex_load_tga_from_buffer(tgaFileData, bufferSize);

	if (tempTexture == NULL)
		return NULL;

	sprite* tempSprite = sprite_create(tempTexture->width, tempTexture->height);

	if (tempSprite == NULL) {
		free(tempTexture);
		return NULL;
	}

	sprite* tempOut = sprite_frame_add_bitmap(tempSprite, tempTexture->address, inKey);
	if (tempOut == NULL)
		sprite_delete(tempSprite);

	free(tempTexture);
	return tempOut;
}



// Draws opaque pixels that follow each other.
static inline void _sprite_copy(gfx_color* outDest, const uint16_t* inSrc, int32_t inCount) {
	#ifdef SML_COLOR_32BIT
	for(; inCount >= 4; inCount -= 4, outDest += 4, inSrc += 4) {
		uint32_t a = inSrc[0];
		uint32_t b = inSrc[1];
		uint32_t c = inSrc[2];
		uint32_t d = inSrc[3];
		outDest[0] = a;
		outDest[1] = b;
		outDest[2] = c;
		outDest[3] = d;
	}
	for(; inCount > 0; inCount--)
		*(outDest++) = *(inSrc++);
	#else
	if(inCount < __COPY_16BIT_MAX)
		__copy_16bit(outDest, inSrc, inCount);
	else
		memcpy(outDest, inSrc, (inCount << 1));
	#endif
}

// Same, in the opposite order.
static inline void _sprite_copy_reverse(gfx_color* outDest, const uint16_t* inSrc, int32_t inCount) {
	#ifdef SML_COLOR_32BIT
	for(outDest += inCount; inCount > 0; inCount--)
		*(--outDest) = *(inSrc++);
	#else
	__copy_16bit_reverse(outDest, inSrc, inCount);
	#endif
}

// Same as one or the other, while the end of these pixels and those of the screen that are inNext further are read from memory.
static inline void _sprite_copy_ahead(gfx_color* outDest, const uint16_t* inSrc, int32_t inCount, int32_t inNext, bool inReverse) {
	__dcache_line_fetch(&inSrc[inCount - 1]);
	__dcache_line_fetch(&outDest[inNext]);
	if(inReverse)
		_sprite_copy_reverse(outDest, inSrc, inCount);
	else
		_sprite_copy(outDest, inSrc, inCount);
	__dcache_line_fetch(&outDest[inNext + inCount - 1]);
}

// Draws a sprite that is wholly on the screen, from outDest to the right, or to the left if inReverse. Its lines are inStride apart.
static inline void _sprite_draw_whole(gfx_color* outDest, const uint16_t* inPtr, int32_t inWidth, int32_t inHeight, int32_t inStride, bool inReverse) {
	int32_t tempSkip = (inReverse ? (inStride + inWidth) : (inStride - inWidth));
	int32_t tempLeft = inWidth; // Pixels left on this line.
	int32_t tempNext = (inHeight > 1 ? inStride : 0); // From this line to the next one, if there is one.
	while(inHeight != 0) {
		int32_t tempChunk = *(inPtr++);
		if((tempChunk & 0x8000) == 0) {
			outDest  += (inReverse ? -tempChunk : tempChunk);
			tempLeft -= tempChunk;
		} else {
			tempChunk &= 0x7FFF;
			while(tempChunk > tempLeft) {
				_sprite_copy_ahead((inReverse ? (outDest - tempLeft) : outDest), inPtr, tempLeft, tempNext, inReverse);
				inPtr     += tempLeft;
				outDest   += ((inReverse ? -tempLeft : tempLeft) + tempSkip);
				tempChunk -= tempLeft;
				tempLeft   = inWidth;
				if(--inHeight == 0)
					return;
				if(inHeight == 1)
					tempNext = 0;
			}
			_sprite_copy_ahead((inReverse ? (outDest - tempChunk) : outDest), inPtr, tempChunk, tempNext, inReverse);
			inPtr    += tempChunk;
			outDest  += (inReverse ? -tempChunk : tempChunk);
			tempLeft -= tempChunk;
		}
		while(tempLeft <= 0) {
			tempLeft += inWidth;
			outDest  += tempSkip;
			if(--inHeight == 0)
				return;
			if(inHeight == 1)
				tempNext = 0;
		}
	}
}

void sprite_draw(sprite* inSprite, int16_t inX, int16_t inY, uint16_t inFrame) {
	if(inSprite == NULL)
		return;
	if(inFrame >= inSprite->frame_count)
		return;

	int32_t tempWidth      = inSprite->width;
	int32_t tempHeight     = inSprite->height;
	int32_t tempDestWidth  = gfx_render_target->width;
	int32_t tempDestHeight = gfx_render_target->height;
	if((inX >= tempDestWidth) || (inY >= tempDestHeight))
		return;
	if(((inX + tempWidth) <= 0) || ((inY + tempHeight) <= 0))
		return;

	const uint16_t* tempPtr  = inSprite->frame_data[inFrame];
	gfx_color*      tempLine = &((gfx_color*)gfx_render_target->address)[inY * tempDestWidth];
	int32_t         tempX    = inX;
	int32_t         tempY    = inY;
	int32_t         tempEndX = (inX + tempWidth);
	int32_t         tempEndY = (inY + tempHeight);
	if(tempEndY > tempDestHeight)
		tempEndY = tempDestHeight;

	// The whole sprite is on the screen, which is by far the most common case.
	if((inX >= 0) && (inY >= 0) && (tempEndX <= tempDestWidth) && ((inY + tempHeight) <= tempDestHeight)) {
		_sprite_draw_whole(&tempLine[inX], tempPtr, tempWidth, tempHeight, tempDestWidth, false);
		return;
	}

	while(tempY < tempEndY) {
		// A chunk of transparent pixels, or of opaque ones that follow it. It may run on to the next lines.
		int32_t tempChunk = (*tempPtr & 0x7FFF);
		bool    tempSolid = ((*(tempPtr++) & 0x8000) != 0);
		do {
			int32_t tempCount = (tempEndX - tempX);
			if(tempCount > tempChunk)
				tempCount = tempChunk;
			if(tempSolid) {
				int32_t tempLeft  = (tempX < 0 ? -tempX : 0);
				int32_t tempRight = (tempDestWidth - tempX);
				if(tempRight > tempCount)
					tempRight = tempCount;
				if((tempY >= 0) && (tempY < tempEndY))
					_sprite_copy(&tempLine[tempX + tempLeft], &tempPtr[tempLeft], (tempRight - tempLeft));
				tempPtr += tempCount;
			}
			tempX     += tempCount;
			tempChunk -= tempCount;
			if(tempX == tempEndX) {
				tempX     = inX;
				tempY++;
				tempLine += tempDestWidth;
			}
		} while(tempChunk != 0);
	}
}



// Same as _sprite_copy_ahead(), with a level from 0, invisible, to 32, opaque.
static inline void _sprite_blend(gfx_color* outDest, const uint16_t* inSrc, int32_t inCount, uint32_t inLevel, int32_t inNext) {
	#ifdef SML_COLOR_32BIT
	for(; inCount > 0; inCount--, outDest++, inSrc++) { // Same as _gfx_mix().
		uint32_t tempA = (*outDest & 0x00FF00FF);
		uint32_t tempB = ((*outDest >> 8) & 0x000000FF);
		tempA += ((((*inSrc & 0x00FF00FF) - tempA) * inLevel) >> 5);
		tempB += (((((*inSrc >> 8) & 0x000000FF) - tempB) * inLevel) >> 5);
		*outDest = ((tempA & 0x00FF00FF) | ((tempB & 0x000000FF) << 8));
	}
	#else
	__dcache_line_fetch(&inSrc[inCount - 1]);
	__blend_rgb565(outDest, inSrc, inCount, inLevel, inNext, 0);
	#endif
}

// Reads the pixels of a sprite.
typedef struct {
	const uint16_t* ptr;
	int32_t         left;  // Pixels left in this group.
	bool            solid; // Are they opaque?
} _sprite_reader;

// Returns how many pixels of the same group come next, up to inMax.
static inline int32_t _sprite_read(_sprite_reader* inReader, int32_t inMax) {
	if(inReader->left == 0) {
		uint32_t tempChunk = *(inReader->ptr++);
		inReader->solid = ((tempChunk & 0x8000) != 0);
		inReader->left  = (tempChunk & 0x7FFF);
	}
	return _min(inReader->left, inMax);
}

// Goes past inCount pixels of this group.
static inline void _sprite_skip(_sprite_reader* inReader, int32_t inCount) {
	inReader->left -= inCount;
	if(inReader->solid)
		inReader->ptr += inCount;
}

// Draws each group of opaque pixels, line by line.
void sprite_draw_flip(sprite* inSprite, int16_t inX, int16_t inY, uint16_t inFrame, uint8_t inFlip) {
	if((inSprite == NULL) || (inFrame >= inSprite->frame_count))
		return;

	int32_t tempWidth     = inSprite->width;
	int32_t tempDestWidth = gfx_render_target->width;
	int32_t tempY         = inY;
	int32_t tempNextY     = 1;
	if(inFlip & GFX_FLIP_Y) {
		tempY    += (inSprite->height - 1);
		tempNextY = -1;
	}

	// The most common case.
	if((inFlip & GFX_FLIP_X) && (tempWidth > 0) && (inX >= 0) && (inY >= 0) && ((inX + tempWidth) <= tempDestWidth) && ((inY + inSprite->height) <= gfx_render_target->height)) {
		gfx_color* tempDest = &((gfx_color*)gfx_render_target->address)[(tempY * tempDestWidth) + (inX + tempWidth)];
		_sprite_draw_whole(tempDest, inSprite->frame_data[inFrame], tempWidth, inSprite->height, (tempNextY * tempDestWidth), true);
		return;
	}

	_sprite_reader tempReader = { inSprite->frame_data[inFrame], 0, false };
	int32_t        tempHeight, tempX, tempCount;
	for(tempHeight = inSprite->height; tempHeight != 0; tempHeight--, tempY += tempNextY) {
		gfx_color* tempLine    = &((gfx_color*)gfx_render_target->address)[tempY * tempDestWidth];
		bool       tempVisible = ((tempY >= 0) && (tempY < gfx_render_target->height));
		for(tempX = 0; tempX < tempWidth; tempX += tempCount) {
			tempCount = _sprite_read(&tempReader, (tempWidth - tempX));
			if(tempReader.solid && tempVisible) {
				int32_t tempDestX = (inX + ((inFlip & GFX_FLIP_X) ? (tempWidth - tempX - tempCount) : tempX));
				int32_t tempStart = (tempDestX < 0 ? -tempDestX : 0);
				int32_t tempEnd   = _min(tempCount, (tempDestWidth - tempDestX));
				if(tempStart < tempEnd) {
					if(inFlip & GFX_FLIP_X)
						_sprite_copy_reverse(&tempLine[tempDestX + tempStart], &tempReader.ptr[tempCount - tempEnd], (tempEnd - tempStart));
					else
						_sprite_copy(&tempLine[tempDestX + tempStart], &tempReader.ptr[tempStart], (tempEnd - tempStart));
				}
			}
			_sprite_skip(&tempReader, tempCount);
		}
	}
}

void sprite_draw_alpha(sprite* inSprite, int16_t inX, int16_t inY, uint16_t inFrame, uint8_t inAlpha) {
	uint32_t tempLevel = ((inAlpha + 4) >> 3); // Same as in gfx_tex_draw_alpha().
	if(tempLevel == 32) {
		sprite_draw(inSprite, inX, inY, inFrame);
		return;
	}
	if((tempLevel == 0) || (inSprite == NULL) || (inFrame >= inSprite->frame_count) || (inSprite->width == 0))
		return;

	int32_t tempWidth      = inSprite->width;
	int32_t tempHeight     = inSprite->height;
	int32_t tempDestWidth  = gfx_render_target->width;
	int32_t tempDestHeight = gfx_render_target->height;
	bool    tempWhole      = ((inX >= 0) && (inY >= 0) && ((inX + tempWidth) <= tempDestWidth) && ((inY + tempHeight) <= tempDestHeight));

	const uint16_t* tempPtr  = inSprite->frame_data[inFrame];
	gfx_color*      tempLine = &((gfx_color*)gfx_render_target->address)[inY * tempDestWidth];
	int32_t         tempY    = inY;
	int32_t         tempX    = inX;
	int32_t         tempLeft = tempWidth; // Pixels left on this line.
	int32_t         tempNext = ((tempWhole && (tempHeight > 1)) ? tempDestWidth : 0); // To the next line, if there is one.
	while(tempHeight != 0) {
		// A group of transparent pixels, or of opaque ones that follow it. It may run on to the next lines.
		int32_t tempChunk = *(tempPtr++);
		bool    tempSolid = ((tempChunk & 0x8000) != 0);
		tempChunk &= 0x7FFF;
		do {
			int32_t tempCount = _min(tempChunk, tempLeft);
			if(tempSolid) {
				int32_t tempStart = 0;
				int32_t tempEnd   = tempCount;
				if(!tempWhole) {
					if(tempX < 0)
						tempStart = -tempX;
					if(tempEnd > (tempDestWidth - tempX))
						tempEnd = (tempDestWidth - tempX);
					if((tempY < 0) || (tempY >= tempDestHeight))
						tempEnd = 0;
				}
				if(tempStart < tempEnd)
					_sprite_blend(&tempLine[tempX + tempStart], &tempPtr[tempStart], (tempEnd - tempStart), tempLevel, tempNext);
				tempPtr += tempCount;
			}
			tempX     += tempCount;
			tempChunk -= tempCount;
			tempLeft  -= tempCount;
			if(tempLeft == 0) {
				if(--tempHeight == 0)
					return;
				if(tempHeight == 1)
					tempNext = 0;
				tempX     = inX;
				tempLeft  = tempWidth;
				tempLine += tempDestWidth;
				tempY++;
			}
		} while(tempChunk != 0);
	}
}



// Draws inCount pixels, inStep apart in inSrc. inPos is the position of the first one. Both are 16.16 fixed point.
static inline void _sprite_copy_scaled(gfx_color* outDest, const uint16_t* inSrc, int32_t inCount, uint32_t inPos, uint32_t inStep) {
	for(; inCount >= 4; inCount -= 4, outDest += 4) {
		uint32_t a = inSrc[inPos >> 16];
		inPos += inStep;
		uint32_t b = inSrc[inPos >> 16];
		inPos += inStep;
		uint32_t c = inSrc[inPos >> 16];
		inPos += inStep;
		uint32_t d = inSrc[inPos >> 16];
		inPos += inStep;
		outDest[0] = a;
		outDest[1] = b;
		outDest[2] = c;
		outDest[3] = d;
	}
	for(; inCount > 0; inCount--, inPos += inStep)
		*(outDest++) = inSrc[inPos >> 16];
}

// Draws inCount pixels of a line of the sprite, to the left of outDest if it is flipped. inPos is the position of the first one.
static void _sprite_draw_line_scaled(_sprite_reader inReader, int32_t inWidth, gfx_color* outDest, bool inFlip, int32_t inCount, uint32_t inPos, uint32_t inStep) {
	int32_t tempX, tempCount;
	for(tempX = 0; (tempX < inWidth) && (inCount != 0); tempX += tempCount) {
		tempCount = _sprite_read(&inReader, (inWidth - tempX));

		// How many pixels this group gives. The last one gives all those that are left.
		int32_t  tempDraw = inCount;
		uint32_t tempEnd  = ((uint32_t)(tempX + tempCount) << 16);
		if((tempX + tempCount) != inWidth)
			tempDraw = (inPos < tempEnd ? _min((((tempEnd - 1 - inPos) / inStep) + 1), (uint32_t)inCount) : 0);

		uint32_t tempNext = (inPos + (tempDraw * inStep));
		if(inFlip)
			outDest -= tempDraw;
		if(inReader.solid) {
			const uint16_t* tempSrc = (inReader.ptr - tempX);
			if(inFlip)
				_sprite_copy_scaled(outDest, tempSrc, tempDraw, (tempNext - inStep), -inStep);
			else
				_sprite_copy_scaled(outDest, tempSrc, tempDraw, inPos, inStep);
		}
		if(!inFlip)
			outDest += tempDraw;
		inPos    = tempNext;
		inCount -= tempDraw;
		_sprite_skip(&inReader, tempCount);
	}
}

void sprite_draw_scaled(sprite* inSprite, int16_t inX, int16_t inY, int16_t inWidth, int16_t inHeight, uint16_t inFrame) {
	if((inSprite == NULL) || (inFrame >= inSprite->frame_count) || (inWidth == 0) || (inHeight == 0))
		return;

	// The sprite is always read from its first pixel to its last one: a flipped one is drawn from right to left, or from bottom
	// to top.
	bool    tempFlip   = (inWidth < 0);
	int32_t tempNextY  = (inHeight < 0 ? -1 : 1);
	int32_t tempY      = (inHeight < 0 ? (inY - 1) : inY);
	int32_t tempWidth  = (tempFlip ? -inWidth : inWidth);
	int32_t tempHeight = (inHeight * tempNextY);

	// Steps in the sprite from a pixel of the screen to the next one, as in gfx_tex_draw_scaled().
	uint32_t tempStepX = (((uint32_t)inSprite->width << 16) / tempWidth);
	uint32_t tempStepY = (((uint32_t)inSprite->height << 16) / tempHeight);
	uint32_t tempPosY  = (tempStepY >> 1);

	// The part of each line that is on the screen.
	int32_t tempDestWidth = gfx_render_target->width;
	int32_t tempStart     = (tempFlip ? (inX - tempDestWidth) : -inX);
	int32_t tempEnd       = (tempFlip ? inX : (tempDestWidth - inX));
	if(tempStart < 0)
		tempStart = 0;
	if(tempEnd > tempWidth)
		tempEnd = tempWidth;
	if(tempStart >= tempEnd)
		return;
	int32_t tempX = (tempFlip ? (inX - tempStart) : (inX + tempStart));

	_sprite_reader tempReader = { inSprite->frame_data[inFrame], 0, false };
	uint32_t       tempLine;
	for(tempLine = 0; (tempLine < inSprite->height) && (tempHeight != 0); tempLine++) {
		// Draws this line of the sprite as many times as needed.
		for(; ((tempPosY >> 16) == tempLine) && (tempHeight != 0); tempHeight--, tempY += tempNextY, tempPosY += tempStepY) {
			if((tempY >= 0) && (tempY < gfx_render_target->height)) {
				gfx_color* tempDest = &((gfx_color*)gfx_render_target->address)[(tempY * tempDestWidth) + tempX];
				_sprite_draw_line_scaled(tempReader, inSprite->width, tempDest, tempFlip, (tempEnd - tempStart), ((tempStart * tempStepX) + (tempStepX >> 1)), tempStepX);
			}
		}

		// Goes to the next one.
		int32_t tempLeft, tempCount;
		for(tempLeft = inSprite->width; tempLeft != 0; tempLeft -= tempCount) {
			tempCount = _sprite_read(&tempReader, tempLeft);
			_sprite_skip(&tempReader, tempCount);
		}
	}
}
