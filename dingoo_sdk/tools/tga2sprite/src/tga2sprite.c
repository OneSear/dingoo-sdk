#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>

// TODO: Make it accept multiple tga files, and build a multi-frame sprite.

#define _min(x, y) ((x) < (y) ? (x) : (y))

typedef uint16_t gfx_color;
static inline gfx_color gfx_color_rgb(uint8_t inRed, uint8_t inGreen, uint8_t inBlue) {
		return ((inRed & 0xF8) << 8) | ((inGreen & 0xFC) << 3) | ((inBlue & 0xF8) >> 3);
}

static inline gfx_color gfx_color_rand(uint8_t inRed, uint8_t inGreen, uint8_t inBlue) {
	return gfx_color_rgb((inRed + (rand() % (256 - inRed))), (inGreen + (rand() % (256 - inGreen))), (inBlue + (rand() % (256 - inBlue))));
}

typedef struct {
	void*         address;
	uint16_t      width, height;
} gfx_texture;

typedef struct {
	uint16_t   width, height;
	uint16_t   frame_count;
	uint16_t** frame_data;
} sprite;

// Reads a TGA file with 16, 24 or 32 bits per pixel, compressed or not: the same ones as SML.
gfx_texture* gfx_tex_load_tga(const char* inPath) {
	if(inPath == NULL)
		return NULL;

	FILE* tempFile = fopen(inPath, "rb");
	if(tempFile == NULL)
		return NULL;

	uint8_t tempHeader[18];
	if(fread(tempHeader, 18, 1, tempFile) != 1) {
		fclose(tempFile);
		return NULL;
	}

	uint32_t tempWidth     = (tempHeader[12] | (tempHeader[13] << 8));
	uint32_t tempHeight    = (tempHeader[14] | (tempHeader[15] << 8));
	uint32_t tempCount     = (tempWidth * tempHeight);
	uint32_t tempPixelSize = ((tempHeader[16] + 7) >> 3);
	bool     tempPacked    = (tempHeader[2] == 10);
	bool     tempTopDown   = ((tempHeader[17] & 0x20) != 0);
	if(((tempHeader[2] != 2) && !tempPacked) || (tempPixelSize < 2) || (tempPixelSize > 4) || (tempCount == 0)) {
		printf("%s: only TGA files with 16, 24 or 32 bits per pixel can be read.\n", inPath);
		fclose(tempFile);
		return NULL;
	}

	// The identification field and the palette, if there are any, come before the pixels.
	uint32_t tempSkip = tempHeader[0];
	if(tempHeader[1] != 0)
		tempSkip += ((tempHeader[5] | (tempHeader[6] << 8)) * ((tempHeader[7] + 7) >> 3));
	fseek(tempFile, tempSkip, SEEK_CUR);

	gfx_texture* tempTexture = (gfx_texture*)malloc(sizeof(gfx_texture) + ((size_t)tempCount * 2));
	if(tempTexture == NULL) {
		fclose(tempFile);
		return NULL;
	}
	tempTexture->address = (void*)((uintptr_t)tempTexture + sizeof(gfx_texture));
	tempTexture->width = tempWidth;
	tempTexture->height = tempHeight;

	uint16_t* tempTexPtr = tempTexture->address;
	uint8_t   tempPixel[4];
	uint32_t  tempPacket = 0; // Number of pixels left in the packet.
	bool      tempRepeat = false; // The packet is made of a single pixel, to be repeated.
	uint32_t  i;
	for(i = 0; i < tempCount; i++) {
		bool tempRead = true;
		if(tempPacked) {
			if(tempPacket == 0) {
				uint8_t tempPacketHeader;
				if(fread(&tempPacketHeader, 1, 1, tempFile) != 1)
					break;
				tempPacket = ((tempPacketHeader & 0x7F) + 1);
				tempRepeat = ((tempPacketHeader & 0x80) != 0);
			} else
				tempRead = !tempRepeat;
			tempPacket--;
		}
		if(tempRead && (fread(tempPixel, tempPixelSize, 1, tempFile) != 1))
			break;

		uint8_t tempRed = tempPixel[2], tempGreen = tempPixel[1], tempBlue = tempPixel[0];
		if(tempPixelSize == 2) {
			uint32_t tempValue = (tempPixel[0] | (tempPixel[1] << 8));
			tempRed   = ((tempValue >> 7) & 0xF8);
			tempGreen = ((tempValue >> 2) & 0xF8);
			tempBlue  = ((tempValue << 3) & 0xF8);
			tempGreen |= (tempGreen >> 5);
		}
		// The lines are stored from bottom to top, unless the bit read above is set.
		uint32_t tempLine = (tempTopDown ? (i / tempWidth) : (tempHeight - 1 - (i / tempWidth)));
		tempTexPtr[(tempLine * tempWidth) + (i % tempWidth)] = gfx_color_rgb(tempRed, tempGreen, tempBlue);
	}
	fclose(tempFile);

	if(i != tempCount) {
		printf("%s: the end of the file is missing.\n", inPath);
		free(tempTexture);
		return NULL;
	}
	return tempTexture;
}

sprite* sprite_create(uint16_t inWidth, uint16_t inHeight) {
	sprite* tempSprite = (sprite*)malloc(sizeof(sprite));
	if(tempSprite == NULL)
		return NULL;

	tempSprite->width       = inWidth;
	tempSprite->height      = inHeight;
	tempSprite->frame_count = 0;
	tempSprite->frame_data  = (uint16_t**)((uintptr_t)tempSprite + sizeof(sprite));

	return tempSprite;
}

void sprite_delete(sprite* inSprite) {
	if(inSprite == NULL)
		return;
	free(inSprite);
}

sprite* sprite_frame_add(sprite* inSprite, uint16_t* inData) {
	if((inSprite == NULL) || (inData == NULL))
		return NULL;
	sprite* tempSprite = (sprite*)realloc(inSprite, (sizeof(sprite) + ((inSprite->frame_count + 1) * sizeof(uint16_t*))));
	if(tempSprite == NULL)
		return NULL;
	tempSprite->frame_data = (uint16_t**)((uintptr_t)tempSprite + sizeof(sprite));
	tempSprite->frame_data[tempSprite->frame_count] = inData;
	tempSprite->frame_count += 1;
	return tempSprite;
}

uint16_t _rle_chunk(uint16_t* inBitmap, uint16_t inKey, uint32_t tempMax) {
	uint16_t i = 0;
	if(*inBitmap == inKey) {
		for(i = 1; (i < tempMax) && (inBitmap[i] == inKey); i++);
		return i;
	}
	for(i = 1; (i < tempMax) && (inBitmap[i] != inKey); i++);
	return (0x8000 | i);
}

sprite* sprite_frame_add_bitmap(sprite* inSprite, uint16_t* inBitmap, uint16_t inKey) {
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

bool sprite_save(sprite* inSprite, const char* inPath) {
	if((inSprite == NULL) || (inPath == NULL))
		return false;

	FILE* tempFile = fopen(inPath, "wb");
	if(tempFile == NULL)
		return false;

	char tempMagic[8] = { 'd', 's', 'p', 'r', 'i', 't', 'e', '\0' };
	uint16_t tempPad = 0;
	fwrite(tempMagic, 1, 8, tempFile);
	fwrite(&(inSprite->width), 2, 1, tempFile);
	fwrite(&(inSprite->height), 2, 1, tempFile);
	fwrite(&(inSprite->frame_count), 2, 1, tempFile);
	fwrite(&tempPad, 2, 1, tempFile);

	uintptr_t i;
	uint32_t tempFrameLen;
	for(i = 0; i < inSprite->frame_count; i++) {
		tempFrameLen = sprite_frame_len(inSprite, i);
		fwrite(&tempFrameLen, 4, 1, tempFile);
		fwrite(inSprite->frame_data[i], 2, tempFrameLen, tempFile);
	}

	bool tempDone = (ferror(tempFile) == 0);
	return ((fclose(tempFile) == 0) && tempDone);
}

int main(int argc, char** argv) {
	if (argc <= 2) {
		printf("Usage: tga2sprite <outfile.spt> <infile1.tga> [infile2.tga ...]\n");
		return 1;
	}

	int nbrOfFiles = argc - 2;

	gfx_texture** files = malloc(sizeof(gfx_texture*) * nbrOfFiles);

	int i;
	for (i = 0; i < nbrOfFiles; i++)
	{
		files[i] = gfx_tex_load_tga(argv[2 + i]);

		if (files[i] == NULL) {
			printf("Unable to load file %s.\n", argv[2 + i]);
			return 1;
		}
	}

	int w = files[0]->width;
	int h = files[0]->height;

	for (i = 1; i < nbrOfFiles; i++) {
		if (files[i]->width != w || files[i]->height != h) {
			printf("All images must have the same width and height.\n");
			return 1;
		}
	}
	
	sprite* tempSprite;
	
	tempSprite = sprite_create(w, h);
	if (tempSprite == NULL) {
		printf("Could not allocate memory.\n");
		return 1;
	}

	for (i = 0; i < nbrOfFiles; i++) {
		tempSprite = sprite_frame_add_bitmap(tempSprite, files[i]->address, gfx_color_rgb(0xFF, 0x00, 0xFF));
		if (tempSprite == NULL) {
			printf("Could not allocate memory.\n");
			return 1;
		}
	}

	if (!sprite_save(tempSprite, argv[1])) {
		printf("Error while saving file.\n");
		return 2;
	}

	printf("Saved as %s\n", argv[1]);
	return 0;
}
