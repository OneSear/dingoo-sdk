#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>
#include <dingoo/cache.h>
#include <dingoo/fastmem.h>



typedef fastmem_word_t _word_t;

#ifdef MPU_JZ4740
// The usual names belong to the firmware: entry_point.c makes them lead to these functions.
extern void* _memcpy(void* outDest, const void* inSrc, size_t inLength);
extern void* _memset(void* outDest, int inValue, size_t inLength);
#define memcpy _memcpy
#define memset _memset
#endif

// Length of a string, or inMax if it is longer.
static inline size_t _length(const char* inStr, size_t inMax) {
	const char* tempEnd = (const char*)memchr(inStr, '\0', inMax);
	return (tempEnd != NULL ? (size_t)(tempEnd - inStr) : inMax);
}



#ifndef __mips__ // Those of mips32_string.S are quicker.
size_t strlen(const char* inStr) {
	const char* tempPtr;
	for(tempPtr = inStr; (uintptr_t)tempPtr & 3; tempPtr++) {
		if(*tempPtr == '\0')
			return (tempPtr - inStr);
	}
	// Look for the word that holds the end of the string, then for the end itself.
	uint32_t tempWord;
	do {
		tempWord = *(const _word_t*)tempPtr;
		tempPtr += 4;
	} while(((tempWord - 0x01010101) & ~tempWord & 0x80808080) == 0);
	for(tempPtr -= 4; *tempPtr != '\0'; tempPtr++);
	return (tempPtr - inStr);
}



char* strchr(const char* inStr, int inChar) {
	if(inStr == NULL)
		return NULL;
	char tempChar = (char)inChar;
	if(tempChar == '\0')
		return (char*)&inStr[strlen(inStr)];
	uintptr_t i;
	for(i = 0; inStr[i] != '\0'; i++) {
		if(inStr[i] == tempChar)
			return (char*)&inStr[i];
	}
	return NULL;
}
#endif

char* strrchr(const char* inStr, int inChar) {
	if(inStr == NULL)
		return NULL;
	char tempChar = (char)inChar;
	if(tempChar == '\0')
		return (char*)&inStr[strlen(inStr)];
	const char* tempOut = NULL;
	char        tempRead;
	for(; (tempRead = *inStr) != '\0'; inStr++) {
		if(tempRead == tempChar)
			tempOut = inStr;
	}
	return (char*)tempOut;
}

char* strstr(const char* inStr, const char* inFind) {
	if((inStr == NULL) || (inFind == NULL))
		return NULL;
	if(inFind[0] == '\0')
		return (char*)inStr;
	uintptr_t i, j;
	for(i = 0; inStr[i] != '\0'; i++) {
		if(inStr[i] == inFind[0]) {
			for(j = 0; inStr[i + j] == inFind[j]; j++) {
				if(inFind[j + 1] == '\0')
					return (char*)&inStr[i];
			}
		}
	}
	return NULL;
}



#ifndef __mips__
char* strcpy(char* outDest, const char* inSrc) {
	if((outDest == NULL) || (inSrc == NULL))
		return NULL;
	size_t i;
	for(i = 0; inSrc[i] != '\0'; i++)
		outDest[i] = inSrc[i];
	outDest[i] = '\0';
	return outDest;
}
#endif

char* strncpy(char* outDest, const char* inSrc, size_t inLength) {
	if((outDest == NULL) || (inSrc == NULL))
		return NULL;
	size_t tempLen = _length(inSrc, inLength);
	memcpy(outDest, inSrc, tempLen);
	memset(&outDest[tempLen], 0, (inLength - tempLen));
	return outDest;
}

char* strdup(const char* inStr) {
	if(inStr == NULL)
		return NULL;
	int tempLen = strlen(inStr) + 1;
	char* tempOut = (char*)malloc(tempLen);
	if(tempOut != NULL)
		memcpy(tempOut, inStr, tempLen);
	return tempOut;
}



char* strcat(char* outDest, const char* inSrc) {
	if((outDest == NULL) || (inSrc == NULL))
		return outDest;
	strcpy(&outDest[strlen(outDest)], inSrc);
	return outDest;
}



#ifndef __mips__
int _strcmp(const char* inStr0, const char* inStr1) {
	if(inStr0 == NULL) {
		if(inStr1 == NULL)
			return 0;
		return -((unsigned char)inStr1[0]);
	}
	if(inStr1 == NULL)
		return (unsigned char)inStr0[0];
	uintptr_t i;
	for(i = 0; (inStr0[i] == inStr1[i]); i++) {
		if(inStr0[i] == '\0')
			return 0;
	}
	return ((unsigned char)inStr0[i] - (unsigned char)inStr1[i]);
}

// The functions that are "weak" in the SDK came late: an application that already has its own keeps it.
int strcmp(const char* inStr0, const char* inStr1) __attribute__((weak, alias("_strcmp")));
#endif

// The order of the letters is that of their codes, as in the "C" locale.
__attribute__((weak)) int strcoll(const char* inStr0, const char* inStr1) {
	return strcmp(inStr0, inStr1);
}

__attribute__((weak)) size_t strxfrm(char* outDest, const char* inSrc, size_t inLength) {
	size_t tempLen = strlen(inSrc);
	if(tempLen < inLength)
		memcpy(outDest, inSrc, (tempLen + 1));
	return tempLen;
}

int strncmp(const char* inStr0, const char* inStr1, size_t inLength) {
	if(inStr0 == NULL) {
		if(inStr1 == NULL)
			return 0;
		return -((unsigned char)inStr1[0]);
	}
	if(inStr1 == NULL)
		return (unsigned char)inStr0[0];
	for(; inLength != 0; inLength--) {
		int tempChar0 = (unsigned char)*(inStr0++);
		int tempChar1 = (unsigned char)*(inStr1++);
		if(tempChar0 != tempChar1)
			return (tempChar0 - tempChar1);
		if(tempChar0 == '\0')
			return 0;
	}
	return 0;
}

// Compares at most inLength characters. Only the letters without an accent have two cases.
static inline int _compare_letters(const char* inStr0, const char* inStr1, size_t inLength) {
	for(; inLength != 0; inLength--) {
		unsigned int tempChar0 = (unsigned char)*(inStr0++);
		unsigned int tempChar1 = (unsigned char)*(inStr1++);
		if(tempChar0 != tempChar1) {
			if((tempChar0 - 'A') < 26)
				tempChar0 += ('a' - 'A');
			if((tempChar1 - 'A') < 26)
				tempChar1 += ('a' - 'A');
			if(tempChar0 != tempChar1)
				return (int)(tempChar0 - tempChar1);
		}
		if(tempChar0 == '\0')
			break;
	}
	return 0;
}

int _stricmp(const char* inStr0, const char* inStr1) {
	return _compare_letters(inStr0, inStr1, SIZE_MAX);
}

int _strnicmp(const char* inStr0, const char* inStr1, size_t inLength) {
	return _compare_letters(inStr0, inStr1, inLength);
}

char* strncat(char* outDest, const char* inSrc, size_t inLength) {
	char*  tempDest = &outDest[strlen(outDest)];
	size_t tempLen  = _length(inSrc, inLength);
	memcpy(tempDest, inSrc, tempLen);
	tempDest[tempLen] = '\0';
	return outDest;
}

size_t strspn(const char *s1, const char *s2)
{
  const char *p = s1, *spanp;
  char c, sc;

cont:
  c = *p++;
  for (spanp = s2; (sc = *spanp++) != 0;)
    if (sc == c)
      goto cont;
  return (p - 1 - s1);
}


size_t strcspn(const char *s1, const char *s2)
{
  const char *p, *spanp;
  char c, sc;

  for (p = s1;;)
  {
    c = *p++;
    spanp = s2;
    do {
      if ((sc = *spanp++) == c)
	return p - 1 - s1;
    } while (sc != 0);
  }
}

char *strpbrk(const char *s1, const char *s2)
{
  const char *scanp;
  int c, sc;

  while ((c = *s1++) != 0)
  {
    for (scanp = s2; (sc = *scanp++) != 0;)
      if (sc == c)
    return (char*) s1 - 1;
  }
  return 0;
}

#ifndef __mips__
void* memchr(const void* inPtr, int inChar, size_t inLength) {
	if(inPtr == NULL)
		return NULL;
	unsigned char tempChar = (unsigned char)inChar;
	unsigned char* tempPtr = (unsigned char*)inPtr;
	uintptr_t i;
	for(i = 0; i < inLength; i++) {
		if(tempPtr[i] == tempChar)
			return &tempPtr[i];
	}
	return NULL;
}

// Copies 32 bytes to an address that is a multiple of 4, from another one or from any address.
static inline void _copy_32(uint8_t* outDest, const uint8_t* inSrc) {
	uint32_t a = __word_at(inSrc, 0);
	uint32_t b = __word_at(inSrc, 1);
	uint32_t c = __word_at(inSrc, 2);
	uint32_t d = __word_at(inSrc, 3);
	uint32_t e = __word_at(inSrc, 4);
	uint32_t f = __word_at(inSrc, 5);
	uint32_t g = __word_at(inSrc, 6);
	uint32_t h = __word_at(inSrc, 7);
	__word_at(outDest, 0) = a;
	__word_at(outDest, 1) = b;
	__word_at(outDest, 2) = c;
	__word_at(outDest, 3) = d;
	__word_at(outDest, 4) = e;
	__word_at(outDest, 5) = f;
	__word_at(outDest, 6) = g;
	__word_at(outDest, 7) = h;
}

static inline void _copy_32_unaligned(uint8_t* outDest, const uint8_t* inSrc) {
	uint32_t a, b, c, d, e, f, g, h;
	__read_4_words(inSrc, a, b, c, d);
	__read_4_words(&inSrc[16], e, f, g, h);
	__word_at(outDest, 0) = a;
	__word_at(outDest, 1) = b;
	__word_at(outDest, 2) = c;
	__word_at(outDest, 3) = d;
	__word_at(outDest, 4) = e;
	__word_at(outDest, 5) = f;
	__word_at(outDest, 6) = g;
	__word_at(outDest, 7) = h;
}

// Copies the first 16 bytes, or the last ones, whatever the addresses.
static inline void _copy_16_anywhere(uint8_t* outDest, const uint8_t* inSrc) {
	uint32_t a, b, c, d;
	__read_4_words(inSrc, a, b, c, d);
	__word_anywhere(outDest, 0) = a;
	__word_anywhere(outDest, 1) = b;
	__word_anywhere(outDest, 2) = c;
	__word_anywhere(outDest, 3) = d;
}

void* memcpy(void* outDest, const void* inSrc, size_t inLength) {
	if((outDest == NULL) || (inSrc == NULL))
		return NULL;

	uint8_t*       tempDest = (uint8_t*)outDest;
	const uint8_t* tempSrc  = (const uint8_t*)inSrc;
	uint32_t a, b, c, d;
	if(inLength < 16) {
		// The first bytes and the last ones, which may be partly the same. They are all read before any is written.
		if(inLength >= 8) {
			const uint8_t* tempLast = &tempSrc[inLength - 8];
			__read_2_words(tempSrc, a, b);
			__read_2_words(tempLast, c, d);
			__word_anywhere(tempDest, 0) = a;
			__word_anywhere(tempDest, 1) = b;
			__word_anywhere(&tempDest[inLength - 8], 0) = c;
			__word_anywhere(&tempDest[inLength - 8], 1) = d;
		} else if(inLength >= 4) {
			a = __word_anywhere(tempSrc, 0);
			b = __word_anywhere(&tempSrc[inLength - 4], 0);
			__word_anywhere(tempDest, 0) = a;
			__word_anywhere(&tempDest[inLength - 4], 0) = b;
		} else if(inLength != 0) {
			a = tempSrc[0];
			b = tempSrc[inLength >> 1];
			c = tempSrc[inLength - 1];
			tempDest[0] = a;
			tempDest[inLength >> 1] = b;
			tempDest[inLength - 1] = c;
		}
		return outDest;
	}

	// The copy always goes forwards: memmove() relies on it.
	uintptr_t tempDistance = ((uintptr_t)tempSrc - (uintptr_t)tempDest);
	if((((uintptr_t)tempDest | (uintptr_t)tempSrc) & 3) == 0) {
		// A line must not be reserved while it still holds bytes to be copied.
		if((inLength >= DCACHE_PREPARE_MIN) && (tempDistance >= DCACHE_LINE_SIZE)) {
			for(; (uintptr_t)tempDest & (DCACHE_LINE_SIZE - 1); inLength -= 4, tempDest += 4, tempSrc += 4)
				__word_at(tempDest, 0) = __word_at(tempSrc, 0);
			for(; inLength >= (DCACHE_FETCH_AHEAD + 32); inLength -= 32, tempDest += 32, tempSrc += 32) {
				__dcache_line_fetch(&tempSrc[DCACHE_FETCH_AHEAD]);
				__dcache_line_prepare(tempDest);
				_copy_32(tempDest, tempSrc);
			}
			for(; inLength >= 32; inLength -= 32, tempDest += 32, tempSrc += 32) {
				__dcache_line_prepare(tempDest);
				_copy_32(tempDest, tempSrc);
			}
		}
		for(; inLength >= 32; inLength -= 32, tempDest += 32, tempSrc += 32)
			_copy_32(tempDest, tempSrc);
		if(inLength >= 16) {
			a = __word_at(tempSrc, 0);
			b = __word_at(tempSrc, 1);
			c = __word_at(tempSrc, 2);
			d = __word_at(tempSrc, 3);
			__word_at(tempDest, 0) = a;
			__word_at(tempDest, 1) = b;
			__word_at(tempDest, 2) = c;
			__word_at(tempDest, 3) = d;
			tempDest += 16;
			tempSrc  += 16;
			inLength -= 16;
		}
		if(inLength >= 8) {
			a = __word_at(tempSrc, 0);
			b = __word_at(tempSrc, 1);
			__word_at(tempDest, 0) = a;
			__word_at(tempDest, 1) = b;
			tempDest += 8;
			tempSrc  += 8;
			inLength -= 8;
		}
		if(inLength >= 4)
			__word_at(tempDest, 0) = __word_at(tempSrc, 0);
		if((inLength & 3) != 0)
			__word_anywhere(&tempDest[inLength - 4], 0) = __word_anywhere(&tempSrc[inLength - 4], 0);
		return outDest;
	} else if(tempDistance >= 16) {
		// The first 16 bytes, up to 3 of which are written twice in order to go on from an address that is a multiple of 4.
		uintptr_t tempCount = (16 - ((uintptr_t)tempDest & 3));
		_copy_16_anywhere(tempDest, tempSrc);
		tempDest += tempCount;
		tempSrc  += tempCount;
		inLength -= tempCount;
		if((inLength >= DCACHE_PREPARE_MIN) && (tempDistance >= DCACHE_LINE_SIZE)) {
			for(; (uintptr_t)tempDest & (DCACHE_LINE_SIZE - 1); inLength -= 4, tempDest += 4, tempSrc += 4)
				__word_at(tempDest, 0) = __word_anywhere(tempSrc, 0);
			for(; inLength >= (DCACHE_FETCH_AHEAD + 32); inLength -= 32, tempDest += 32, tempSrc += 32) {
				__dcache_line_fetch(&tempSrc[DCACHE_FETCH_AHEAD]);
				__dcache_line_prepare(tempDest);
				_copy_32_unaligned(tempDest, tempSrc);
			}
			for(; inLength >= 32; inLength -= 32, tempDest += 32, tempSrc += 32) {
				__dcache_line_prepare(tempDest);
				_copy_32_unaligned(tempDest, tempSrc);
			}
		}
		for(; inLength >= 32; inLength -= 32, tempDest += 32, tempSrc += 32)
			_copy_32_unaligned(tempDest, tempSrc);
		if(inLength > 16) {
			_copy_16_anywhere(tempDest, tempSrc);
		}
		if(inLength != 0)
			_copy_16_anywhere(&tempDest[inLength - 16], &tempSrc[inLength - 16]);
		return outDest;
	} else {
		// Both buffers overlap: the end of a word would be read after it has been written.
		for(; (uintptr_t)tempDest & 3; inLength--)
			*(tempDest++) = *(tempSrc++);
		for(; inLength >= 4; inLength -= 4, tempDest += 4, tempSrc += 4)
			__word_at(tempDest, 0) = __word_anywhere(tempSrc, 0);
	}
	for(; inLength != 0; inLength--)
		*(tempDest++) = *(tempSrc++);

	return outDest;
}
#endif

void* memmove(void* outDest, const void* inSrc, size_t inLength) {
	if((uintptr_t)outDest < (uintptr_t)inSrc)
		return memcpy(outDest, inSrc, inLength);
	if((uintptr_t)outDest >= ((uintptr_t)inSrc + inLength))
		return memcpy(outDest, inSrc, inLength);

	uint8_t*       tempDest = (uint8_t*)outDest + inLength;
	const uint8_t* tempSrc  = (const uint8_t*)inSrc + inLength;
	if(inLength >= 12) {
		for(; (uintptr_t)tempDest & 3; inLength--)
			*(--tempDest) = *(--tempSrc);

		_word_t* tempDest32 = (_word_t*)tempDest;
		if(((uintptr_t)tempSrc & 3) == 0) {
			const _word_t* tempSrc32 = (const _word_t*)tempSrc;
			uint32_t a, b, c, d;
			for(; inLength >= 16; inLength -= 16) {
				tempDest32 -= 4;
				tempSrc32  -= 4;
				a = tempSrc32[3];
				b = tempSrc32[2];
				c = tempSrc32[1];
				d = tempSrc32[0];
				tempDest32[3] = a;
				tempDest32[2] = b;
				tempDest32[1] = c;
				tempDest32[0] = d;
			}
			for(; inLength >= 4; inLength -= 4)
				*(--tempDest32) = *(--tempSrc32);
			tempSrc = (const uint8_t*)tempSrc32;
		} else {
			uint32_t a, b, c, d;
			for(; inLength >= 16; inLength -= 16) {
				tempDest32 -= 4;
				tempSrc    -= 16;
				__read_4_words(tempSrc, a, b, c, d);
				tempDest32[0] = a;
				tempDest32[1] = b;
				tempDest32[2] = c;
				tempDest32[3] = d;
			}
			for(; inLength >= 4; inLength -= 4) {
				tempSrc -= 4;
				*(--tempDest32) = __word_anywhere(tempSrc, 0);
			}
		}
		tempDest = (uint8_t*)tempDest32;
	}
	if(inLength != 0) {
		do {
			*(--tempDest) = *(--tempSrc);
		} while(--inLength != 0);
	}

	return outDest;
}

#ifndef __mips__
void* memset(void* outDest, int inValue, size_t inLength) {
	if(outDest == NULL)
		return NULL;

	uint8_t* tempDest = (uint8_t*)outDest;
	uint32_t tempFill = (uint8_t)inValue;
	if(inLength >= 12) {
		for(; (uintptr_t)tempDest & 3; inLength--)
			*(tempDest++) = tempFill;

		_word_t* tempDest32 = (_word_t*)tempDest;
		tempFill |= (tempFill << 8);
		tempFill |= (tempFill << 16);
		if(inLength >= DCACHE_PREPARE_MIN) {
			for(; (uintptr_t)tempDest32 & (DCACHE_LINE_SIZE - 1); inLength -= 4)
				*(tempDest32++) = tempFill;
			for(; inLength >= DCACHE_LINE_SIZE; inLength -= DCACHE_LINE_SIZE, tempDest32 += 8) {
				__dcache_line_prepare(tempDest32);
				tempDest32[0] = tempFill;
				tempDest32[1] = tempFill;
				tempDest32[2] = tempFill;
				tempDest32[3] = tempFill;
				tempDest32[4] = tempFill;
				tempDest32[5] = tempFill;
				tempDest32[6] = tempFill;
				tempDest32[7] = tempFill;
			}
		}
		for(; inLength >= 32; inLength -= 32, tempDest32 += 8) {
			tempDest32[0] = tempFill;
			tempDest32[1] = tempFill;
			tempDest32[2] = tempFill;
			tempDest32[3] = tempFill;
			tempDest32[4] = tempFill;
			tempDest32[5] = tempFill;
			tempDest32[6] = tempFill;
			tempDest32[7] = tempFill;
		}
		for(; inLength >= 4; inLength -= 4)
			*(tempDest32++) = tempFill;
		tempDest = (uint8_t*)tempDest32;
	}
	if(inLength != 0) {
		do {
			*(tempDest++) = tempFill;
		} while(--inLength != 0);
	}

	return outDest;
}
#endif
