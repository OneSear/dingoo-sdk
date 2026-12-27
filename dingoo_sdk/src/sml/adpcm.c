#include <sml/adpcm.h>



// How much a value changes at most, about, for each of the 89 steps.
static const uint16_t _adpcm_steps[89] = {
	7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
	157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552,
	1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487,
	12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

// How many steps to go forward after each code. The highest bit of a code is its sign.
static const int8_t _adpcm_moves[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

// The table has a line for each step, with an entry for each code: how much to add to the value, times 0x2000, and where the
// line for the next code is, in bytes.
void adpcm_table_init(int32_t* outTable) {
	int32_t i, j;
	for(i = 0; i < 89; i++) {
		for(j = 0; j < 16; j++) {
			int32_t tempStep  = _adpcm_steps[i];
			int32_t tempDelta = (tempStep >> 3);
			if(j & 4)
				tempDelta += tempStep;
			if(j & 2)
				tempDelta += (tempStep >> 1);
			if(j & 1)
				tempDelta += (tempStep >> 2);

			int32_t tempNext = (i + _adpcm_moves[j & 7]);
			tempNext = (tempNext < 0 ? 0 : (tempNext > 88 ? 88 : tempNext));
			*(outTable++) = (((j & 8 ? -tempDelta : tempDelta) * 0x2000) + (tempNext << 6));
		}
	}
}



// Number of samples in a block, which may be cut.
static uint32_t _adpcm_block_count(uint32_t inSize, uint32_t inChannels) {
	if(inSize < (inChannels << 2))
		return 0;
	inSize -= (inChannels << 2);
	return (1 + (inChannels == 1 ? (inSize << 1) : (inSize & ~7)));
}

uint32_t adpcm_sample_count(uint32_t inSize, uint32_t inBlockSize, uint32_t inChannels) {
	if((inChannels == 0) || (inChannels > 2) || (inBlockSize < (inChannels << 2)))
		return 0;
	if((inChannels == 2) && (inBlockSize & 7))
		return 0;
	return (((inSize / inBlockSize) * _adpcm_block_count(inBlockSize, inChannels)) + _adpcm_block_count((inSize % inBlockSize), inChannels));
}

void adpcm_block_begin(adpcm_channel_t* outState, int16_t* outDest, const uint8_t* inSrc, uint32_t inChannels) {
	for(; inChannels != 0; inChannels--, outState++, inSrc += 4) {
		int32_t tempIndex = (int8_t)inSrc[2];
		tempIndex = (tempIndex < 0 ? 0 : (tempIndex > 88 ? 88 : tempIndex)); // Damaged data.
		outState->value = (int16_t)(inSrc[0] | (inSrc[1] << 8));
		outState->line  = (tempIndex << 6);
		*(outDest++) = outState->value;
	}
}



#ifdef __mips__
// Decodes one channel. The values are written every inStride bytes.
// A value read from memory can only be used 4 cycles later: the instructions are in an order that almost never waits for it.
// The value is 0x8000 too high until it is written, so that its high half is 0 if there is nothing to clip. The last byte is
// not followed by the reading of another one: the delay slot of bnel only runs if it jumps.
#define _ADPCM_LOOP(name, stride)                                                                                          \
	static inline __attribute__((always_inline)) void name(const int32_t* inTable, adpcm_channel_t* ioState,               \
	                                                       int16_t* outDest, const uint8_t* inSrc, uint32_t inSize) {      \
		const uint8_t* tempEnd   = &inSrc[inSize];                                                                         \
		int32_t        tempValue = (ioState->value + 0x8000);                                                              \
		uint32_t       tempLine  = ioState->line;                                                                          \
		uint32_t       a, b, c, d, t, w;                                                                                   \
		asm volatile(                                                                                                      \
			"	.set	push\n"                                                                                                 \
			"	.set	noreorder\n"                                                                                            \
			"	lbu	%[a], 0(%[src])\n"                                                                                       \
			"1:	addiu	%[src], %[src], 1\n"                                                                                 \
			"	addu	%[line], %[line], %[table]\n"                                                                           \
			"	addiu	%[dest], %[dest], 2 * " #stride "\n"                                                                   \
			"	andi	%[b], %[a], 0x0f\n" /* the first sample has the low bits */                                             \
			"	sll	%[b], %[b], 2\n"                                                                                         \
			"	addu	%[b], %[b], %[line]\n"                                                                                  \
			"	lw	%[c], 0(%[b])\n"                                                                                          \
			"	srl	%[a], %[a], 4\n"                                                                                         \
			"	sll	%[a], %[a], 2\n"                                                                                         \
			"	addu	%[a], %[a], %[table]\n"                                                                                 \
			"	andi	%[line], %[c], 0x1fc0\n"                                                                                \
			"	addu	%[a], %[a], %[line]\n"                                                                                  \
			"	lw	%[d], 0(%[a])\n"                                                                                          \
			"	sra	%[c], %[c], 13\n"                                                                                        \
			"	addu	%[value], %[value], %[c]\n"                                                                             \
			"	srl	%[t], %[value], 16\n"                                                                                    \
			"	bnez	%[t], 4f\n"                                                                                             \
			"	andi	%[line], %[d], 0x1fc0\n"                                                                                \
			"2:	xori	%[w], %[value], 0x8000\n"                                                                             \
			"	sra	%[d], %[d], 13\n"                                                                                        \
			"	addu	%[value], %[value], %[d]\n"                                                                             \
			"	srl	%[t], %[value], 16\n"                                                                                    \
			"	bnez	%[t], 5f\n"                                                                                             \
			"	sh	%[w], -2 * " #stride "(%[dest])\n"                                                                        \
			"3:	xori	%[w], %[value], 0x8000\n"                                                                             \
			"	sh	%[w], -" #stride "(%[dest])\n"                                                                            \
			"	bnel	%[src], %[end], 1b\n"                                                                                   \
			"	lbu	%[a], 0(%[src])\n"                                                                                       \
			"	b	6f\n"                                                                                                      \
			"	nop\n"                                                                                                       \
			"4:	nor	%[value], %[value], $0\n" /* below 0: 0, above 0xffff: 0xffff */                                       \
			"	sra	%[value], %[value], 31\n"                                                                                \
			"	b	2b\n"                                                                                                      \
			"	andi	%[value], %[value], 0xffff\n"                                                                           \
			"5:	nor	%[value], %[value], $0\n"                                                                              \
			"	sra	%[value], %[value], 31\n"                                                                                \
			"	b	3b\n"                                                                                                      \
			"	andi	%[value], %[value], 0xffff\n"                                                                           \
			"6:	.set	pop\n"                                                                                                \
			: [a]"=&r"(a), [b]"=&r"(b), [c]"=&r"(c), [d]"=&r"(d), [t]"=&r"(t), [w]"=&r"(w), [dest]"+r"(outDest),             \
			  [src]"+r"(inSrc), [value]"+r"(tempValue), [line]"+r"(tempLine)                                               \
			: [end]"r"(tempEnd), [table]"r"(inTable)                                                                       \
			: "memory");                                                                                                   \
		ioState->value = (tempValue - 0x8000);                                                                             \
		ioState->line  = tempLine;                                                                                         \
	}
#else
#define _ADPCM_LOOP(name, stride)                                                                                          \
	static void name(const int32_t* inTable, adpcm_channel_t* ioState, int16_t* outDest, const uint8_t* inSrc, uint32_t inSize) { \
		int32_t  tempValue = ioState->value;                                                                               \
		uint32_t tempLine  = ioState->line;                                                                                \
		uint32_t i;                                                                                                        \
		for(i = 0; i < (inSize << 1); i++, outDest += (stride >> 1)) {                                                     \
			int32_t tempEntry = inTable[(tempLine >> 2) + ((inSrc[i >> 1] >> ((i & 1) << 2)) & 15)];                       \
			tempValue += (tempEntry >> 13);                                                                                \
			tempLine   = (tempEntry & 0x1FC0);                                                                             \
			if((uint32_t)(tempValue + 0x8000) > 0xFFFF)                                                                    \
				tempValue = ((tempValue >> 31) ^ 0x7FFF);                                                                  \
			*outDest = tempValue;                                                                                          \
		}                                                                                                                  \
		ioState->value = tempValue;                                                                                        \
		ioState->line  = tempLine;                                                                                         \
	}
#endif

_ADPCM_LOOP(_adpcm_decode_mono,   2)
_ADPCM_LOOP(_adpcm_decode_stereo, 4)

void adpcm_decode(const int32_t* inTable, adpcm_channel_t* ioState, int16_t* outDest, const uint8_t* inSrc, uint32_t inSize, uint32_t inChannels) {
	if(inChannels == 1) {
		if(inSize != 0)
			_adpcm_decode_mono(inTable, ioState, outDest, inSrc, inSize);
		return;
	}

	// One side at a time: only the lines of the table that it needs have to be in the cache.
	uint32_t i;
	for(i = 0; i < inChannels; i++) {
		const uint8_t* tempSrc  = &inSrc[i << 2];
		int16_t*       tempDest = &outDest[i];
		uint32_t       tempSize = inSize;
		for(; tempSize >= 8; tempSize -= 8, tempSrc += 8, tempDest += 16)
			_adpcm_decode_stereo(inTable, &ioState[i], tempDest, tempSrc, 4);
	}
}
