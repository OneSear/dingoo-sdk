#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <dingoo/cache.h>
#include <dingoo/fastmem.h>
#include <dingoo/fastblit.h>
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
	if(tempCount >= ((DCACHE_LINE_SIZE * 2) >> 2)) {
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

// Same in the opposite order.
static inline void _gfx_copy_reverse(gfx_color* outDest, const gfx_color* inSrc, int32_t inCount) {
	#ifdef SML_COLOR_32BIT
	for(outDest += inCount; inCount > 0; inCount--)
		*(--outDest) = *(inSrc++);
	#else
	__copy_16bit_reverse(outDest, inSrc, inCount);
	#endif
}



// Blending. A word holds a pixel of 32 bits, or two pixels of 16 bits. It is split in two, to leave room between the components
// of the colors.
#ifdef SML_COLOR_32BIT
	#define _GFX_MASK_A 0x00FF00FF // Red and blue.
	#define _GFX_MASK_B 0x000000FF // Green, once shifted.
	#define _GFX_SHIFT  8
	#define _GFX_HALF   0x00FEFEFE // All the bits, except the lowest one of each component.
#else
	#define _GFX_MASK_A 0x07E0F81F // Red and blue of a pixel, green of the other one.
	#define _GFX_MASK_B 0x07C0F83F // The other components, once shifted.
	#define _GFX_SHIFT  5
	#define _GFX_HALF   0xF7DEF7DE
#endif

// The level goes from 0, invisible, to 32, opaque.
#define _GFX_LEVEL(inAlpha) (((inAlpha) + 4) >> 3)

// Each component becomes inDest + ((inSrc - inDest) * inLevel / 32), rounded down.
static inline uint32_t _gfx_mix(uint32_t inSrc, uint32_t inDest, uint32_t inLevel) {
	uint32_t tempSrcA  = (inSrc & _GFX_MASK_A);
	uint32_t tempSrcB  = ((inSrc >> _GFX_SHIFT) & _GFX_MASK_B);
	uint32_t tempDestA = (inDest & _GFX_MASK_A);
	uint32_t tempDestB = ((inDest >> _GFX_SHIFT) & _GFX_MASK_B);
	tempDestA += (((tempSrcA - tempDestA) * inLevel) >> 5);
	tempDestB += (((tempSrcB - tempDestB) * inLevel) >> 5);
	return ((tempDestA & _GFX_MASK_A) | ((tempDestB & _GFX_MASK_B) << _GFX_SHIFT));
}

// Same for level 16.
static inline uint32_t _gfx_mix_half(uint32_t inSrc, uint32_t inDest) {
	return ((inSrc & inDest) + (((inSrc ^ inDest) & _GFX_HALF) >> 1));
}

#ifdef SML_COLOR_32BIT
// Words of a line of the cache, and how many must be left to ask for the next one in advance. Small images are mostly in the
// cache already.
#define _GFX_LINE_WORDS (DCACHE_LINE_SIZE >> 2)
#define _GFX_FETCH_MIN  (3 * _GFX_LINE_WORDS)

// Blends inCount pixels that follow each other with the ones of outDest. __blend_rgb565() does it for 16-bit pixels.
static void _gfx_blend(gfx_color* outDest, const gfx_color* inSrc, int32_t inCount, uint32_t inLevel) {
	_gfx_word_t*       tempDest  = (_gfx_word_t*)outDest;
	const _gfx_word_t* tempSrc   = (const _gfx_word_t*)inSrc;
	int32_t            tempCount = inCount;
	uint32_t           a, b, c, d;
	while(tempCount >= 2) {
		int32_t tempBlock = (tempCount & ~1);
		if(tempCount >= _GFX_FETCH_MIN) {
			tempBlock = _GFX_LINE_WORDS;
			__dcache_line_fetch(tempDest + _GFX_LINE_WORDS);
			__dcache_line_fetch(tempSrc + _GFX_LINE_WORDS);
		}
		tempCount -= tempBlock;
		if(inLevel == 16) {
			for(; tempBlock != 0; tempBlock -= 2, tempDest += 2, tempSrc += 2) {
				__read_2_words(tempSrc, a, b);
				c = tempDest[0];
				d = tempDest[1];
				tempDest[0] = _gfx_mix_half(a, c);
				tempDest[1] = _gfx_mix_half(b, d);
			}
		} else {
			for(; tempBlock != 0; tempBlock -= 2, tempDest += 2, tempSrc += 2) {
				__read_2_words(tempSrc, a, b);
				c = tempDest[0];
				d = tempDest[1];
				tempDest[0] = _gfx_mix(a, c, inLevel);
				tempDest[1] = _gfx_mix(b, d, inLevel);
			}
		}
	}
	if(tempCount > 0)
		*tempDest = _gfx_mix(*tempSrc, *tempDest, inLevel);
}
#endif

// Blends two words with a color: inAddA and inAddB are its two halves times the level, inKeep is 32 minus the level.
#if defined(__mips__) && !defined(SML_COLOR_32BIT)
	// The multiplier can only start again after 4 cycles: something else is done meanwhile, which the compiler does not see to.
	#define _gfx_mix_color(ioA, ioB, inKeep, inAddA, inAddB)                                           \
		do {                                                                                           \
			uint32_t tempA, tempB;                                                                     \
			__asm__ __volatile__(                                                                      \
				"and  %2, %0, %7\n\t"                                                                  \
				"and  %3, %1, %7\n\t"                                                                  \
				"mul  %2, %2, %4\n\t"                                                                  \
				"srl  %0, %0, 5\n\t"                                                                   \
				"srl  %1, %1, 5\n\t"                                                                   \
				"and  %0, %0, %8\n\t"                                                                  \
				"mul  %3, %3, %4\n\t"                                                                  \
				"and  %1, %1, %8\n\t"                                                                  \
				"addu %2, %2, %5\n\t"                                                                  \
				"srl  %2, %2, 5\n\t"                                                                   \
				"mul  %0, %0, %4\n\t"                                                                  \
				"and  %2, %2, %7\n\t"                                                                  \
				"addu %3, %3, %5\n\t"                                                                  \
				"srl  %3, %3, 5\n\t"                                                                   \
				"mul  %1, %1, %4\n\t"                                                                  \
				"and  %3, %3, %7\n\t"                                                                  \
				"addu %0, %0, %6\n\t"                                                                  \
				"and  %0, %0, %9\n\t"                                                                  \
				"addu %1, %1, %6\n\t"                                                                  \
				"or   %0, %0, %2\n\t"                                                                  \
				"and  %1, %1, %9\n\t"                                                                  \
				"or   %1, %1, %3"                                                                      \
				: "+&r"(ioA), "+&r"(ioB), "=&r"(tempA), "=&r"(tempB)                                   \
				: "r"(inKeep), "r"(inAddA), "r"(inAddB),                                               \
				  "r"(_GFX_MASK_A), "r"(_GFX_MASK_B), "r"((uint32_t)_GFX_MASK_B << _GFX_SHIFT)         \
				: "hi", "lo");                                                                         \
		} while(0)
#else
	#define _gfx_mix_color(ioA, ioB, inKeep, inAddA, inAddB)                                           \
		do {                                                                                           \
			uint32_t tempA = (((ioA & _GFX_MASK_A) * inKeep) + inAddA);                                \
			uint32_t tempB = (((ioB & _GFX_MASK_A) * inKeep) + inAddA);                                \
			ioA = ((((ioA >> _GFX_SHIFT) & _GFX_MASK_B) * inKeep) + inAddB);                           \
			ioB = ((((ioB >> _GFX_SHIFT) & _GFX_MASK_B) * inKeep) + inAddB);                           \
			ioA = (((tempA >> 5) & _GFX_MASK_A) | (((ioA >> 5) & _GFX_MASK_B) << _GFX_SHIFT));         \
			ioB = (((tempB >> 5) & _GFX_MASK_A) | (((ioB >> 5) & _GFX_MASK_B) << _GFX_SHIFT));         \
		} while(0)
#endif

// Blends inCount pixels that follow each other with a single color. The ones that are inNext further are read from memory
// meanwhile.
static inline void _gfx_blend_fill(gfx_color* outDest, gfx_color inColor, int32_t inCount, uint32_t inLevel, int32_t inNext) {
	if(inCount <= 0)
		return;

	#ifdef SML_COLOR_32BIT
	uint32_t tempColor = inColor;
	#else
	uint32_t tempColor = (((uint32_t)inColor << 16) | inColor);
	if((uintptr_t)outDest & 2) {
		*outDest = _gfx_mix(inColor, *outDest, inLevel);
		outDest++;
		inCount--;
	}
	#endif

	_gfx_word_t* tempDest  = (_gfx_word_t*)outDest;
	int32_t      tempCount = ((inCount * sizeof(gfx_color)) >> 2);
	uint32_t     tempAddA  = ((tempColor & _GFX_MASK_A) * inLevel);
	uint32_t     tempAddB  = (((tempColor >> _GFX_SHIFT) & _GFX_MASK_B) * inLevel);
	uint32_t     tempKeep  = (32 - inLevel);
	uint32_t     a, b;
	if(inLevel == 16) {
		for(; tempCount >= 2; tempCount -= 2, tempDest += 2) {
			a = tempDest[0];
			b = tempDest[1];
			__dcache_line_fetch((gfx_color*)tempDest + inNext);
			tempDest[0] = _gfx_mix_half(tempColor, a);
			tempDest[1] = _gfx_mix_half(tempColor, b);
		}
	} else {
		for(; tempCount >= 2; tempCount -= 2, tempDest += 2) {
			a = tempDest[0];
			b = tempDest[1];
			__dcache_line_fetch((gfx_color*)tempDest + inNext);
			_gfx_mix_color(a, b, tempKeep, tempAddA, tempAddB);
			tempDest[0] = a;
			tempDest[1] = b;
		}
	}
	if(tempCount != 0) {
		*tempDest = _gfx_mix(tempColor, *tempDest, inLevel);
		tempDest++;
	}

	#ifndef SML_COLOR_32BIT
	if(inCount & 1)
		*(gfx_color*)tempDest = _gfx_mix(inColor, *(gfx_color*)tempDest, inLevel);
	#endif
}



gfx_texture  gfx_frame_buffer = { NULL, 0, 0 };
gfx_texture* gfx_render_target = &gfx_frame_buffer;
display*     _gfx_display = NULL;

bool gfx_init(display* inDisplay) {
	if(inDisplay == NULL)
		return false;

	// The functions below write pixels of the size of gfx_color.
	switch(inDisplay->flags & 0xF) {
		#ifdef SML_COLOR_32BIT
		case DISPLAY_FORMAT_RGBA8888:
		#else
		case DISPLAY_FORMAT_RGB565:
		case DISPLAY_FORMAT_RGBA5551:
		case DISPLAY_FORMAT_RGBA4444:
		case DISPLAY_FORMAT_ABGR1555:
		#endif
			break;
		default:
			return false;
	}

	_gfx_display = inDisplay;
	gfx_frame_buffer.address = inDisplay->buffer;
	gfx_frame_buffer.width   = inDisplay->stride; // What is drawn past the width of the display is not shown.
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
	if((height != 0) && (width > ((0x40000000 / sizeof(gfx_color)) / height))) // From a damaged file: its size may not fit in 32 bits.
		return NULL;

	uint32_t     tempSize    = (width * height * sizeof(gfx_color));
	uint32_t     tempAlign   = (tempSize >= IMAGE_ALIGN_MIN ? (DCACHE_LINE_SIZE - 1) : 0);
	gfx_texture* tempTexture = (gfx_texture*)malloc(sizeof(gfx_texture) + tempAlign + tempSize);
	if (tempTexture == NULL) {
		return NULL;
	}
	tempTexture->address = (void*)(((uintptr_t)tempTexture + sizeof(gfx_texture) + tempAlign) & ~tempAlign);
	tempTexture->width = width;
	tempTexture->height = height;

	return tempTexture;
}

// Converts inCount pixels of a TGA file that follow each other.
static void _gfx_tga_convert(gfx_color* outDest, const uint8_t* inSrc, uint32_t inCount, uint32_t inPixelSize) {
	#ifndef SML_COLOR_32BIT
	uint32_t a, b, c, d;
	if(inPixelSize == 3) { // Blue, green, then red.
		for(; inCount >= 4; inCount -= 4, inSrc += 12, outDest += 4) {
			__read_2_words(inSrc, a, b);
			c = __word_anywhere(inSrc, 2);
			outDest[0] = (((a >> 8) & 0xF800) | ((a >> 5) & 0x07E0) | ((a >> 3) & 0x001F));
			outDest[1] = ((b & 0xF800) | ((b << 3) & 0x07E0) | (a >> 27));
			outDest[2] = (((c << 8) & 0xF800) | ((b >> 21) & 0x07E0) | ((b >> 19) & 0x001F));
			outDest[3] = (((c >> 16) & 0xF800) | ((c >> 13) & 0x07E0) | ((c >> 11) & 0x001F));
		}
	} else if(inPixelSize == 4) { // The same, then the opacity.
		for(; inCount >= 4; inCount -= 4, inSrc += 16, outDest += 4) {
			__read_4_words(inSrc, a, b, c, d);
			outDest[0] = (((a >> 8) & 0xF800) | ((a >> 5) & 0x07E0) | ((a >> 3) & 0x001F));
			outDest[1] = (((b >> 8) & 0xF800) | ((b >> 5) & 0x07E0) | ((b >> 3) & 0x001F));
			outDest[2] = (((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F));
			outDest[3] = (((d >> 8) & 0xF800) | ((d >> 5) & 0x07E0) | ((d >> 3) & 0x001F));
		}
	} else { // 5 bits for each color. The highest one of green is repeated.
		for(; inCount >= 4; inCount -= 4, inSrc += 8, outDest += 4) {
			__read_2_words(inSrc, a, b);
			a = (((a << 1) & 0xFFC0FFC0) | ((a >> 4) & 0x00200020) | (a & 0x001F001F));
			b = (((b << 1) & 0xFFC0FFC0) | ((b >> 4) & 0x00200020) | (b & 0x001F001F));
			outDest[0] = a;
			outDest[1] = (a >> 16);
			outDest[2] = b;
			outDest[3] = (b >> 16);
		}
	}
	#endif

	for(; inCount != 0; inCount--, inSrc += inPixelSize) {
		if(inPixelSize == 2) {
			uint32_t tempValue = (inSrc[0] | (inSrc[1] << 8));
			uint8_t  tempRed   = ((tempValue >> 7) & 0xF8);
			uint8_t  tempGreen = ((tempValue >> 2) & 0xF8);
			uint8_t  tempBlue  = ((tempValue << 3) & 0xF8);
			*(outDest++) = gfx_color_rgb((tempRed | (tempRed >> 5)), (tempGreen | (tempGreen >> 5)), (tempBlue | (tempBlue >> 5)));
		} else {
			*(outDest++) = gfx_color_rgb(inSrc[2], inSrc[1], inSrc[0]);
		}
	}
}

// Reads a TGA file by blocks, as each call to the system takes time.
#define _GFX_TGA_BLOCK 4096
typedef struct {
	FILE*    file;
	uint8_t* block;
	uint32_t size; // Of the block.
	uint32_t left; // Bytes that have not been used yet, at the end of the block.
} _gfx_tga_reader;

// Returns the next inSize bytes, at most the size of the block. Those that are missing from a truncated file are zeros.
static const uint8_t* _gfx_tga_next(_gfx_tga_reader* inReader, uint32_t inSize) {
	uint8_t* tempPtr = &inReader->block[inReader->size - inReader->left];
	if(inReader->left < inSize) {
		uint32_t tempRead = inReader->left;
		memmove(inReader->block, tempPtr, tempRead);
		tempRead += fread(&inReader->block[tempRead], 1, (inReader->size - tempRead), inReader->file);
		memset(&inReader->block[tempRead], 0, (inReader->size - tempRead));
		tempPtr        = inReader->block;
		inReader->left = inReader->size;
	}
	inReader->left -= inSize;
	return tempPtr;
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

	// A small block will do if there is little memory left: a packet holds at most 128 pixels.
	uint8_t         tempSmall[128 * 4];
	uint8_t*        tempBlock  = (uint8_t*)malloc(_GFX_TGA_BLOCK);
	_gfx_tga_reader tempReader = { inFile, tempBlock, _GFX_TGA_BLOCK, 0 };
	if(tempBlock == NULL) {
		tempReader.block = tempSmall;
		tempReader.size  = sizeof(tempSmall);
	}

	uint32_t tempLeft = (tempWidth * tempHeight);
	uint32_t tempX    = 0;
	while(tempLeft != 0) {
		uint32_t tempCount  = (tempPacked ? 128 : MIN((tempWidth - tempX), (tempReader.size / tempPixelSize)));
		bool     tempRepeat = false; // The packet is made of a single pixel, to be repeated.
		if(tempPacked) {
			uint8_t tempPacketHeader = *_gfx_tga_next(&tempReader, 1);
			tempCount  = ((tempPacketHeader & 0x7F) + 1);
			tempRepeat = ((tempPacketHeader & 0x80) != 0);
		}
		if(tempCount > tempLeft)
			tempCount = tempLeft;
		tempLeft -= tempCount;

		const uint8_t* tempPtr   = _gfx_tga_next(&tempReader, ((tempRepeat ? 1 : tempCount) * tempPixelSize));
		gfx_color      tempColor = 0;
		if(tempRepeat)
			_gfx_tga_convert(&tempColor, tempPtr, 1, tempPixelSize);
		while(tempCount != 0) { // A packet may run on to the next line.
			uint32_t tempPart = MIN(tempCount, (tempWidth - tempX));
			if(tempRepeat)
				_gfx_fill(&tempLine[tempX], tempColor, tempPart);
			else
				_gfx_tga_convert(&tempLine[tempX], tempPtr, tempPart, tempPixelSize);
			tempPtr   += (tempPart * tempPixelSize);
			tempCount -= tempPart;
			tempX     += tempPart;
			if(tempX == tempWidth) {
				tempX     = 0;
				tempLine += tempStride;
			}
		}
	}

	free(tempBlock);
	if(ferror(inFile)) { // The card was removed: not the same as a truncated file, which is shown as it is.
		gfx_tex_delete(tempTexture);
		return NULL;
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
	bool tempDone = (fwrite(tempHeader, 18, 1, tempFile) == 1);

	uint32_t   i, j;
	gfx_color* tempTexPtr = inTexture->address;
	for(j = 0; tempDone && (j < inTexture->height); j += tempLines) {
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
		tempDone = (fwrite(tempBuffer, tempLineSize, tempLines, tempFile) == tempLines);
	}

	tempDone &= (fclose(tempFile) == 0);
	free(tempBuffer);

	return tempDone;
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

	int32_t    tempWidth = gfx_render_target->width;
	gfx_color* tempPtr   = &((gfx_color*)gfx_render_target->address)[(tempY * tempWidth) + inX];
	for(; tempY < tempEnd; tempY++, tempPtr += tempWidth)
		*tempPtr = inColor;
}

// Returns how far a line that goes inWidth away in inHeight steps moves at each one, as 16.16 fixed point. inWidth goes from
// -65535 to 65535: (inWidth << 16) only fits in 32 bits without its sign.
static inline int32_t _gfx_slope(int32_t inWidth, int32_t inHeight) {
	uint32_t tempSlope = (((uint32_t)ABS(inWidth) << 16) / inHeight);
	return (inWidth < 0 ? -tempSlope : tempSlope);
}

void _gfx_line_draw(int16_t inX0, int16_t inY0, int16_t inX1, int16_t inY1, gfx_color inColor) {
	gfx_color* tempBuffer = (gfx_color*)gfx_render_target->address;
	int32_t tempWidth = gfx_render_target->width;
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
		tempBuffer = &tempBuffer[tempDrawY * tempWidth];
		for(; tempDrawY < inY1; tempDrawY++, tempBuffer = &tempBuffer[tempWidth], tempDrawX += tempDx)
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
			tempBuffer[((tempDrawY >> 16) * tempWidth) + tempDrawX] = inColor;
	}
}

void _gfx_line_draw_clipped(int16_t inX0, int16_t inY0, int16_t inX1, int16_t inY1, gfx_color inColor) {
	gfx_color* tempBuffer = (gfx_color*)gfx_render_target->address;
	int32_t tempWidth  = gfx_render_target->width;
	int32_t tempHeight = gfx_render_target->height;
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
		int32_t tempDx = _gfx_slope((tempX[1] - tempX[0]), (inY1 - inY0));
		tempDrawY = inY0;
		tempDrawX = ((tempX[0] << 16) + 0x00008000);
		if(tempDrawY < 0) {
			tempDrawX -= (tempDrawY * tempDx);
			tempDrawY = 0;
		}
		if(inY1 > tempHeight)
			inY1 = tempHeight;
		tempBuffer = &tempBuffer[tempDrawY * tempWidth];
		if(tempDx >= 0) {
			for(; (tempDrawY < inY1) && (tempDrawX < 0); tempDrawY++, tempBuffer = &tempBuffer[tempWidth], tempDrawX += tempDx);
			for(; (tempDrawY < inY1) && (tempDrawX < (tempWidth << 16)); tempDrawY++, tempBuffer = &tempBuffer[tempWidth], tempDrawX += tempDx)
				tempBuffer[tempDrawX >> 16] = inColor;
		} else {
			for(; (tempDrawY < inY1) && (tempDrawX >= (tempWidth << 16)); tempDrawY++, tempBuffer = &tempBuffer[tempWidth], tempDrawX += tempDx);
			for(; (tempDrawY < inY1) && (tempDrawX >= 0); tempDrawY++, tempBuffer = &tempBuffer[tempWidth], tempDrawX += tempDx)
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
		int32_t tempDy = _gfx_slope((tempY[1] - tempY[0]), (inX1 - inX0));
		tempDrawX = inX0;
		tempDrawY = ((tempY[0] << 16) + 0x00008000);
		if(tempDrawX < 0) {
			tempDrawY -= (tempDrawX * tempDy);
			tempDrawX = 0;
		}
		if(inX1 > tempWidth)
			inX1 = tempWidth;
		if(tempDy >= 0) {
			for(; (tempDrawX < inX1) && (tempDrawY < 0); tempDrawX++, tempDrawY += tempDy);
			for(; (tempDrawX < inX1) && (tempDrawY < (tempHeight << 16)); tempDrawX++, tempDrawY += tempDy)
				tempBuffer[((tempDrawY >> 16) * tempWidth) + tempDrawX] = inColor;
		} else {
			for(; (tempDrawX < inX1) && (tempDrawY >= (tempHeight << 16)); tempDrawX++, tempDrawY += tempDy);
			for(; (tempDrawX < inX1) && (tempDrawY >= 0); tempDrawX++, tempDrawY += tempDy)
				tempBuffer[((tempDrawY >> 16) * tempWidth) + tempDrawX] = inColor;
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

// The part of an image that is on the screen. Returns false if there is none.
typedef struct {
	int32_t left, top, width, height;
} _gfx_area;

static bool _gfx_area_get(_gfx_area* outArea, int32_t inX, int32_t inY, int32_t inWidth, int32_t inHeight) {
	outArea->left   = MAX(-inX, 0);
	outArea->top    = MAX(-inY, 0);
	outArea->width  = (MIN(inWidth, (gfx_render_target->width - inX)) - outArea->left);
	outArea->height = (MIN(inHeight, (gfx_render_target->height - inY)) - outArea->top);
	return ((outArea->width > 0) && (outArea->height > 0));
}

void gfx_rect_fill_draw_alpha(int16_t inX, int16_t inY, int16_t inWidth, int16_t inHeight, gfx_color inColor, uint8_t inAlpha) {
	uint32_t tempLevel = _GFX_LEVEL(inAlpha);
	if(tempLevel == 32) {
		gfx_rect_fill_draw(inX, inY, inWidth, inHeight, inColor);
		return;
	}

	int32_t   tempX = MIN(inX, (inX + inWidth));
	int32_t   tempY = MIN(inY, (inY + inHeight));
	_gfx_area tempArea;
	if((tempLevel == 0) || !_gfx_area_get(&tempArea, tempX, tempY, ABS(inWidth), ABS(inHeight)))
		return;

	gfx_color* tempLine = &((gfx_color*)gfx_render_target->address)[((tempY + tempArea.top) * gfx_render_target->width) + (tempX + tempArea.left)];
	int32_t    tempNext = gfx_render_target->width; // To the next line, if there is one.
	for(; tempArea.height != 0; tempArea.height--, tempLine += tempNext) {
		if(tempArea.height == 1)
			tempNext = 0;
		_gfx_blend_fill(tempLine, inColor, tempArea.width, tempLevel, tempNext);
	}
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
	int32_t tempDx0, tempDx1, tempDx;
	bool    tempRight;
	if((((tempX[0] + 0x4000) | (tempX[1] + 0x4000) | (tempX[2] + 0x4000)) & ~0x7FFF) == 0) {
		tempRight = (((tempX[1] - tempX[0]) * tempHeight) > ((tempX[2] - tempX[0]) * tempHeight0));
		tempDx0   = (tempHeight0 > 0 ? (((tempX[1] - tempX[0]) << 16) / tempHeight0) : 0);
		tempDx1   = (tempHeight1 > 0 ? (((tempX[2] - tempX[1]) << 16) / tempHeight1) : 0);
		tempDx    = (tempHeight > 0 ? (((tempX[2] - tempX[0]) << 16) / tempHeight) : 0);
	} else { // The sides may be too wide for 32 bits.
		tempRight = (((int64_t)(tempX[1] - tempX[0]) * tempHeight) > ((int64_t)(tempX[2] - tempX[0]) * tempHeight0));
		tempDx0   = (tempHeight0 > 0 ? _gfx_slope((tempX[1] - tempX[0]), tempHeight0) : 0);
		tempDx1   = (tempHeight1 > 0 ? _gfx_slope((tempX[2] - tempX[1]), tempHeight1) : 0);
		tempDx    = (tempHeight > 0 ? _gfx_slope((tempX[2] - tempX[0]), tempHeight) : 0);
	}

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



// Returns how far a circle goes on each side of its center, inY lines away from it. inWidth is the same for the line before. The
// pixels of the circle are at most (inRadius + 0.5) away from its center.
static inline int32_t _gfx_circle_width(int32_t inRadius, int32_t inY, int32_t inWidth) {
	int32_t tempMax = ((inRadius * (inRadius + 1)) - (inY * inY));
	while((inWidth >= 0) && ((inWidth * inWidth) > tempMax))
		inWidth--;
	return inWidth;
}

void gfx_circle_draw(int16_t inX, int16_t inY, int16_t inRadius, gfx_color inColor) {
	int32_t tempY, tempNext;
	int32_t tempWidth = inRadius;

	if((inRadius >= 0) && (inX >= inRadius) && (inY >= inRadius) && ((inX + inRadius) < gfx_render_target->width)
			&& ((inY + inRadius) < gfx_render_target->height)) {
		// The circle is all on the screen: each pixel of one eighth of it also gives those of the seven others, without any check.
		int32_t    tempPitch = gfx_render_target->width;
		int32_t    tempLeft  = inRadius; // What _gfx_circle_width() calls tempMax, less the square of the width.
		gfx_color* tempDown  = &((gfx_color*)gfx_render_target->address)[(inY * tempPitch) + inX]; // tempY lines below the center.
		gfx_color* tempUp    = tempDown;                                                           // tempY lines above.
		gfx_color* tempLow   = &tempDown[inRadius * tempPitch];                                    // tempWidth lines below.
		gfx_color* tempHigh  = &tempDown[-inRadius * tempPitch];                                   // tempWidth lines above.
		for(tempY = 0; tempY <= tempWidth; tempY++, tempDown += tempPitch, tempUp -= tempPitch) {
			tempDown[tempWidth]  = inColor;
			tempDown[-tempWidth] = inColor;
			tempUp[tempWidth]    = inColor;
			tempUp[-tempWidth]   = inColor;
			tempLow[tempY]       = inColor;
			tempLow[-tempY]      = inColor;
			tempHigh[tempY]      = inColor;
			tempHigh[-tempY]     = inColor;
			tempLeft -= ((tempY * 2) + 1);
			if(tempLeft < 0) {
				tempLeft += ((tempWidth * 2) - 1);
				tempWidth--;
				tempLow  -= tempPitch;
				tempHigh += tempPitch;
			}
		}
		return;
	}

	for(tempY = 0; tempY <= inRadius; tempY++, tempWidth = tempNext) {
		// The edge is made of the end of the line, and of the pixels that go past the end of the next one.
		tempNext = _gfx_circle_width(inRadius, (tempY + 1), tempWidth);
		int32_t tempStart = MIN((tempNext + 1), tempWidth);
		_gfx_line_draw_h((inX - tempWidth), (inX - tempStart + 1), (inY - tempY), inColor);
		_gfx_line_draw_h((inX + tempStart), (inX + tempWidth + 1), (inY - tempY), inColor);
		_gfx_line_draw_h((inX - tempWidth), (inX - tempStart + 1), (inY + tempY), inColor);
		_gfx_line_draw_h((inX + tempStart), (inX + tempWidth + 1), (inY + tempY), inColor);
	}
}

void gfx_circle_fill_draw(int16_t inX, int16_t inY, int16_t inRadius, gfx_color inColor) {
	int32_t tempY;
	int32_t tempWidth = inRadius;
	for(tempY = 0; tempY <= inRadius; tempY++) {
		tempWidth = _gfx_circle_width(inRadius, tempY, tempWidth);
		_gfx_line_draw_h((inX - tempWidth), (inX + tempWidth + 1), (inY - tempY), inColor);
		_gfx_line_draw_h((inX - tempWidth), (inX + tempWidth + 1), (inY + tempY), inColor);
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

	__copy_16bit_image(tempDest, tempSrc, (tempWidth * (sizeof(gfx_color) >> 1)), tempHeight,
		(gfx_render_target->width * sizeof(gfx_color)), (inTexture->width * sizeof(gfx_color)));
}

void gfx_tex_draw_flip(int16_t inX, int16_t inY, gfx_texture* inTexture, uint8_t inFlip) {
	_gfx_area tempArea;
	if((inTexture == NULL) || !_gfx_area_get(&tempArea, inX, inY, inTexture->width, inTexture->height))
		return;

	gfx_color* tempDest      = &((gfx_color*)gfx_render_target->address)[((inY + tempArea.top) * gfx_render_target->width) + (inX + tempArea.left)];
	int32_t    tempSrcStride = inTexture->width;
	if(inFlip & GFX_FLIP_X)
		tempArea.left = (inTexture->width - (tempArea.left + tempArea.width));
	if(inFlip & GFX_FLIP_Y) {
		tempArea.top  = (inTexture->height - 1 - tempArea.top);
		tempSrcStride = -tempSrcStride;
	}

	gfx_color* tempSrc = &((gfx_color*)inTexture->address)[(tempArea.top * inTexture->width) + tempArea.left];
	int32_t    tempStride = gfx_render_target->width;
	for(; tempArea.height != 0; tempArea.height--, tempDest += tempStride, tempSrc += tempSrcStride) {
		if(tempArea.height == 1)
			tempStride = tempSrcStride = 0;
		__dcache_line_fetch(&tempSrc[tempSrcStride]);
		__dcache_line_fetch(&tempDest[tempStride]);
		if(inFlip & GFX_FLIP_X)
			_gfx_copy_reverse(tempDest, tempSrc, tempArea.width);
		else
			_gfx_copy(tempDest, tempSrc, tempArea.width);
		__dcache_line_fetch(&tempDest[tempStride + tempArea.width - 1]);
	}
}

void gfx_tex_draw_scaled(int16_t inX, int16_t inY, int16_t inWidth, int16_t inHeight, gfx_texture* inTexture) {
	int32_t   tempX      = MIN(inX, (inX + inWidth));
	int32_t   tempY      = MIN(inY, (inY + inHeight));
	int32_t   tempWidth  = ABS(inWidth);
	int32_t   tempHeight = ABS(inHeight);
	_gfx_area tempArea;
	if((inTexture == NULL) || !_gfx_area_get(&tempArea, tempX, tempY, tempWidth, tempHeight))
		return;

	// Steps in the texture from a pixel of the screen to the next one, as 16.16 fixed point, and position of the first one. Each
	// pixel takes the color that is at its middle.
	uint32_t tempStepX = (((uint32_t)inTexture->width << 16) / tempWidth);
	uint32_t tempStepY = (((uint32_t)inTexture->height << 16) / tempHeight);
	uint32_t tempPosX  = (((inWidth < 0 ? (tempWidth - 1 - tempArea.left) : tempArea.left) * tempStepX) + (tempStepX >> 1));
	uint32_t tempPosY  = (((inHeight < 0 ? (tempHeight - 1 - tempArea.top) : tempArea.top) * tempStepY) + (tempStepY >> 1));
	if(inWidth < 0)
		tempStepX = -tempStepX;
	if(inHeight < 0)
		tempStepY = -tempStepY;

	int32_t    tempLast   = -1;
	int32_t    tempStride = gfx_render_target->width;
	gfx_color* tempDest   = &((gfx_color*)gfx_render_target->address)[((tempY + tempArea.top) * tempStride) + (tempX + tempArea.left)];
	for(; tempArea.height != 0; tempArea.height--, tempDest += tempStride, tempPosY += tempStepY) {
		int32_t tempLine = (tempPosY >> 16);
		if(tempLine == tempLast) { // Same line of the texture as the one above.
			_gfx_copy(tempDest, (tempDest - tempStride), tempArea.width);
			continue;
		}
		tempLast = tempLine;

		const gfx_color* tempSrc = &((gfx_color*)inTexture->address)[tempLine * inTexture->width];
		gfx_color*       tempPtr = tempDest;
		gfx_color*       tempEnd = &tempDest[tempArea.width];
		uint32_t         tempPos = tempPosX;
		int32_t          tempNext = (tempArea.height > 1 ? tempStride : 0);
		for(; (tempEnd - tempPtr) >= 4; tempPtr += 4) {
			gfx_color a = tempSrc[tempPos >> 16];
			tempPos += tempStepX;
			gfx_color b = tempSrc[tempPos >> 16];
			tempPos += tempStepX;
			gfx_color c = tempSrc[tempPos >> 16];
			tempPos += tempStepX;
			gfx_color d = tempSrc[tempPos >> 16];
			tempPos += tempStepX;
			__dcache_line_fetch(&tempPtr[tempNext]);
			tempPtr[0] = a;
			tempPtr[1] = b;
			tempPtr[2] = c;
			tempPtr[3] = d;
		}
		for(; tempPtr != tempEnd; tempPos += tempStepX)
			*(tempPtr++) = tempSrc[tempPos >> 16];
	}
}

void gfx_tex_draw_alpha(int16_t inX, int16_t inY, gfx_texture* inTexture, uint8_t inAlpha) {
	uint32_t tempLevel = _GFX_LEVEL(inAlpha);
	if(tempLevel == 32) {
		gfx_tex_draw(inX, inY, inTexture);
		return;
	}

	_gfx_area tempArea;
	if((tempLevel == 0) || (inTexture == NULL) || !_gfx_area_get(&tempArea, inX, inY, inTexture->width, inTexture->height))
		return;

	gfx_color* tempDest = &((gfx_color*)gfx_render_target->address)[((inY + tempArea.top) * gfx_render_target->width) + (inX + tempArea.left)];
	gfx_color* tempSrc  = &((gfx_color*)inTexture->address)[(tempArea.top * inTexture->width) + tempArea.left];
	int32_t    tempDestNext = gfx_render_target->width; // To the next line, if there is one.
	int32_t    tempSrcNext  = inTexture->width;
	for(; tempArea.height != 0; tempArea.height--, tempDest += tempDestNext, tempSrc += tempSrcNext) {
		if(tempArea.height == 1)
			tempDestNext = tempSrcNext = 0;
		#ifdef SML_COLOR_32BIT
		_gfx_blend(tempDest, tempSrc, tempArea.width, tempLevel);
		#else
		__blend_rgb565(tempDest, tempSrc, tempArea.width, tempLevel, tempDestNext, tempSrcNext);
		#endif
	}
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

#ifndef SML_COLOR_32BIT
// Draws two pixels of a character, most often transparent.
static inline void _gfx_font_pair(gfx_color* outDest, uint32_t inPair, uint32_t inKeys, uint32_t inInvert, uint32_t inColor) {
	if(inPair != inKeys) {
		uint32_t tempPair = ((inPair ^ inInvert) | inColor);
		__store_16bit_unless(&outDest[0], tempPair, (inPair & 0xFFFF), (inKeys & 0xFFFF));
		__store_16bit_unless(&outDest[1], (tempPair >> 16), (inPair >> 16), (inKeys & 0xFFFF));
	}
}

// Draws a character, up to 8 pixels at a time. Its next line, and the one of the screen, are read from memory meanwhile.
static inline void _gfx_font_draw(gfx_color* outDest, const gfx_color* inSrc, int32_t inCols, int32_t inLines, int32_t inDestStride, int32_t inSrcStride, uint32_t inKey, uint32_t inInvert, uint32_t inColor) {
	uint32_t tempKeys = ((inKey << 16) | inKey);
	inColor |= (inColor << 16);
	for(; inLines != 0; inLines--, outDest += inDestStride, inSrc += inSrcStride) {
		gfx_color*       tempDest = outDest;
		const gfx_color* tempSrc  = inSrc;
		int32_t          i        = inCols;
		if(inLines == 1)
			inDestStride = inSrcStride = 0;
		__dcache_line_fetch(&tempSrc[inSrcStride]);
		if((uintptr_t)tempSrc & 2) {
			uint32_t a = *(tempSrc++);
			__store_16bit_unless(tempDest, ((a ^ inInvert) | inColor), a, inKey);
			tempDest++;
			i--;
		}
		for(; i >= 2; i -= 8, tempSrc += 8, tempDest += 8) {
			uint32_t a = __word_at(tempSrc, 0);
			uint32_t b = tempKeys;
			uint32_t c = tempKeys;
			uint32_t d = tempKeys;
			if(i >= 4) {
				b = __word_at(tempSrc, 1);
				if(i >= 6) {
					c = __word_at(tempSrc, 2);
					if(i >= 8)
						d = __word_at(tempSrc, 3);
				}
			}
			_gfx_font_pair(&tempDest[0], a, tempKeys, inInvert, inColor);
			_gfx_font_pair(&tempDest[2], b, tempKeys, inInvert, inColor);
			_gfx_font_pair(&tempDest[4], c, tempKeys, inInvert, inColor);
			_gfx_font_pair(&tempDest[6], d, tempKeys, inInvert, inColor);
		}
		__dcache_line_fetch(&outDest[inDestStride + inCols - 1]);
		if(i & 1) { // The last one: i may be negative here.
			uint32_t a = tempSrc[i - 1];
			__store_16bit_unless(&tempDest[i - 1], ((a ^ inInvert) | inColor), a, inKey);
		}
	}
}
#endif

void gfx_font_print(int16_t inX, int16_t inY, gfx_font* inFont, char* inString) {
	if((inFont == NULL) || (inString == NULL) || (inFont->texture == NULL))
		return;

	int32_t  tempStride = inFont->texture->width;
	int32_t  tempWidth  = (inFont->texture->width >> 4);
	int32_t  tempHeight = (inFont->texture->height >> 4);
	int32_t  tempX      = inX;
	int32_t  tempY      = inY;
	uint8_t* tempChar;

	gfx_color* tempTarget       = (gfx_color*)gfx_render_target->address;
	int32_t    tempTargetWidth  = gfx_render_target->width;
	int32_t    tempTargetHeight = gfx_render_target->height;
	gfx_color* tempFont         = (gfx_color*)inFont->texture->address;
	uint32_t   tempKey          = inFont->colorKey;
	// The inverse of the texture is mixed with the color, if there is one.
	uint32_t   tempInvert       = (inFont->colorize ? 0xFFFFFFFF : 0x00000000);
	uint32_t   tempColor        = (inFont->colorize ? inFont->fontColor : 0);
	#ifndef SML_COLOR_32BIT
	bool       tempApart        = __blocks_apart(tempTarget, (tempTargetWidth * tempTargetHeight * sizeof(gfx_color)),
		tempFont, (tempStride * inFont->texture->height * sizeof(gfx_color)));
	#endif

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
		int32_t tempCols  = (MIN(tempWidth, (tempTargetWidth - tempX)) - tempLeft);
		int32_t tempLines = (MIN(tempHeight, (tempTargetHeight - tempY)) - tempTop);
		if((tempCols > 0) && (tempLines > 0)) {
			gfx_color* tempDest = &tempTarget[((tempY + tempTop) * tempTargetWidth) + (tempX + tempLeft)];
			gfx_color* tempSrc  = &tempFont[((((*tempChar >> 4) * tempHeight) + tempTop) * tempStride) + ((*tempChar & 0x0F) * tempWidth) + tempLeft];
			int32_t    tempDestSkip = (tempTargetWidth - tempCols);
			int32_t    tempSrcSkip  = (tempStride - tempCols);
			#ifndef SML_COLOR_32BIT
			if(tempApart) {
				_gfx_font_draw(tempDest, tempSrc, tempCols, tempLines, tempTargetWidth, tempStride, tempKey, tempInvert, tempColor);
				tempLines = 0;
			}
			#endif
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
