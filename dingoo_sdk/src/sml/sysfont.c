#include <sml/sysfont.h>

#include <stdlib.h>
#include <string.h>

#include <dingoo/entry.h>
#include <dingoo/fsys.h>

#define MAX(x, y) ((x) > (y) ? (x) : (y))
#define MIN(x, y) ((x) < (y) ? (x) : (y))

// The console has these files in z:\system\font\. After a header of 64 bytes, which starts with "BF", come the characters in the
// order of their codes. Each line of a character starts with a new byte, and has one bit per pixel: the first pixel is the highest
// bit. In the fonts of one byte and in those of Japanese, two more bytes give the width of the character before its first line.
//
// The header tells the number of characters and their size, but it is wrong in five files: the program knows them by itself.
#define _SYSFONT_HEADER 64

typedef struct {
	uint16_t    page;
	const char* name[2]; // In 16 and in 20 points.
} _sysfont_file_t;

static const _sysfont_file_t _sysfont_files[] = {
	{    0, { "ASC_16x8.bmf",   "ASC_20x10.bmf"  } }, // The codes below 127, for all the pages.
	{ 1252, { "cp1252_16.bmf",  "cp1252_20.bmf"  } },
	{ 1250, { "cp1250_16.bmf",  "cp1250_20.bmf"  } },
	{ 1251, { "cp1251_16.bmf",  "cp1251_20.bmf"  } },
	{ 1253, { "cp1253_16.bmf",  "cp1253_20.bmf"  } },
	{ 1254, { "cp1254_16.bmf",  "cp1254_20.bmf"  } },
	{ 1256, { "cp1256_16.bmf",  "cp1256_20.bmf"  } },
	{  932, { "cp932_16.bmf",   "cp932_20.bmf"   } },
	{  936, { "GBK_16x16.bmf",  "GBK_20x20.bmf"  } },
	{  949, { "cp949_16.bmf",   "cp949_20.bmf"   } },
	{  950, { "BIG5_16x16.bmf", "BIG5_20x20.bmf" } }
};
#define _SYSFONT_COUNT (sizeof(_sysfont_files) / sizeof(_sysfont_files[0]))

// Characters in memory, which all take the same number of bytes.
typedef struct {
	uint8_t* data;
	uint16_t size;  // Bytes for each character, its width included.
	uint8_t  pitch; // Bytes for each line of a character.
	uint8_t  width; // Pixels in each line, or 0 when each character has its own width.
} _sysfont_set_t;

// What is needed to keep the last characters of two bytes that were read. Those whose ranks end with the same byte make a list, as
// there is no time to look at all of them. Number 0 is not used: it ends the lists.
#define _SYSFONT_KEPT 256
#define _SYSFONT_NONE 0xFFFF
typedef struct {
	FSYS_FILE* file;
	uint8_t    last; // The one which was read last. They take the place of each other in turn.
	uint8_t    first[_SYSFONT_KEPT];
	uint8_t    next[_SYSFONT_KEPT];
	uint16_t   rank[_SYSFONT_KEPT];
} _sysfont_cache_t;

struct sysfont {
	uint16_t          page;
	uint16_t          height;
	_sysfont_set_t    ascii;
	_sysfont_set_t    others;
	_sysfont_cache_t* cache; // NULL for the pages of one byte, whose characters are all in memory.
};

// A character of a text.
typedef struct {
	const uint8_t* data;  // NULL if there is nothing to draw.
	uint32_t       pitch;
	int32_t        width;
} _sysfont_char_t;



// Reads a part of a font. fsys_feof() must not be used: it gives any value for the z drive, whose files it does not know.
static bool _sysfont_read(FSYS_FILE* inFile, uint32_t inOffset, void* outData, uint32_t inSize) {
	return ((fsys_fseek(inFile, inOffset, FSYS_SEEK_SET) >= 0) && (fsys_fread(outData, 1, inSize, inFile) == (int)inSize));
}

// The z drive belongs to the firmware, which has everything it needs there. Some modified firmwares have their fonts on the a drive.
static FSYS_FILE* _sysfont_file_open(const char* inName) {
	static const char tempDrives[2] = { 'z', 'a' };
	char     tempPath[32] = "z:\\system\\font\\";
	uint32_t i;
	strcat(tempPath, inName);
	for(i = 0; i < sizeof(tempDrives); i++) {
		tempPath[0] = tempDrives[i];
		FSYS_FILE* tempFile = fsys_fopen(tempPath, "rb");
		if((tempFile == NULL) || (tempFile == (FSYS_FILE*)-1))
			continue;
		char tempStart[2];
		if(_sysfont_read(tempFile, 0, tempStart, 2) && (tempStart[0] == 'B') && (tempStart[1] == 'F'))
			return tempFile;
		fsys_fclose(tempFile);
	}
	return NULL;
}

static bool _sysfont_load(const char* inName, void* outData, uint32_t inSize) {
	FSYS_FILE* tempFile = _sysfont_file_open(inName);
	if(tempFile == NULL)
		return false;
	bool tempDone = _sysfont_read(tempFile, _SYSFONT_HEADER, outData, inSize);
	fsys_fclose(tempFile);
	return tempDone;
}

// Code page of the language of the console. The firmware does not tell it, but it uses it here, as for the names of files: these two
// bytes, which are one or two characters, begin with a different one in each page.
static uint16_t _sysfont_page_current(void) {
	switch(*(const uint16_t*)__to_unicode_le("\xD0\xA1")) {
		case 0xFF90: return 932;
		case 0x5C0F: return 936;
		case 0x9B3C: return 949;
		case 0x82E4: return 950;
		case 0x0110: return 1250;
		case 0x0420: return 1251;
		default:     return 1252;
	}
}

// Gives the size of the characters of a set, and the number of bytes that inCount of them take.
static uint32_t _sysfont_set_init(_sysfont_set_t* outSet, uint32_t inCount, uint32_t inWidth, uint32_t inHeight, bool inOwnWidth) {
	outSet->pitch = ((inWidth + 7) >> 3);
	outSet->size  = ((outSet->pitch * inHeight) + (inOwnWidth ? 2 : 0));
	outSet->width = (inOwnWidth ? 0 : inWidth);
	return (inCount * outSet->size);
}

sysfont* sysfont_open(uint16_t inPage, uint16_t inHeight) {
	if((inHeight != 16) && (inHeight != 20))
		return NULL;
	if(inPage == 0)
		inPage = _sysfont_page_current();
	const _sysfont_file_t* tempInfo = &_sysfont_files[1];
	while(tempInfo->page != inPage) {
		if(++tempInfo == &_sysfont_files[_SYSFONT_COUNT])
			return NULL;
	}

	// The font is a single block of memory.
	sysfont  tempFont;
	bool     tempKeep   = (inPage < 1000);
	uint32_t tempCache  = (tempKeep ? sizeof(_sysfont_cache_t) : 0);
	uint32_t tempAscii  = _sysfont_set_init(&tempFont.ascii, 127, (inHeight >> 1), inHeight, false);
	uint32_t tempOthers = _sysfont_set_init(&tempFont.others, (tempKeep ? _SYSFONT_KEPT : 128), inHeight, inHeight, (!tempKeep || (inPage == 932)));
	sysfont* outFont    = (sysfont*)malloc(sizeof(sysfont) + tempCache + tempAscii + tempOthers);
	if(outFont == NULL)
		return NULL;
	tempFont.page        = inPage;
	tempFont.height      = inHeight;
	tempFont.cache       = (tempKeep ? (_sysfont_cache_t*)&outFont[1] : NULL);
	tempFont.ascii.data  = ((uint8_t*)&outFont[1] + tempCache);
	tempFont.others.data = (tempFont.ascii.data + tempAscii);
	*outFont = tempFont;

	uint32_t tempSize = (inHeight == 20);
	if(_sysfont_load(_sysfont_files[0].name[tempSize], tempFont.ascii.data, tempAscii)) {
		if(!tempKeep) {
			if(_sysfont_load(tempInfo->name[tempSize], tempFont.others.data, tempOthers))
				return outFont;
		} else {
			memset(tempFont.cache, 0, sizeof(_sysfont_cache_t));
			memset(tempFont.cache->rank, 0xFF, sizeof(tempFont.cache->rank)); // _SYSFONT_NONE
			tempFont.cache->file = _sysfont_file_open(tempInfo->name[tempSize]);
			if(tempFont.cache->file != NULL)
				return outFont;
		}
	}
	free(outFont);
	return NULL;
}

void sysfont_close(sysfont* inFont) {
	if(inFont == NULL)
		return;
	if(inFont->cache != NULL)
		fsys_fclose(inFont->cache->file);
	free(inFont);
}

uint16_t sysfont_page(const sysfont* inFont) {
	return (inFont != NULL ? inFont->page : 0);
}

uint16_t sysfont_height(const sysfont* inFont) {
	return (inFont != NULL ? inFont->height : 0);
}



// Gives the place of a character of two bytes in its font, or -1 if there is no such character. inLead is 0x80 at least.
static int32_t _sysfont_rank(uint32_t inPage, uint32_t inLead, uint32_t inTrail) {
	if((inTrail < 0x40) || (inTrail == 0xFF) || (inLead == 0x80) || (inLead == 0xFF))
		return -1;
	switch(inPage) {
		case 936:
			return (inTrail == 0x7F ? -1 : (int32_t)(((inLead - 0x81) * 190) + (inTrail - (inTrail < 0x7F ? 0x40 : 0x41))));
		case 949:
			return (((inLead - 0x81) * 192) + (inTrail - 0x40));
		case 950:
			if((inLead < 0xA1) || (inLead > 0xF9) || ((inTrail > 0x7E) && (inTrail < 0xA1)))
				return -1;
			return (((inLead - 0xA1) * 157) + (inTrail - (inTrail < 0x7F ? 0x40 : 0x62)));
		default:
			if((inLead == 0xA0) || (inLead > 0xFC))
				return -1;
			return (((inLead - (inLead < 0xA0 ? 0x81 : 0xC1)) * 192) + (inTrail - 0x40));
	}
}

// Gives a character of two bytes, which is read from the console if it is not one of the last ones.
static const uint8_t* _sysfont_cache_get(sysfont* inFont, uint32_t inRank) {
	_sysfont_cache_t* tempCache = inFont->cache;
	uint32_t          tempSize  = inFont->others.size;
	uint8_t*          tempFirst = &tempCache->first[inRank & 0xFF];
	uint32_t          i;
	for(i = *tempFirst; i != 0; i = tempCache->next[i]) {
		if(tempCache->rank[i] == inRank)
			return &inFont->others.data[i * tempSize];
	}

	i = (tempCache->last == (_SYSFONT_KEPT - 1) ? 1 : (tempCache->last + 1));
	tempCache->last = i;
	if(tempCache->rank[i] != _SYSFONT_NONE) {
		// The character that was here is the oldest one, so it is the last of its list.
		uint8_t* tempLink = &tempCache->first[tempCache->rank[i] & 0xFF];
		while(*tempLink != i)
			tempLink = &tempCache->next[*tempLink];
		*tempLink = 0;
		tempCache->rank[i] = _SYSFONT_NONE;
	}
	uint8_t* tempData = &inFont->others.data[i * tempSize];
	if(!_sysfont_read(tempCache->file, (_SYSFONT_HEADER + (inRank * tempSize)), tempData, tempSize))
		return NULL;
	tempCache->rank[i] = inRank;
	tempCache->next[i] = *tempFirst;
	*tempFirst         = i;
	return tempData;
}

// Second byte of the large katakana which are the same as the small ones, of codes 0xA1 to 0xDF in the Japanese page: the font has
// only blanks for these.
static const uint8_t _sysfont_katakana[63] = {
	0x42, 0x75, 0x76, 0x41, 0x45, 0x92, 0x40, 0x42, 0x44, 0x46, 0x48, 0x83, 0x85, 0x87, 0x62, 0x5B,
	0x41, 0x43, 0x45, 0x47, 0x49, 0x4A, 0x4C, 0x4E, 0x50, 0x52, 0x54, 0x56, 0x58, 0x5A, 0x5C, 0x5E,
	0x60, 0x63, 0x65, 0x67, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x71, 0x74, 0x77, 0x7A, 0x7D, 0x7E,
	0x80, 0x81, 0x82, 0x84, 0x86, 0x88, 0x89, 0x8A, 0x8B, 0x8C, 0x8D, 0x8F, 0x93, 0x4A, 0x4B
};

// Gives the character of two bytes which starts with inLead, whose next byte is at *ioText. Nothing is taken there if there is none.
static const uint8_t* _sysfont_wide_get(sysfont* inFont, uint32_t inLead, const uint8_t** ioText) {
	uint32_t tempTrail = **ioText;
	bool     tempSmall = ((inFont->page == 932) && (inLead > 0xA0) && (inLead < 0xE0));
	if(tempSmall) {
		tempTrail = _sysfont_katakana[inLead - 0xA1];
		inLead    = ((inLead < 0xA6) || (inLead == 0xB0) || (inLead > 0xDD) ? 0x81 : 0x83);
	}
	int32_t tempRank = _sysfont_rank(inFont->page, inLead, tempTrail);
	if(tempRank < 0)
		return NULL;
	if(!tempSmall)
		(*ioText)++;
	return _sysfont_cache_get(inFont, tempRank);
}

// Gives the next character of a text, which must not be at its end, and returns what follows it.
static const uint8_t* _sysfont_next(sysfont* inFont, const uint8_t* inText, _sysfont_char_t* outChar) {
	const _sysfont_set_t* tempSet  = &inFont->ascii;
	const uint8_t*        tempData = NULL;
	uint32_t              tempCode = *(inText++);

	if(tempCode < 0x7F) {
		if(tempCode != '\t')
			tempData = &tempSet->data[tempCode * tempSet->size];
	} else if(tempCode != 0x7F) {
		tempSet  = &inFont->others;
		tempData = (inFont->cache != NULL ? _sysfont_wide_get(inFont, tempCode, &inText) : &tempSet->data[(tempCode & 0x7F) * tempSet->size]);
	}

	outChar->data  = tempData;
	outChar->pitch = tempSet->pitch;
	outChar->width = tempSet->width;
	if(tempData == NULL) {
		// A character that the font does not have leaves a blank.
		outChar->width = (tempCode == '\t' ? (inFont->height << 1) : (inFont->height >> 1));
	} else if(outChar->width == 0) {
		outChar->width = MIN(tempData[0], (tempSet->pitch << 3));
		outChar->data  = &tempData[2];
	}
	return inText;
}



uint32_t sysfont_width(sysfont* inFont, const char* inString) {
	if((inFont == NULL) || (inString == NULL))
		return 0;
	const uint8_t*  tempText = (const uint8_t*)inString;
	uint32_t        tempCur  = 0;
	uint32_t        tempMax  = 0;
	_sysfont_char_t tempChar;
	while(*tempText != '\0') {
		if((*tempText == '\n') || (*tempText == '\r')) {
			tempCur = 0;
			tempText++;
			continue;
		}
		tempText = _sysfont_next(inFont, tempText, &tempChar);
		tempCur += tempChar.width;
		tempMax  = MAX(tempMax, tempCur);
	}
	return tempMax;
}

// Draws a line of a character: a pixel for each bit that is set, from the highest one to the lowest one.
static inline void _sysfont_line_draw(gfx_color* outDest, uint32_t inBits, gfx_color inColor) {
	while(inBits != 0) {
		uint32_t tempNext = __builtin_clz(inBits);
		inBits ^= (0x80000000 >> tempNext);
		outDest[tempNext] = inColor;
	}
}

// Draws the lines of a character, without the pixels that inMask takes away, nor the inLeft first ones: outDest is where the next one goes.
static inline void _sysfont_char_draw(gfx_color* outDest, int32_t inDestPitch, const uint8_t* inSrc, uint32_t inSrcPitch, int32_t inLines, uint32_t inMask, uint32_t inLeft, gfx_color inColor) {
	#define _sysfont_lines(inBits) \
		for(; inLines != 0; inLines--, outDest = (gfx_color*)((uint8_t*)outDest + inDestPitch), inSrc += inSrcPitch) \
			_sysfont_line_draw(outDest, (((inBits) & inMask) << inLeft), inColor)
	if(inSrcPitch == 1)
		_sysfont_lines((uint32_t)inSrc[0] << 24);
	else if(inSrcPitch == 2)
		_sysfont_lines(((uint32_t)inSrc[0] << 24) | (inSrc[1] << 16));
	else
		_sysfont_lines(((uint32_t)inSrc[0] << 24) | (inSrc[1] << 16) | (inSrc[2] << 8));
	#undef _sysfont_lines
}

int32_t sysfont_draw(gfx_color* outDest, int32_t inDestPitch, int32_t inDestWidth, int32_t inDestHeight, int32_t inX, int32_t inY, sysfont* inFont, const char* inString, gfx_color inColor) {
	if((inFont == NULL) || (inString == NULL))
		return inX;

	const uint8_t* tempText = (const uint8_t*)inString;
	int32_t        tempX    = inX;
	while(*tempText != '\0') {
		if((*tempText == '\n') || (*tempText == '\r')) {
			tempX = inX;
			if(*(tempText++) == '\n')
				inY += inFont->height;
			continue;
		}

		// Lines of the characters that are in the image.
		int32_t tempTop   = MAX(-inY, 0);
		int32_t tempLines = (MIN(inFont->height, (inDestHeight - inY)) - tempTop);
		if((tempLines <= 0) || (tempX >= inDestWidth)) {
			tempText++;
			continue;
		}

		_sysfont_char_t tempChar;
		tempText = _sysfont_next(inFont, tempText, &tempChar);
		int32_t tempLeft  = MAX(-tempX, 0);
		int32_t tempRight = MIN(tempChar.width, (inDestWidth - tempX));
		if((tempChar.data != NULL) && (tempRight > tempLeft)) {
			gfx_color* tempDest = ((gfx_color*)((uint8_t*)outDest + ((inY + tempTop) * inDestPitch)) + (tempX + tempLeft));
			_sysfont_char_draw(tempDest, inDestPitch, &tempChar.data[tempTop * tempChar.pitch], tempChar.pitch, tempLines,
				(0xFFFFFFFF << (32 - tempRight)), tempLeft, inColor);
		}
		tempX += tempChar.width;
	}
	return tempX;
}

int32_t sysfont_print(int16_t inX, int16_t inY, sysfont* inFont, const char* inString, gfx_color inColor) {
	return sysfont_draw((gfx_color*)gfx_render_target->address, (gfx_render_target->width * sizeof(gfx_color)), gfx_render_target->width,
		gfx_render_target->height, inX, inY, inFont, inString, inColor);
}
