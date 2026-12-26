#include "dma.h"

#include <string.h>

#include <dingoo/jz4740.h>

#include <dingoo/cache.h>
#include <dingoo/ucos2.h>



#ifndef min
#define min(x, y) ((x) < (y) ? (x) : (y))
#endif

#define DCACHE_SIZE           16384
#define DCACHE_HIT_INVALIDATE 0x11
#define DCACHE_HIT_WRITEBACK  0x19

// The most units a channel can count.
#define DMA_COUNT_MAX 0xFFFFFF



// Settings for data aligned to 1, 2, 4, 8, 16 or 32 bytes. There is no unit of 8 bytes, nor any port wider than 4.
static const uintptr_t _dma_unit_order[6]   = { 0, 1, 2, 2, 4, 5 };
static const uintptr_t _dma_unit_command[6] = { DMAC_DCMD_DS_8BIT, DMAC_DCMD_DS_16BIT, DMAC_DCMD_DS_32BIT, DMAC_DCMD_DS_32BIT, DMAC_DCMD_DS_16BYTE, DMAC_DCMD_DS_32BYTE };
static const uintptr_t _dma_dest_width[6]   = { DMAC_DCMD_DWDH_8, DMAC_DCMD_DWDH_16, DMAC_DCMD_DWDH_32, DMAC_DCMD_DWDH_32, DMAC_DCMD_DWDH_32, DMAC_DCMD_DWDH_32 };
static const uintptr_t _dma_src_width[6]    = { DMAC_DCMD_SWDH_8, DMAC_DCMD_SWDH_16, DMAC_DCMD_SWDH_32, DMAC_DCMD_SWDH_32, DMAC_DCMD_SWDH_32, DMAC_DCMD_SWDH_32 };

// Source of the transfers of dma_set(), by channel.
static uint8_t _dma_pattern[MAX_DMA_NUM][DCACHE_LINE_SIZE] __attribute__((__aligned__(DCACHE_LINE_SIZE)));



// Finds how addresses and sizes, merged together into inValue, are aligned: a power of two, 5 (32 bytes) at most.
static uintptr_t _dma_align(uintptr_t inValue) {
	uintptr_t i;
	for(i = 0; (i < 5) && ((inValue & (1 << i)) == 0); i++);
	return i;
}

// Writes a block back from the cache: the DMA and the other devices only see what is in memory.
static void _dma_cache_writeback(const void* inPtr, uintptr_t inSize) {
	if(inSize >= DCACHE_SIZE) {
		__dcache_writeback_all();
		return;
	}

	uintptr_t tempPtr = ((uintptr_t)inPtr & ~(DCACHE_LINE_SIZE - 1));
	uintptr_t tempEnd = ((uintptr_t)inPtr + inSize);
	for(; tempPtr < tempEnd; tempPtr += DCACHE_LINE_SIZE)
		__asm__ __volatile__("cache %0, 0(%1)" : : "i"(DCACHE_HIT_WRITEBACK), "r"(tempPtr));
	__asm__ __volatile__("sync" : : : "memory");
}

// Removes a block from the cache, which would hide what the DMA writes. Only for whole cache lines, as what they hold is lost.
static void _dma_cache_invalidate(void* inPtr, uintptr_t inSize) {
	if(inSize >= DCACHE_SIZE) {
		__dcache_writeback_all(); // This empties the cache as well, as there is no other way to go through all of its lines.
		return;
	}

	uintptr_t tempPtr = (uintptr_t)inPtr;
	uintptr_t tempEnd = ((uintptr_t)inPtr + inSize);
	for(; tempPtr < tempEnd; tempPtr += DCACHE_LINE_SIZE)
		__asm__ __volatile__("cache %0, 0(%1)" : : "i"(DCACHE_HIT_INVALIDATE), "r"(tempPtr));
	__asm__ __volatile__("sync" : : : "memory");
}

// A channel is in use from the time it is enabled until its transfer ends or fails.
static bool _dma_busy(uintptr_t inChannel) {
	uint32_t tempStatus = REG_DMAC_DCCSR(inChannel);
	return ((tempStatus & DMAC_DCCSR_EN) && !(tempStatus & (DMAC_DCCSR_TT | DMAC_DCCSR_AR | DMAC_DCCSR_HLT)));
}

static void _dma_start(uintptr_t inChannel, void* inDest, const void* inSource, uintptr_t inCount, uintptr_t inRequest, uintptr_t inCommand) {
	REG_DMAC_DCCSR(inChannel) = 0; // Disable DMA channel while configuring.

	REG_DMAC_DRSR(inChannel) = inRequest;
	REG_DMAC_DSAR(inChannel) = ((uintptr_t)inSource & 0x1FFFFFFF);
	REG_DMAC_DTAR(inChannel) = ((uintptr_t)inDest   & 0x1FFFFFFF);
	REG_DMAC_DTCR(inChannel) = inCount;
	REG_DMAC_DCMD(inChannel) = inCommand;

	// The controller has to be enabled, with no error left from any channel.
	uint32_t tempControl = REG_DMAC_DMACR;
	if((tempControl & (DMAC_DMACR_HLT | DMAC_DMACR_AR | DMAC_DMACR_DMAE)) != DMAC_DMACR_DMAE)
		REG_DMAC_DMACR = ((tempControl & ~(DMAC_DMACR_HLT | DMAC_DMACR_AR)) | DMAC_DMACR_DMAE);

	REG_DMAC_DCCSR(inChannel) = (DMAC_DCCSR_NDES | DMAC_DCCSR_EN); // No DMA descriptor used.
}

// Transfer to memory, inDest and inSize being multiples of a cache line. inMode is DMAC_DCMD_SAI for a copy, or 0 to repeat
// the cache line at inSource.
// The channels take turns on the bus after each unit (single mode), as sound and display need it as well.
static bool _dma_start_memory(uintptr_t inChannel, void* inDest, const void* inSource, uintptr_t inSize, uintptr_t inMode) {
	uintptr_t tempAlign = _dma_align((uintptr_t)inSource);
	uintptr_t tempCount = (inSize >> _dma_unit_order[tempAlign]);
	if(tempCount > DMA_COUNT_MAX)
		return false;

	_dma_cache_writeback(inSource, (inMode ? inSize : DCACHE_LINE_SIZE));
	_dma_cache_invalidate(inDest, inSize);
	_dma_start(inChannel, inDest, inSource, tempCount, DMAC_DRSR_RS_AUTO,
		(inMode | DMAC_DCMD_DAI | _dma_src_width[tempAlign] | _dma_dest_width[tempAlign] | _dma_unit_command[tempAlign]));
	return true;
}

// Transfer of 16-bit pixels to the LCD.
static bool _dma_start_slcd(uintptr_t inChannel, const void* inSource, uintptr_t inSize, uintptr_t inMode) {
	uintptr_t tempAlign = min(_dma_align((uintptr_t)inSource | inSize), 4);
	uintptr_t tempCount = (inSize >> _dma_unit_order[tempAlign]);
	if((tempAlign == 0) || (tempCount > DMA_COUNT_MAX))
		return false;

	while(REG_SLCD_STATE & 0x01);
	REG_SLCD_CTRL = 0x01;

	_dma_cache_writeback(inSource, (inMode ? inSize : DCACHE_LINE_SIZE));
	_dma_start(inChannel, (void*)SLCD_FIFO, inSource, tempCount, DMAC_DRSR_RS_SLCD,
		(inMode | DMAC_DCMD_TM | _dma_src_width[tempAlign] | DMAC_DCMD_DWDH_16 | _dma_unit_command[tempAlign]));
	return true;
}



uintptr_t dma_free() {
	// Start from the last channel, which SDL already uses alongside the firmware.
	uintptr_t i;
	for(i = MAX_DMA_NUM; i > 0; i--) {
		if(!_dma_busy(i - 1))
			return (i - 1);
	}
	return MAX_DMA_NUM;
}

bool dma_wait(uintptr_t inChannel, uintptr_t inTimeout) {
	if(inChannel >= MAX_DMA_NUM)
		return false;

	// A tick lasts 10 ms, much longer than most transfers: stay awake for the first 2 ms or so.
	uintptr_t i, j;
	for(i = 0; (i < 3000) && _dma_busy(inChannel); i++) {
		for(j = 0; j < 100; j++)
			__asm__ __volatile__("");
	}

	for(i = 0; _dma_busy(inChannel); i++) {
		if((inTimeout != 0) && (i >= inTimeout))
			return false;
		OSTimeDly(1);
	}

	return !(REG_DMAC_DCCSR(inChannel) & (DMAC_DCCSR_AR | DMAC_DCCSR_HLT));
}

bool dma_copy(uintptr_t inChannel, void* inDest, const void* inSource, uintptr_t inSize) {
	if(inChannel >= MAX_DMA_NUM)
		return false; // TODO - Initialize software DMA thread.
	if(_dma_busy(inChannel))
		return false;
	if(inSize == 0)
		return true;
	if((inSource == (void*)MSC_RXFIFO) || (inSource == (void*)CIM_RXFIFO) || (inDest == (void*)MSC_TXFIFO))
		return false; // TODO - Setup source and dest modes for remaining FIFOs.

	if(inDest == (void*)SLCD_FIFO)
		return _dma_start_slcd(inChannel, inSource, inSize, DMAC_DCMD_SAI);

	REG_DMAC_DCCSR(inChannel) = 0; // Nothing to wait for, as long as the processor does all the work.

	// The processor copies both ends, up to the first and from the last whole cache line of the destination. It is also
	// faster than the DMA when the data isn't aligned on words.
	uintptr_t tempStart = (-(uintptr_t)inDest & (DCACHE_LINE_SIZE - 1));
	if((((uintptr_t)inDest ^ (uintptr_t)inSource) & 3) || (inSize < (tempStart + DCACHE_LINE_SIZE))) {
		memcpy(inDest, inSource, inSize);
		_dma_cache_writeback(inDest, inSize);
		return true;
	}

	uint8_t*       tempDest   = (uint8_t*)inDest;
	const uint8_t* tempSource = (const uint8_t*)inSource;
	uintptr_t      tempEnd    = ((inSize - tempStart) & (DCACHE_LINE_SIZE - 1));
	uintptr_t      tempSize   = (inSize - tempStart - tempEnd);
	memcpy(tempDest, tempSource, tempStart);
	memcpy(&tempDest[inSize - tempEnd], &tempSource[inSize - tempEnd], tempEnd);
	_dma_cache_writeback(tempDest, tempStart);
	_dma_cache_writeback(&tempDest[inSize - tempEnd], tempEnd);

	return _dma_start_memory(inChannel, &tempDest[tempStart], &tempSource[tempStart], tempSize, DMAC_DCMD_SAI);
}

bool dma_set(uintptr_t inChannel, void* inDest, uintptr_t inDestSize, void* inSource, uintptr_t inSourceSize) {
	if(inChannel >= MAX_DMA_NUM)
		return false;
	if(_dma_busy(inChannel))
		return false;
	if((inSourceSize == 0) || (inSourceSize == 3) || (inSourceSize > 4))
		return false;
	if(inDestSize == 0)
		return true;
	if((inSource == (void*)MSC_RXFIFO) || (inSource == (void*)CIM_RXFIFO) || (inDest == (void*)MSC_TXFIFO))
		return false; // TODO - Setup source and dest modes for remaining FIFOs.

	REG_DMAC_DCCSR(inChannel) = 0; // Nothing to wait for, as long as the processor does all the work.

	// As in dma_copy(), the processor fills both ends.
	bool           tempLCD    = (inDest == (void*)SLCD_FIFO);
	uint8_t*       tempDest   = (uint8_t*)inDest;
	const uint8_t* tempSource = (const uint8_t*)inSource;
	uintptr_t      tempStart  = (tempLCD ? 0 : min((-(uintptr_t)inDest & (DCACHE_LINE_SIZE - 1)), inDestSize));
	uintptr_t      tempEnd    = (tempLCD ? 0 : ((inDestSize - tempStart) & (DCACHE_LINE_SIZE - 1)));
	uintptr_t      tempSize   = (inDestSize - tempStart - tempEnd);

	// The DMA reads a whole cache line of copies of the source, starting with the byte due after the processor's.
	uint8_t* tempPattern = _dma_pattern[inChannel];
	uintptr_t i;
	for(i = 0; i < DCACHE_LINE_SIZE; i++)
		tempPattern[i] = tempSource[(tempStart + i) & (inSourceSize - 1)];

	for(i = 0; i < tempStart; i++)
		tempDest[i] = tempSource[i & (inSourceSize - 1)];
	for(i = 0; i < tempEnd; i++)
		tempDest[tempStart + tempSize + i] = tempPattern[i];
	_dma_cache_writeback(tempDest, tempStart);
	_dma_cache_writeback(&tempDest[tempStart + tempSize], tempEnd);
	if(tempSize == 0)
		return true;

	if(tempLCD)
		return _dma_start_slcd(inChannel, tempPattern, tempSize, 0);
	return _dma_start_memory(inChannel, &tempDest[tempStart], tempPattern, tempSize, 0);
}
