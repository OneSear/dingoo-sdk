#ifndef __fastmem_h__
#define __fastmem_h__

#include <stdint.h>

// Quick ways to read, copy and write a few values. A value read from memory can only be used 4 cycles later: these functions
// read several ones, then use them.

// Words and half-words that may be part of any object, and words at any address.
typedef uint32_t __attribute__((may_alias)) fastmem_word_t;
typedef uint16_t __attribute__((may_alias)) fastmem_half_t;
typedef struct {
	uint32_t word;
} __attribute__((packed, may_alias)) fastmem_anywhere_t;

#define __word_at(inPtr, inIndex)      (((fastmem_word_t*)(inPtr))[inIndex])
#define __word_anywhere(inPtr, inIndex) (((fastmem_anywhere_t*)(inPtr))[inIndex].word)

// What the functions below read.
typedef struct {
	char data[8];
} fastmem_2_words_t;
typedef struct {
	char data[16];
} fastmem_4_words_t;

// Reads the first two or four words at inPtr, whatever its alignment. On MIPS each one takes two instructions, lwl and lwr,
// and the second one waits 3 cycles for the first one: here other words are read meanwhile, which the compiler does not do.
#if defined(__mips__) && defined(__MIPSEL__)
	#define __read_2_words(inPtr, outA, outB)                                                          \
		__asm__("lwl %0, 3(%2)\n\tlwl %1, 7(%2)\n\tlwr %0, 0(%2)\n\tlwr %1, 4(%2)"                   \
			: "=&r"(outA), "=&r"(outB)                                                                 \
			: "r"(inPtr), "m"(*(const fastmem_2_words_t*)(inPtr)))
	#define __read_4_words(inPtr, outA, outB, outC, outD)                                              \
		__asm__("lwl %0, 3(%4)\n\tlwl %1, 7(%4)\n\tlwl %2, 11(%4)\n\tlwl %3, 15(%4)\n\t"             \
			"lwr %0, 0(%4)\n\tlwr %1, 4(%4)\n\tlwr %2, 8(%4)\n\tlwr %3, 12(%4)"                      \
			: "=&r"(outA), "=&r"(outB), "=&r"(outC), "=&r"(outD)                                       \
			: "r"(inPtr), "m"(*(const fastmem_4_words_t*)(inPtr)))
#else
	#define __read_2_words(inPtr, outA, outB)                                                          \
		do {                                                                                           \
			outA = __word_anywhere(inPtr, 0);                                                          \
			outB = __word_anywhere(inPtr, 1);                                                          \
		} while(0)
	#define __read_4_words(inPtr, outA, outB, outC, outD)                                              \
		do {                                                                                           \
			outA = __word_anywhere(inPtr, 0);                                                          \
			outB = __word_anywhere(inPtr, 1);                                                          \
			outC = __word_anywhere(inPtr, 2);                                                          \
			outD = __word_anywhere(inPtr, 3);                                                          \
		} while(0)
#endif

// Stores a 16-bit value, unless inTest is the same as inKey: this draws a pixel that may be transparent, without any branch
// that could be mispredicted. inTest and inKey are 16-bit values without a sign. The delay slot of a "branch likely" is only
// run when the branch is taken.
#if defined(__mips__)
	#define __store_16bit_unless(inPtr, inValue, inTest, inKey)                                        \
		__asm__ __volatile__(".set push\n\t.set noreorder\n\tbnel %1, %2, 1f\n\tsh %3, %0\n1:\n\t.set pop"  \
			: "+m"(*(fastmem_half_t*)(inPtr))                                                          \
			: "r"((uint32_t)(inTest)), "r"((uint32_t)(inKey)), "r"((uint32_t)(inValue)))
#else
	#define __store_16bit_unless(inPtr, inValue, inTest, inKey)                                        \
		do {                                                                                           \
			if((inTest) != (inKey))                                                                    \
				*(fastmem_half_t*)(inPtr) = (inValue);                                                 \
		} while(0)
#endif

// Copies 16-bit values, or nothing if inCount is negative. This is for a few of them, such as a row of pixels: from
// __COPY_16BIT_MAX on, memcpy() is quicker.
#define __COPY_16BIT_MAX 64
static __inline__ void __copy_16bit(void* outDest, const void* inSrc, int32_t inCount) {
	fastmem_half_t*       tempDest = (fastmem_half_t*)outDest;
	const fastmem_half_t* tempSrc  = (const fastmem_half_t*)inSrc;
	uint32_t a, b, c, d;
	if(inCount <= 0)
		return;
	if((uintptr_t)tempDest & 2) {
		*(tempDest++) = *(tempSrc++);
		inCount--;
	}
	if(((uintptr_t)tempSrc & 2) == 0) {
		for(; inCount >= 8; inCount -= 8, tempDest += 8, tempSrc += 8) {
			a = __word_at(tempSrc, 0);
			b = __word_at(tempSrc, 1);
			c = __word_at(tempSrc, 2);
			d = __word_at(tempSrc, 3);
			__word_at(tempDest, 0) = a;
			__word_at(tempDest, 1) = b;
			__word_at(tempDest, 2) = c;
			__word_at(tempDest, 3) = d;
		}
		if(inCount & 4) {
			a = __word_at(tempSrc, 0);
			b = __word_at(tempSrc, 1);
			__word_at(tempDest, 0) = a;
			__word_at(tempDest, 1) = b;
			tempDest += 4;
			tempSrc  += 4;
		}
	} else {
		for(; inCount >= 8; inCount -= 8, tempDest += 8, tempSrc += 8) {
			__read_4_words(tempSrc, a, b, c, d);
			__word_at(tempDest, 0) = a;
			__word_at(tempDest, 1) = b;
			__word_at(tempDest, 2) = c;
			__word_at(tempDest, 3) = d;
		}
		if(inCount & 4) {
			__read_2_words(tempSrc, a, b);
			__word_at(tempDest, 0) = a;
			__word_at(tempDest, 1) = b;
			tempDest += 4;
			tempSrc  += 4;
		}
	}
	if(inCount & 2) {
		a = tempSrc[0];
		b = tempSrc[1];
		tempDest[0] = a;
		tempDest[1] = b;
		tempDest += 2;
		tempSrc  += 2;
	}
	if(inCount & 1)
		*tempDest = *tempSrc;
}

// Copies 16-bit values in the opposite order, or nothing if inCount is negative.
static __inline__ void __copy_16bit_reverse(void* outDest, const void* inSrc, int32_t inCount) {
	fastmem_half_t*       tempDest = ((fastmem_half_t*)outDest + inCount);
	const fastmem_half_t* tempSrc  = (const fastmem_half_t*)inSrc;
	for(; inCount >= 4; inCount -= 4, tempSrc += 4) {
		uint32_t a = tempSrc[0];
		uint32_t b = tempSrc[1];
		uint32_t c = tempSrc[2];
		uint32_t d = tempSrc[3];
		tempDest -= 4;
		tempDest[3] = a;
		tempDest[2] = b;
		tempDest[1] = c;
		tempDest[0] = d;
	}
	for(; inCount > 0; inCount--)
		*(--tempDest) = *(tempSrc++);
}

#endif
