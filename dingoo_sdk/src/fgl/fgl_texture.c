#include <fgl/fgl_texture.h>
#include <fgl/fgl_buffer.h>
#include <fgl/fgl_color.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static fgl_color_t _fgl_texture_white[2] = { FGL_COLOR_WHITE, FGL_COLOR_WHITE };

fgl_texture  _fgl_texture_default = { 1, 2, 0, _fgl_texture_white, NULL };
fgl_texture* _fgl_texture = &_fgl_texture_default;



fgl_texture* fgl_texture_create(uint16_t inWidth, uint16_t inHeight) {
	uint32_t tempCount = ((uint32_t)inWidth * inHeight);
	if(tempCount >= 0x40000000) // Its size in bytes would not fit in 32 bits.
		return NULL;
	fgl_texture* tempOut = (fgl_texture*)malloc(sizeof(fgl_texture) + (tempCount << 1));
	if(tempOut == NULL)
		return NULL;
	tempOut->width    = inWidth;
	tempOut->height   = inHeight;
	tempOut->reserved = 0;
	tempOut->data     = (fgl_color_t*)((uintptr_t)tempOut + sizeof(fgl_texture));
	tempOut->mipmap   = NULL;
	return tempOut;
}

bool fgl_texture_bind(fgl_texture* inTexture) {
	_fgl_texture = (inTexture != NULL ? inTexture : &_fgl_texture_default);
	return true;
}

void fgl_texture_clear(fgl_texture* inTexture) {
	for(; inTexture != NULL; inTexture = (fgl_texture*)inTexture->mipmap)
		memset(inTexture->data, 0x00, (((uint32_t)inTexture->width * inTexture->height) << 1));
}

void fgl_texture_delete(fgl_texture* inTexture) {
	while((inTexture != NULL) && (inTexture != &_fgl_texture_default)) {
		if(_fgl_texture == inTexture)
			_fgl_texture = &_fgl_texture_default;
		if(fgl_draw_buffer_get() == inTexture)
			fgl_draw_buffer_set(NULL);
		fgl_texture* tempMip = (fgl_texture*)inTexture->mipmap;
		free(inTexture);
		inTexture = tempMip;
	}
}



fgl_texture* fgl_texture_load_tga(const char* inPath) {
	if(inPath == NULL)
		return NULL;

	FILE* tempFile = fopen(inPath, "rb");
	if(tempFile == NULL)
		return NULL;

	// Only images with 24 or 32 bits per pixel, neither compressed nor with a palette.
	uint8_t tempHeader[18];
	if((fread(tempHeader, 1, 18, tempFile) != 18) || (tempHeader[1] != 0) || (tempHeader[2] != 2)
		|| ((tempHeader[16] != 24) && (tempHeader[16] != 32))) {
		fclose(tempFile);
		return NULL;
	}

	uint32_t tempWidth    = (tempHeader[12] | (tempHeader[13] << 8));
	uint32_t tempHeight   = (tempHeader[14] | (tempHeader[15] << 8));
	uint32_t tempByPP     = (tempHeader[16] >> 3);
	uint32_t tempLineSize = (tempWidth * tempByPP);

	fgl_texture* tempTexture = NULL;
	uint8_t*     tempLine    = (uint8_t*)malloc(tempLineSize);
	if((tempLineSize != 0) && (tempHeight != 0) && (tempLine != NULL))
		tempTexture = fgl_texture_create(tempWidth, tempHeight);
	if(tempTexture != NULL) {
		if(tempHeader[0] != 0)
			fseek(tempFile, tempHeader[0], SEEK_CUR);

		// The lines are stored from bottom to top and the pixels from left to right, unless these bits are set.
		bool     tempVFlip = ((tempHeader[17] & 0x20) != 0);
		bool     tempHFlip = ((tempHeader[17] & 0x10) != 0);
		uint32_t i, j;
		for(j = 0; j < tempHeight; j++) {
			// What is missing from a truncated file is black.
			uint32_t tempRead = fread(tempLine, 1, tempLineSize, tempFile);
			memset(&tempLine[tempRead], 0x00, (tempLineSize - tempRead));

			fgl_color_t*   tempDest = &tempTexture->data[(tempVFlip ? j : (tempHeight - 1 - j)) * tempWidth];
			const uint8_t* tempPtr  = tempLine;
			for(i = 0; i < tempWidth; i++, tempPtr += tempByPP)
				tempDest[tempHFlip ? (tempWidth - 1 - i) : i] = (((tempPtr[2] & 0xF8) << 8) | ((tempPtr[1] & 0xFC) << 3) | (tempPtr[0] >> 3));
		}
		if(ferror(tempFile)) { // The card was removed: this is not a truncated file.
			fgl_texture_delete(tempTexture);
			tempTexture = NULL;
		}
	}

	free(tempLine);
	fclose(tempFile);
	return tempTexture;
}

bool fgl_texture_save_tga(const char* inPath, fgl_texture* inTexture) {
	if((inPath == NULL) || (inTexture == NULL))
		return false;

	uint32_t tempLineSize = (inTexture->width * 3);
	uint8_t* tempLine     = (uint8_t*)malloc(tempLineSize);
	if(tempLine == NULL)
		return false;

	FILE* tempFile = fopen(inPath, "wb");
	if(tempFile == NULL) {
		free(tempLine);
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
	bool tempOk = (fwrite(tempHeader, 1, 18, tempFile) == 18);

	uint32_t           i, j;
	const fgl_color_t* tempTexPtr = inTexture->data;
	for(j = 0; tempOk && (j < inTexture->height); j++) {
		uint8_t* tempPtr = tempLine;
		for(i = 0; i < inTexture->width; i++, tempTexPtr++, tempPtr += 3) {
			tempPtr[0]  = (*tempTexPtr << 3);
			tempPtr[0] |= (tempPtr[0] >> 5);
			tempPtr[1]  = ((*tempTexPtr >> 3) & 0xFC);
			tempPtr[1] |= (tempPtr[1] >> 6);
			tempPtr[2]  = ((*tempTexPtr >> 8) & 0xF8);
			tempPtr[2] |= (tempPtr[2] >> 5);
		}
		tempOk = (fwrite(tempLine, 1, tempLineSize, tempFile) == tempLineSize);
	}

	// The end of the file may be written by this only.
	if(fclose(tempFile) != 0)
		tempOk = false;
	free(tempLine);
	return tempOk;
}



bool fgl_texture_mipmap(fgl_texture* inTexture) {
	if(inTexture == NULL)
		return false;
	fgl_texture_delete((fgl_texture*)inTexture->mipmap);
	inTexture->mipmap = NULL;

	// Each texture is half the size of the one before, and each of its texels is the average of four.
	fgl_texture* tempFrom = inTexture;
	while((tempFrom->width > 1) || (tempFrom->height > 1)) {
		uint32_t     tempNextX = (tempFrom->width > 1);
		uint32_t     tempNextY = (tempFrom->height > 1);
		fgl_texture* tempMip   = fgl_texture_create((tempFrom->width >> tempNextX), (tempFrom->height >> tempNextY));
		if(tempMip == NULL) {
			fgl_texture_delete((fgl_texture*)inTexture->mipmap);
			inTexture->mipmap = NULL;
			return false;
		}

		uint32_t i, j, k;
		for(j = 0; j < tempMip->height; j++) {
			for(i = 0; i < tempMip->width; i++) {
				uint32_t tempRed = 2, tempGreen = 2, tempBlue = 2;
				for(k = 0; k < 4; k++) {
					fgl_color_t tempColor = fgl_texture_texel(tempFrom, ((i << tempNextX) + (k & tempNextX)), ((j << tempNextY) + ((k >> 1) & tempNextY)));
					tempRed   += fgl_color_red(tempColor);
					tempGreen += fgl_color_green(tempColor);
					tempBlue  += fgl_color_blue(tempColor);
				}
				fgl_texture_texel(tempMip, i, j) = fgl_color_rgb((tempRed >> 2), (tempGreen >> 2), (tempBlue >> 2));
			}
		}

		tempFrom->mipmap = (void*)tempMip;
		tempFrom = tempMip;
	}
	return true;
}
