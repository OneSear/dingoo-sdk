#include <sml/sound.h>

#include <stdlib.h>
#include <string.h>

#include <dingoo/cache.h>
#include <dingoo/mxu.h>
#include <dingoo/ucos2.h>

#include <sml/adpcm.h>
#include <sml/mtaudio.h>

// The counts and the offset are in values: a stereo sound has two values for each of its samples. An IMA ADPCM sound uses
// neither the offset nor the fraction, but a _voice_t.
typedef struct {
	int16_t*  sample_data;
	uintptr_t sample_count;
	uintptr_t sample_offset;
	uint32_t  sample_step;  // Samples to go forward for each one played, as 16.16 fixed point, or 0 for a 16 bit sound at 48 KHz.
	uint32_t  sample_fract; // Position between two samples, from 0 to 0xFFFF.
	uint8_t   sample_bits;
	uintptr_t sound_id;
	bool      stereo;
	bool      loop;
	bool      used;
} _channel_t;

// IMA ADPCM sounds are decoded in pieces of this many samples, just before these are mixed.
#define _SOUND_PIECE_SIZE 256
// The decoder can give up to 8 samples at once. The next piece may need them, and the last one of those that were asked for.
#define _SOUND_KEPT_SIZE  9

// Where an IMA ADPCM sound is. The counts are in samples.
typedef struct {
	const uint8_t*  data;        // What to decode next.
	uintptr_t       left;        // Samples to decode until the end of the sound.
	uintptr_t       block_count; // Samples in a block.
	uintptr_t       block_left;  // Samples to decode in this block, or 0 if another one begins.
	adpcm_channel_t state[2];
	int16_t         kept[_SOUND_KEPT_SIZE * 2];
	uintptr_t       kept_count;
	uint32_t        position;    // From the first sample that was kept, as 16.16 fixed point.
} _voice_t;

typedef struct {
	int32_t  table[ADPCM_TABLE_SIZE];
	int16_t  piece[(_SOUND_PIECE_SIZE + 8) * 2]; // The decoder may give 7 more samples, and the last one of a sound is repeated.
	_voice_t voice[16];
} _adpcm_t;



volatile uintptr_t  _sound_sources_count = 16;
volatile _channel_t _sound_sources[16];
OS_EVENT*  _sound_sources_semaphore = NULL;
_adpcm_t*  _sound_adpcm             = NULL; // Allocated for the first IMA ADPCM sound.

int16_t   _sound_buffer[3][4096];
uintptr_t _sound_buffer_used[3]  = { 0, 0, 0 };
uintptr_t _sound_buffer_size     = 4096;
uintptr_t _sound_buffer_volume   = 30; // From 0 to 30, as expected by the codec.

uintptr_t          _sound_buffer_mixing   = 0;
volatile uintptr_t _sound_buffer_playnext = 3;
volatile uintptr_t _sound_buffer_playing  = 3;

uint8_t       _sound_mixer_thread_id         = 255;
uintptr_t     _sound_mixer_thread_stack_size = 0;
OS_STK*       _sound_mixer_thread_stack      = NULL;
volatile bool _sound_mixer_thread_kill       = false;
volatile bool _sound_closing                 = false;

bool _sound_ready  = false;
bool _sound_atexit = false;

uintptr_t _sound_id_max = 1;



#ifndef max
#define max(x, y) ((x) > (y) ? (x) : (y))
#endif

#ifndef min
#define min(x, y) ((x) < (y) ? (x) : (y))
#endif

// Keeps a sum of values within 16 bits.
static inline int32_t _sound_clip(int32_t inValue) {
	if((uint32_t)(inValue + 0x8000) > 0xFFFF)
		inValue = ((inValue >> 31) ^ 0x7FFF);
	return inValue;
}

// Adds values of a sound to the ones that the buffer holds already. inMono is 1 if each value goes to both sides, or 0.
static inline __attribute__((always_inline)) void _sound_add(int16_t* outDest, const int16_t* inSrc, uintptr_t inCount, const uintptr_t inMono) {
#ifdef MPU_JZ4740
	// The MXU adds 16 values at a time.
	if(!inMono && (inCount >= 16) && ((((uintptr_t)outDest | (uintptr_t)inSrc) & 3) == 0) && mxu_usable()) {
		uintptr_t tempLines = (inCount >> 4);
		_mxu_add_s16(outDest, inSrc, tempLines);
		outDest += (tempLines << 4);
		inSrc   += (tempLines << 4);
		inCount &= 15;
	}
#endif

	const uintptr_t tempStep = (8 >> inMono);
	for(; inCount >= tempStep; inCount -= tempStep, outDest += 8, inSrc += tempStep) {
		if(inCount >= (5 * tempStep)) {
			__dcache_line_fetch(&inSrc[4 * tempStep]);
			__dcache_line_fetch(&outDest[32]);
		}

		// The values are read before they are needed, and all the sums are checked at once.
		int32_t a = outDest[0], b = outDest[1], c = outDest[2], d = outDest[3];
		a += inSrc[0];
		b += inSrc[1 >> inMono];
		c += inSrc[2 >> inMono];
		d += inSrc[3 >> inMono];
		int32_t e = outDest[4], f = outDest[5], g = outDest[6], h = outDest[7];
		e += inSrc[4 >> inMono];
		f += inSrc[5 >> inMono];
		g += inSrc[6 >> inMono];
		h += inSrc[7 >> inMono];
		if(((a + 0x8000) | (b + 0x8000) | (c + 0x8000) | (d + 0x8000) |
		    (e + 0x8000) | (f + 0x8000) | (g + 0x8000) | (h + 0x8000)) & ~0xFFFF) {
			a = _sound_clip(a);
			b = _sound_clip(b);
			c = _sound_clip(c);
			d = _sound_clip(d);
			e = _sound_clip(e);
			f = _sound_clip(f);
			g = _sound_clip(g);
			h = _sound_clip(h);
		}
		outDest[0] = a;
		outDest[1] = b;
		outDest[2] = c;
		outDest[3] = d;
		outDest[4] = e;
		outDest[5] = f;
		outDest[6] = g;
		outDest[7] = h;
	}

	for(; inCount != 0; inCount--, inSrc++) {
		*outDest = _sound_clip(*outDest + *inSrc);
		outDest++;
		if(inMono) {
			*outDest = _sound_clip(*outDest + *inSrc);
			outDest++;
		}
	}
}

#ifdef __mips__
// The loops below add converted samples to the left and right values of the buffer. inPos and inStep are in 16.16 fixed
// point, and each sample of inSrc that is read has to be followed by another one.
// Products and values read from memory can only be used 4 cycles later: the instructions are in an order that never waits for
// them. The sums are 0x8000 too high until they are written, so that their high halves are 0 if there is nothing to clip.
#define _SOUND_ADD_LOOP(name, code)                                                                                        \
	static void __attribute__((noinline)) name(int16_t* outDest, uintptr_t inCount, const void* inSrc,                     \
	                                           uint32_t inPos, uint32_t inStep) {                                          \
		int16_t* tempEnd = &outDest[inCount << 1];                                                                         \
		uint32_t i, a, b, c, d, f, l, r, t;                                                                                \
		asm volatile(                                                                                                      \
			"	.set	push\n"                                                                                                 \
			"	.set	noreorder\n"                                                                                            \
			code                                                                                                           \
			"	b	4f\n"                                                                                                    \
			"	nop\n"                                                                                                     \
			"2:	sra	%[a], %[l], 31\n" /* below 0: 0, above 0xffff: 0xffff */                                             \
			"	xori	%[a], %[a], 0xffff\n"                                                                                   \
			"	srl	%[t], %[l], 16\n"                                                                                       \
			"	movn	%[l], %[a], %[t]\n"                                                                                     \
			"	sra	%[a], %[r], 31\n"                                                                                       \
			"	xori	%[a], %[a], 0xffff\n"                                                                                   \
			"	srl	%[t], %[r], 16\n"                                                                                       \
			"	b	3b\n"                                                                                                    \
			"	movn	%[r], %[a], %[t]\n"                                                                                     \
			"4:	.set	pop\n"                                                                                              \
			: [i]"=&r"(i), [a]"=&r"(a), [b]"=&r"(b), [c]"=&r"(c), [d]"=&r"(d), [f]"=&r"(f), [l]"=&r"(l), [r]"=&r"(r),        \
			  [t]"=&r"(t), [dest]"+r"(outDest), [pos]"+r"(inPos)                                                           \
			: [src]"r"(inSrc), [step]"r"(inStep), [end]"r"(tempEnd), [bias]"r"(0x8000)                                     \
			: "memory", "hi", "lo");                                                                                       \
	}

_SOUND_ADD_LOOP(_sound_add_mono16,
	"	srl	%[i], %[pos], 16\n"
	"1:	sll	%[i], %[i], 1\n"
	"	addu	%[i], %[i], %[src]\n"
	"	lh	%[b], 2(%[i])\n"
	"	lh	%[a], 0(%[i])\n"
	"	srl	%[f], %[pos], 1\n"
	"	addu	%[pos], %[pos], %[step]\n"
	"	andi	%[f], %[f], 0x7fff\n"
	"	subu	%[b], %[b], %[a]\n"
	"	mul	%[b], %[b], %[f]\n"
	"	lh	%[r], 2(%[dest])\n"
	"	addiu	%[dest], %[dest], 4\n"
	"	lh	%[l], -4(%[dest])\n"
	"	sra	%[b], %[b], 15\n"
	"	addu	%[a], %[a], %[b]\n"
	"	addu	%[a], %[a], %[bias]\n"
	"	addu	%[l], %[l], %[a]\n"
	"	addu	%[r], %[r], %[a]\n"
	"	or	%[t], %[l], %[r]\n"
	"	srl	%[t], %[t], 16\n"
	"	bnez	%[t], 2f\n"
	"	srl	%[i], %[pos], 16\n"
	"3:	xori	%[l], %[l], 0x8000\n"
	"	xori	%[r], %[r], 0x8000\n"
	"	sh	%[r], -2(%[dest])\n"
	"	bne	%[dest], %[end], 1b\n"
	"	sh	%[l], -4(%[dest])\n"
)

_SOUND_ADD_LOOP(_sound_add_mono8,
	"1:	srl	%[i], %[pos], 16\n"
	"	addu	%[i], %[i], %[src]\n"
	"	lbu	%[b], 1(%[i])\n"
	"	lbu	%[a], 0(%[i])\n"
	"	lh	%[r], 2(%[dest])\n"
	"	srl	%[f], %[pos], 1\n"
	"	andi	%[f], %[f], 0x7fff\n"
	"	subu	%[b], %[b], %[a]\n"
	"	mul	%[b], %[b], %[f]\n"
	"	lh	%[l], 0(%[dest])\n"
	"	sll	%[a], %[a], 8\n"
	"	addiu	%[dest], %[dest], 4\n"
	"	sra	%[b], %[b], 7\n"
	"	addu	%[a], %[a], %[b]\n"
	"	addu	%[l], %[l], %[a]\n"
	"	addu	%[r], %[r], %[a]\n"
	"	or	%[t], %[l], %[r]\n"
	"	srl	%[t], %[t], 16\n"
	"	bnez	%[t], 2f\n"
	"	addu	%[pos], %[pos], %[step]\n"
	"3:	xori	%[l], %[l], 0x8000\n"
	"	xori	%[r], %[r], 0x8000\n"
	"	sh	%[r], -2(%[dest])\n"
	"	bne	%[dest], %[end], 1b\n"
	"	sh	%[l], -4(%[dest])\n"
)

_SOUND_ADD_LOOP(_sound_add_stereo16,
	"1:	srl	%[f], %[pos], 1\n"
	"	srl	%[i], %[pos], 16\n"
	"	sll	%[i], %[i], 2\n"
	"	addu	%[i], %[i], %[src]\n"
	"	lh	%[d], 6(%[i])\n"
	"	lh	%[b], 2(%[i])\n"
	"	andi	%[f], %[f], 0x7fff\n"
	"	lh	%[a], 0(%[i])\n"
	"	lh	%[r], 2(%[dest])\n"
	"	subu	%[d], %[d], %[b]\n"
	"	lh	%[c], 4(%[i])\n"
	"	mul	%[d], %[d], %[f]\n"
	"	addiu	%[dest], %[dest], 4\n"
	"	lh	%[l], -4(%[dest])\n"
	"	subu	%[c], %[c], %[a]\n"
	"	mul	%[c], %[c], %[f]\n"
	"	sra	%[d], %[d], 15\n"
	"	addu	%[b], %[b], %[d]\n"
	"	addu	%[b], %[b], %[bias]\n"
	"	sra	%[c], %[c], 15\n"
	"	addu	%[a], %[a], %[c]\n"
	"	addu	%[a], %[a], %[bias]\n"
	"	addu	%[l], %[l], %[a]\n"
	"	addu	%[r], %[r], %[b]\n"
	"	or	%[t], %[l], %[r]\n"
	"	srl	%[t], %[t], 16\n"
	"	bnez	%[t], 2f\n"
	"	addu	%[pos], %[pos], %[step]\n"
	"3:	xori	%[l], %[l], 0x8000\n"
	"	xori	%[r], %[r], 0x8000\n"
	"	sh	%[r], -2(%[dest])\n"
	"	bne	%[dest], %[end], 1b\n"
	"	sh	%[l], -4(%[dest])\n"
)

_SOUND_ADD_LOOP(_sound_add_stereo8,
	"1:	srl	%[i], %[pos], 16\n"
	"	sll	%[i], %[i], 1\n"
	"	addu	%[i], %[i], %[src]\n"
	"	lbu	%[b], 1(%[i])\n"
	"	srl	%[f], %[pos], 1\n"
	"	lbu	%[c], 2(%[i])\n"
	"	lbu	%[a], 0(%[i])\n"
	"	lbu	%[d], 3(%[i])\n"
	"	andi	%[f], %[f], 0x7fff\n"
	"	lh	%[r], 2(%[dest])\n"
	"	subu	%[c], %[c], %[a]\n"
	"	mul	%[c], %[c], %[f]\n"
	"	subu	%[d], %[d], %[b]\n"
	"	addiu	%[dest], %[dest], 4\n"
	"	sll	%[b], %[b], 8\n"
	"	sra	%[c], %[c], 7\n"
	"	mul	%[d], %[d], %[f]\n"
	"	lh	%[l], -4(%[dest])\n"
	"	sll	%[a], %[a], 8\n"
	"	addu	%[a], %[a], %[c]\n"
	"	sra	%[d], %[d], 7\n"
	"	addu	%[b], %[b], %[d]\n"
	"	addu	%[r], %[r], %[b]\n"
	"	addu	%[l], %[l], %[a]\n"
	"	or	%[t], %[l], %[r]\n"
	"	srl	%[t], %[t], 16\n"
	"	bnez	%[t], 2f\n"
	"	addu	%[pos], %[pos], %[step]\n"
	"3:	xori	%[r], %[r], 0x8000\n"
	"	sh	%[r], -2(%[dest])\n"
	"	xori	%[l], %[l], 0x8000\n"
	"	bne	%[dest], %[end], 1b\n"
	"	sh	%[l], -4(%[dest])\n"
)
#else
// What _sound_adpcm_convert() needs of the loops above.
static void _sound_add_stereo16(int16_t* outDest, uintptr_t inCount, const int16_t* inSrc, uint32_t inPos, uint32_t inStep) {
	for(; inCount != 0; inCount--, outDest += 2, inPos += inStep) {
		const int16_t* tempSrc   = &inSrc[(inPos >> 16) << 1];
		int32_t        tempFract = ((inPos & 0xFFFF) >> 1);
		outDest[0] = _sound_clip(outDest[0] + tempSrc[0] + (((tempSrc[2] - tempSrc[0]) * tempFract) >> 15));
		outDest[1] = _sound_clip(outDest[1] + tempSrc[1] + (((tempSrc[3] - tempSrc[1]) * tempFract) >> 15));
	}
}

static void _sound_add_mono16(int16_t* outDest, uintptr_t inCount, const int16_t* inSrc, uint32_t inPos, uint32_t inStep) {
	for(; inCount != 0; inCount--, outDest += 2, inPos += inStep) {
		const int16_t* tempSrc   = &inSrc[inPos >> 16];
		int32_t        tempValue = (tempSrc[0] + (((tempSrc[1] - tempSrc[0]) * (int32_t)((inPos & 0xFFFF) >> 1)) >> 15));
		outDest[0] = _sound_clip(outDest[0] + tempValue);
		outDest[1] = _sound_clip(outDest[1] + tempValue);
	}
}
#endif

#ifdef MPU_JZ4740
// In sound_mxu.S: the loops for 16 bits with the MXU, which makes 4 samples at a time.
extern void _sound_mxu_add_stereo16(int16_t* outDest, uintptr_t inLoops, const int16_t* inSrc, uint32_t inPos, uint32_t inStep, const int16_t* inLast);
extern void _sound_mxu_add_mono16(int16_t* outDest, uintptr_t inLoops, const int16_t* inSrc, uint32_t inPos, uint32_t inStep, const int16_t* inLast);
#endif

// Calls the fastest loop for a sound of 16 bits.
static void _sound_add_16(int16_t* outDest, uintptr_t inCount, const int16_t* inSrc, uint32_t inPos, uint32_t inStep, bool inStereo) {
#ifdef MPU_JZ4740
	if((inCount >= 8) && (((uintptr_t)outDest & 3) == 0) && (!inStereo || (((uintptr_t)inSrc & 3) == 0)) && mxu_usable()) {
		uintptr_t      tempCount = (inCount & ~3);
		const int16_t* tempLast  = &inSrc[(((inPos + ((tempCount - 1) * inStep)) >> 16) + 1) << inStereo];
		(inStereo ? _sound_mxu_add_stereo16 : _sound_mxu_add_mono16)(outDest, (tempCount >> 2), inSrc, inPos, inStep, tempLast);
		outDest += (tempCount << 1);
		inPos   += (tempCount * inStep);
		inCount -= tempCount;
		if(inCount == 0)
			return;
	}
#endif
	(inStereo ? _sound_add_stereo16 : _sound_add_mono16)(outDest, inCount, inSrc, inPos, inStep);
}

// Converts the next samples of a sound to 16 bits and 48 KHz, adds them to the buffer, and moves the position of the sound
// forward. Returns how many samples were added: inCount, or less if the sound ends before.
static uintptr_t _sound_convert(volatile _channel_t* inChannel, int16_t* outDest, uintptr_t inCount) {
	const int16_t* tempSrc      = inChannel->sample_data;
	bool           tempBytes    = (inChannel->sample_bits == 8);
	uintptr_t      tempChannels = (inChannel->stereo ? 2 : 1);
	uintptr_t      tempEnd      = inChannel->sample_count;
	uintptr_t      tempOffset   = inChannel->sample_offset;
	uint32_t       tempStep     = inChannel->sample_step;
	uint32_t       tempFract    = inChannel->sample_fract;

	uintptr_t i, j;
	for(i = 0; (i < inCount) && (tempOffset < tempEnd);) {
#ifdef __mips__
		// How many samples can be read before the last one?
		uintptr_t tempCount = ((tempEnd - tempOffset - 1) >> (tempChannels - 1));
		if(tempCount != 0) {
			tempCount = (((min(tempCount, 0x7FFF) << 16) - 1 - tempFract) / tempStep) + 1;
			tempCount = min(tempCount, (inCount - i));

			if(tempBytes)
				(inChannel->stereo ? _sound_add_stereo8 : _sound_add_mono8)(&outDest[i << 1], tempCount, &((const uint8_t*)tempSrc)[tempOffset], tempFract, tempStep);
			else
				_sound_add_16(&outDest[i << 1], tempCount, &tempSrc[tempOffset], tempFract, tempStep, inChannel->stereo);
			tempFract  += (tempCount * tempStep);
			tempOffset += ((tempFract >> 16) * tempChannels);
			tempFract  &= 0xFFFF;
			i += tempCount;
			continue;
		}
#endif
		// Each value is between the ones of two samples. The last sample of a loop is followed by the first one.
		uintptr_t tempNext = (tempOffset + tempChannels);
		if(tempNext >= tempEnd)
			tempNext = (inChannel->loop ? 0 : tempOffset);
		for(j = 0; j < 2; j++) {
			uintptr_t k = ((tempChannels == 2) ? j : 0);
			int32_t a, b;
			if(tempBytes) {
				a = ((((const uint8_t*)tempSrc)[tempOffset + k] - 128) << 8);
				b = ((((const uint8_t*)tempSrc)[tempNext + k] - 128) << 8);
			} else {
				a = tempSrc[tempOffset + k];
				b = tempSrc[tempNext + k];
			}
			a += (((b - a) * (int32_t)(tempFract >> 1)) >> 15);
			outDest[(i << 1) + j] = _sound_clip(outDest[(i << 1) + j] + a);
		}
		i++;
		tempFract  += tempStep;
		tempOffset += ((tempFract >> 16) * tempChannels);
		tempFract  &= 0xFFFF;
	}

	inChannel->sample_offset = tempOffset;
	inChannel->sample_fract  = tempFract;
	return i;
}

// Decodes the next samples of an IMA ADPCM sound: inCount or a few more, or less if the sound ends before.
static uintptr_t _sound_adpcm_decode(volatile _channel_t* inChannel, _voice_t* inVoice, int16_t* outDest, uintptr_t inCount) {
	uintptr_t tempChannels = (inChannel->stereo ? 2 : 1);
	uintptr_t tempDone     = 0;

	while(tempDone < inCount) {
		if(inVoice->left == 0) {
			if(!inChannel->loop)
				break;
			inVoice->data       = (const uint8_t*)inChannel->sample_data;
			inVoice->left       = (inChannel->sample_count >> (tempChannels - 1));
			inVoice->block_left = 0;
		}

		int16_t*  tempDest  = &outDest[tempDone * tempChannels];
		uintptr_t tempCount = 1;
		uintptr_t tempSize  = (tempChannels << 2);
		if(inVoice->block_left == 0) {
			inVoice->block_left = inVoice->block_count;
			adpcm_block_begin(inVoice->state, tempDest, inVoice->data, tempChannels);
		} else {
			// Each byte of a mono sound has 2 samples, and each 8 bytes of a stereo one have 8.
			uintptr_t tempGroup = (tempChannels == 2 ? 8 : 2);
			tempCount = ((min((inCount - tempDone), inVoice->block_left) + (tempGroup - 1)) & ~(tempGroup - 1));
			tempSize  = ((tempCount * tempChannels) >> 1);
			adpcm_decode(_sound_adpcm->table, inVoice->state, tempDest, inVoice->data, tempSize, tempChannels);
		}
		inVoice->data       += tempSize;
		inVoice->block_left -= tempCount;

		tempCount = min(tempCount, inVoice->left);
		inVoice->left -= tempCount;
		tempDone      += tempCount;
	}
	return tempDone;
}

// Does the same as _sound_convert() for an IMA ADPCM sound, and tells the mixer if the sound is over.
static uintptr_t _sound_adpcm_convert(volatile _channel_t* inChannel, int16_t* outDest, uintptr_t inCount) {
	_voice_t* tempVoice  = &_sound_adpcm->voice[inChannel - _sound_sources];
	int16_t*  tempPiece  = _sound_adpcm->piece;
	bool      tempStereo = inChannel->stereo;
	uint32_t  tempStep   = inChannel->sample_step;
	uint32_t  tempPos    = tempVoice->position;
	uintptr_t tempHave   = tempVoice->kept_count;
	bool      tempEnd    = false;

	uintptr_t i, j;
	for(j = 0; j < (tempHave << tempStereo); j++)
		tempPiece[j] = tempVoice->kept[j];

	for(i = 0; (i < inCount) && !tempEnd;) {
		// Decode up to the sample after the last one that is needed. The last sample of the sound is followed by itself.
		uintptr_t tempNeed = (((tempPos + ((inCount - i - 1) * tempStep)) >> 16) + 2);
		tempNeed = min(tempNeed, _SOUND_PIECE_SIZE);
		if(tempHave < tempNeed)
			tempHave += _sound_adpcm_decode(inChannel, tempVoice, &tempPiece[tempHave << tempStereo], (tempNeed - tempHave));
		uintptr_t tempLast = tempHave;
		if(tempHave < tempNeed) {
			tempEnd = true;
			if(tempHave == 0)
				break;
			for(j = 0; j < (1U << tempStereo); j++)
				tempPiece[(tempHave << tempStereo) + j] = tempPiece[((tempHave - 1) << tempStereo) + j];
		} else
			tempLast--;

		if((tempPos >> 16) < tempLast) {
			uintptr_t tempCount = ((((tempLast << 16) - 1 - tempPos) / tempStep) + 1);
			tempCount = min(tempCount, (inCount - i));
			_sound_add_16(&outDest[i << 1], tempCount, tempPiece, tempPos, tempStep, tempStereo);
			tempPos += (tempCount * tempStep);
			i       += tempCount;
		}

		// Keep the samples which have not been used yet.
		uintptr_t tempFirst = min((tempPos >> 16), tempHave);
		tempHave -= tempFirst;
		tempPos  -= (tempFirst << 16);
		for(j = 0; j < (tempHave << tempStereo); j++)
			tempPiece[j] = tempPiece[(tempFirst << tempStereo) + j];
	}

	for(j = 0; j < (tempHave << tempStereo); j++)
		tempVoice->kept[j] = tempPiece[j];
	tempVoice->kept_count = tempHave;
	tempVoice->position   = tempPos;
	inChannel->used       = (inChannel->loop || ((tempPos >> 16) < (tempHave + tempVoice->left)));
	return i;
}

static void _sound_channel_mix(volatile _channel_t* inChannel) {
	if((inChannel == NULL) || !inChannel->used)
		return;

	int16_t*       tempBuffer = _sound_buffer[_sound_buffer_mixing];
	uintptr_t      tempUsed   = _sound_buffer_used[_sound_buffer_mixing];
	uintptr_t      tempSize   = _sound_buffer_size;
	bool           tempStereo = inChannel->stereo;
	uintptr_t      i;

	// Only a stereo sound at 48 KHz is copied to the part of the buffer that holds nothing yet. The other ones are added.
	if((!tempStereo || (inChannel->sample_step != 0)) && (tempUsed < tempSize)) {
		memset(&tempBuffer[tempUsed], 0, ((tempSize - tempUsed) << 1));
		tempUsed = tempSize;
	}

	if(inChannel->sample_bits == 4)
		i = (_sound_adpcm_convert(inChannel, tempBuffer, (tempSize >> 1)) << 1);
	else for(i = 0; i < tempSize;) {
		// The beginning of the buffer already holds the sum of other sounds.
		bool      tempAdd   = (i < tempUsed);
		uintptr_t tempCount = ((tempAdd ? tempUsed : tempSize) - i);

		if(inChannel->sample_step != 0)
			i += (_sound_convert(inChannel, &tempBuffer[i], (tempCount >> 1)) << 1);
		else {
			uintptr_t      tempOffset = inChannel->sample_offset;
			const int16_t* tempSrc    = &inChannel->sample_data[tempOffset];
			if(!tempStereo)
				tempCount >>= 1; // Each value goes to both sides.
			tempCount = min(tempCount, (inChannel->sample_count - tempOffset));
			inChannel->sample_offset = (tempOffset + tempCount);

			if(!tempAdd)
				memcpy(&tempBuffer[i], tempSrc, (tempCount << 1));
			else if(tempStereo)
				_sound_add(&tempBuffer[i], tempSrc, tempCount, 0);
			else
				_sound_add(&tempBuffer[i], tempSrc, tempCount, 1);
			i += (tempStereo ? tempCount : (tempCount << 1));
		}

		if(inChannel->sample_offset >= inChannel->sample_count) {
			if(!inChannel->loop) {
				inChannel->used = false;
				break;
			}
			do {
				inChannel->sample_offset -= inChannel->sample_count;
			} while(inChannel->sample_offset >= inChannel->sample_count);
		}
	}

	if(i > _sound_buffer_used[_sound_buffer_mixing])
		_sound_buffer_used[_sound_buffer_mixing] = i;
}



void _sound_mixer_thread(void* inDummy) {
	uintptr_t i;
	uint8_t tempError;

	while(!_sound_mixer_thread_kill) {
		_sound_buffer_mixing = 0;
		while((_sound_buffer_mixing == _sound_buffer_playnext) || (_sound_buffer_mixing == _sound_buffer_playing))
			_sound_buffer_mixing++;

		OSSemPend(_sound_sources_semaphore, 0, &tempError);
		_sound_buffer_used[_sound_buffer_mixing] = 0;
		for(i = 0; i < _sound_sources_count; i++)
			_sound_channel_mix(&_sound_sources[i]);
		OSSemPost(_sound_sources_semaphore);

		// Wait until the previous buffer is taken to be played, which never happens if the sound is paused.
		while((_sound_buffer_playnext < 3) && !_sound_mixer_thread_kill)
			OSTimeDly(1);
		if(!_sound_mixer_thread_kill)
			_sound_buffer_playnext = _sound_buffer_mixing;
	}
	_sound_mixer_thread_kill = false;
	OSTaskDel(_sound_mixer_thread_id);
}

void _sound_callback() {
	_sound_buffer_playing = 3;

	// Wait until there is a buffer to be played. There won't be any more of them when the sound is being closed.
	while(_sound_buffer_playnext >= 3) {
		if(_sound_closing) {
			mtaudio_buffer_set(NULL, 0, 2, _sound_buffer_volume, 48000);
			return;
		}
		OSTimeDly(1);
	}

	_sound_buffer_playing  = _sound_buffer_playnext;
	_sound_buffer_playnext = 3;

	if(_sound_buffer_used[_sound_buffer_playing] == 0) {
		mtaudio_buffer_set(NULL, 0, 2, _sound_buffer_volume, 48000);
		return;
	}

	mtaudio_buffer_set(_sound_buffer[_sound_buffer_playing], (_sound_buffer_used[_sound_buffer_playing] << 1), 2, _sound_buffer_volume, 48000);
}



// What sound_init() leaves behind when it fails, before the mixer has started.
static bool _sound_init_failed() {
	uint8_t tempError;
	free(_sound_mixer_thread_stack);
	_sound_mixer_thread_stack = NULL;
	_sound_closing = true; // The task of mtaudio.c may already wait for a buffer.
	mtaudio_term();
	OSSemDel(_sound_sources_semaphore, OS_DEL_NO_PEND, &tempError);
	_sound_sources_semaphore = NULL;
	return false;
}

bool sound_init() {
	if(_sound_ready)
		sound_term();

	uintptr_t i;
	for(i = 0; i < _sound_sources_count; i++)
		_sound_sources[i].used = false;
	_sound_buffer_playnext = 3;
	_sound_buffer_playing  = 3;
	_sound_closing         = false;

	_sound_sources_semaphore = OSSemCreate(1);
	if(_sound_sources_semaphore == NULL)
		return false;

	if(!mtaudio_init(_sound_callback,48000))
		return _sound_init_failed();
	if(!_sound_atexit && (atexit(sound_term) != 0)) // After the one of mtaudio.c: the last one is called first.
		return _sound_init_failed();
	_sound_atexit = true;

	(void)mxu_usable(); // The answer takes a while: this task finds it rather than the mixer.
	_sound_mixer_thread_stack_size = 1024;
	_sound_mixer_thread_stack = (OS_STK*)malloc(_sound_mixer_thread_stack_size * sizeof(OS_STK));
	if(_sound_mixer_thread_stack == NULL)
		return _sound_init_failed();

	uint8_t j;
	for(i = 6;; i++) {
		j = os_task_create(_sound_mixer_thread, NULL, _sound_mixer_thread_stack, _sound_mixer_thread_stack_size, i);
		if(j == OS_NO_ERR)
			break;
		if(j >= OS_PRIO_INVALID)
			return _sound_init_failed();
	}
	_sound_mixer_thread_id = i;

	_sound_ready = true;
	return true;
}

void sound_term() {
	if(!_sound_ready)
		return;
	_sound_ready = false;

	_sound_closing = true;
	_sound_mixer_thread_kill = true;
	while(_sound_mixer_thread_kill)
		OSTimeDly(1);

	free(_sound_mixer_thread_stack);
	_sound_mixer_thread_stack = NULL;
	free(_sound_adpcm);
	_sound_adpcm = NULL;

	mtaudio_term();
	uint8_t tempError;
	OSSemDel(_sound_sources_semaphore, OS_DEL_NO_PEND, &tempError);
	_sound_sources_semaphore = NULL;
}

// Only the applications which play an IMA ADPCM sound need the memory for its decoder.
static bool _sound_adpcm_init() {
	if(_sound_adpcm == NULL) {
		_sound_adpcm = (_adpcm_t*)malloc(sizeof(_adpcm_t));
		if(_sound_adpcm != NULL)
			adpcm_table_init(_sound_adpcm->table);
	}
	return (_sound_adpcm != NULL);
}

uintptr_t sound_play(sound_t inSound, bool inLoop) {
	if(_sound_sources_semaphore == NULL)
		return 0;
	if(inSound.sample_count == 0)
		return 0;
	if(inSound.sample_data == NULL)
		return 0;
	if((inSound.sample_bits != 4) && (inSound.sample_bits != 8) && (inSound.sample_bits != 16))
		return 0;
	if((inSound.sample_rate == 0) || (inSound.sample_rate > 192000))
		return 0;
	if((inSound.channels == 0) || (inSound.channels > 2))
		return 0;

	uintptr_t tempBlockCount = 0;
	if(inSound.sample_bits == 4) {
		tempBlockCount = adpcm_sample_count(inSound.block_size, inSound.block_size, inSound.channels);
		if(tempBlockCount == 0)
			return 0;
	}

	uint8_t tempError;
	OSSemPend(_sound_sources_semaphore, 0, &tempError);

	uintptr_t i, tempId = 0;
	bool tempReady = ((inSound.sample_bits != 4) || _sound_adpcm_init());
	for(i = 0; tempReady && (i < _sound_sources_count); i++) {
		if(!_sound_sources[i].used) {
			tempId = _sound_id_max++;
			_sound_sources[i].sample_data   = inSound.sample_data;
			_sound_sources[i].sample_count  = inSound.sample_count * inSound.channels; // The mixer counts values, not stereo pairs.
			_sound_sources[i].sample_offset = 0;
			_sound_sources[i].sample_fract  = 0;
			_sound_sources[i].sample_bits   = inSound.sample_bits;
			if((inSound.sample_bits == 16) && (inSound.sample_rate == 48000))
				_sound_sources[i].sample_step = 0;
			else
				_sound_sources[i].sample_step = (((inSound.sample_rate << 9) + 187) / 375); // sample_rate * 65536 / 48000
			if(inSound.sample_bits == 4) {
				_voice_t* tempVoice = &_sound_adpcm->voice[i];
				tempVoice->data        = (const uint8_t*)inSound.sample_data;
				tempVoice->left        = inSound.sample_count;
				tempVoice->block_count = tempBlockCount;
				tempVoice->block_left  = 0;
				tempVoice->kept_count  = 0;
				tempVoice->position    = 0;
			}
			_sound_sources[i].sound_id      = tempId;
			_sound_sources[i].stereo        = (inSound.channels == 2);
			_sound_sources[i].loop          = inLoop;
			_sound_sources[i].used          = true;
			break;
		}
	}

	OSSemPost(_sound_sources_semaphore);
	return tempId;
}

void sound_stop(uintptr_t inSound) {
	if((_sound_sources_semaphore == NULL) || (inSound >= _sound_id_max))
		return;

	uint8_t tempError;
	OSSemPend(_sound_sources_semaphore, 0, &tempError);

	uintptr_t i;
	for(i = 0; i < _sound_sources_count; i++) {
		if((inSound == 0) || (_sound_sources[i].sound_id == inSound))
			_sound_sources[i].used = false;
	}

	OSSemPost(_sound_sources_semaphore);
}



uintptr_t sound_volume_set(uintptr_t inVolume) {
	uintptr_t tempVol = min(inVolume, 100);
	_sound_buffer_volume = (((tempVol * 30) + 50) / 100);
	return tempVol;
}

uintptr_t sound_buffer_size_set(uintptr_t inSamples) {
	uintptr_t tempSize = (min(max(inSamples, 1024), 2048) & ~7);
	uint8_t   tempError;
	if(_sound_sources_semaphore != NULL)
		OSSemPend(_sound_sources_semaphore, 0, &tempError);
	_sound_buffer_size = (tempSize << 1);
	if(_sound_sources_semaphore != NULL)
		OSSemPost(_sound_sources_semaphore);
	return tempSize;
}
