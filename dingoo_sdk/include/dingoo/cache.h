#ifndef __cache_h__
#define __cache_h__

#ifdef __cplusplus
extern "C"
{
#endif

extern void _icache_flush_all();
extern void _dcache_writeback_all();
extern void _dcache_invalidate_all();
extern void _icache_invalidate_all();

extern void __icache_flush_all();
extern void __dcache_writeback_all();
extern void __dcache_invalidate_all();
extern void __icache_invalidate_all();

#define DCACHE_LINE_SIZE 32

// Reserves the cache line at inPtr without reading it from memory, which is quicker when the whole line is about to be
// written: what the line held is lost. Only for blocks of at least DCACHE_PREPARE_MIN bytes, seldom in the cache already.
// Compile with -DNO_PREF30 to do without it.
#if defined(MPU_JZ4740) && !defined(NO_PREF30)
	#define DCACHE_PREPARE_MIN 512
	#define __dcache_line_prepare(inPtr) __asm__ __volatile__("pref 30, 0(%0)" : : "r"(inPtr) : "memory")
#else
	#define DCACHE_PREPARE_MIN 0x7FFFFFFF
	#define __dcache_line_prepare(inPtr)
#endif

// Starts to read a line from memory while the processor goes on. DCACHE_FETCH_AHEAD is how far ahead of the reads, in bytes,
// a loop should ask for it. Never outside of a buffer: the DMA may be writing next to it. Compile with -DNO_PREF4 to do
// without it.
#define DCACHE_FETCH_AHEAD 128
#if defined(MPU_JZ4740) && !defined(NO_PREF4)
	#define __dcache_line_fetch(inPtr) __asm__ __volatile__("pref 4, 0(%0)" : : "r"(inPtr))
#else
	#define __dcache_line_fetch(inPtr)
#endif

#ifdef __cplusplus
}
#endif

#endif
