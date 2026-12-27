#ifndef __cache_h__
#define __cache_h__

#ifndef __ASSEMBLER__
#include <stdint.h>
#ifdef __cplusplus
extern "C"
{
#endif

// Functions of the firmware, which go through the 512 lines of a cache. __dcache_writeback_all() writes the whole data cache
// back to memory and empties it: everything has to be read again afterwards.
extern void __dcache_writeback_all();
extern void __icache_invalidate_all();

// Writes back to memory the lines of the data cache which hold the inSize bytes at inPtr, and keeps them in the cache.
extern void __dcache_writeback_range(const void* inPtr, uintptr_t inSize);
// Makes the processor run the instructions which have just been written in the inSize bytes at inPtr: writes them back to
// memory, removes them from the instruction cache and empties the branch prediction. It takes a few cycles per line of 32
// bytes: a recompiler calls it after each block. On the A320, above 64 KB, and on the other consoles, the two functions of the
// firmware are called instead. cacheflush(), in sys/cachectl.h, does the same thing.
extern void __icache_invalidate_range(const void* inPtr, uintptr_t inSize);

#ifdef __cplusplus
}
#endif
#endif

#define DCACHE_LINE_SIZE 32

// Reserves the cache line at inPtr without reading it from memory, which is quicker when the whole line is about to be
// written: what the line held is lost. memcpy() and memmove() only do so from DCACHE_PREPARE_MIN bytes: smaller blocks are
// most often in the cache already. Parts of an image seldom are. On the A320, memset() does so from 160 bytes: an emulator
// clears many blocks of 256 or 512 bytes which are not in the cache. Compile with -DNO_PREF30 to do without it.
#if defined(MPU_JZ4740) && !defined(NO_PREF30)
	#define DCACHE_PREPARE_MIN 512
	#define __dcache_line_prepare(inPtr) __asm__ __volatile__("pref 30, 0(%0)" : : "r"(inPtr) : "memory")
#else
	#define DCACHE_PREPARE_MIN 0x7FFFFFFF
	#define __dcache_line_prepare(inPtr) ((void)(inPtr))
#endif

// Starts to read a line from memory while the processor goes on. DCACHE_FETCH_AHEAD is how far ahead of the reads, in bytes,
// a loop should ask for it. Never outside of a buffer: the DMA may be writing next to it. Compile with -DNO_PREF4 to do
// without it.
#define DCACHE_FETCH_AHEAD 128
#if defined(MPU_JZ4740) && !defined(NO_PREF4)
	#define __dcache_line_fetch(inPtr) __asm__ __volatile__("pref 4, 0(%0)" : : "r"(inPtr))
#else
	#define __dcache_line_fetch(inPtr) ((void)(inPtr))
#endif

#endif
