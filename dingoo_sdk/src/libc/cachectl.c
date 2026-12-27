#include <sys/cachectl.h>
#include <stdint.h>
#include <dingoo/cache.h>

#ifdef MPU_JZ4740

// Each cache holds 512 lines. For more than four times their size, going once through all of their lines with the functions of
// the firmware is quicker.
#define _CACHE_RANGE_MAX 65536

void __dcache_writeback_range(const void* inPtr, uintptr_t inSize) {
	if(inSize == 0)
		return;
	if(inSize > _CACHE_RANGE_MAX) {
		__dcache_writeback_all();
		return;
	}
	uintptr_t tempLine = ((uintptr_t)inPtr & ~(uintptr_t)(DCACHE_LINE_SIZE - 1));
	uintptr_t tempEnd  = ((uintptr_t)inPtr + inSize);
	do {
		__asm__ __volatile__(".set push\n.set mips32\ncache 0x19, 0(%0)\n.set pop" : : "r"(tempLine));
		tempLine += DCACHE_LINE_SIZE;
	} while(tempLine < tempEnd);
	__asm__ __volatile__(".set push\n.set mips32\nsync\n.set pop");
}

// The same instructions as the emulators of the maker of the console, in the same order.
void __icache_invalidate_range(const void* inPtr, uintptr_t inSize) {
	if(inSize == 0)
		return;
	if(inSize > _CACHE_RANGE_MAX) {
		__dcache_writeback_all();
		__icache_invalidate_all();
		return;
	}
	__dcache_writeback_range(inPtr, inSize);
	uintptr_t tempLine = ((uintptr_t)inPtr & ~(uintptr_t)(DCACHE_LINE_SIZE - 1));
	uintptr_t tempEnd  = ((uintptr_t)inPtr + inSize);
	do {
		__asm__ __volatile__(".set push\n.set mips32\ncache 0x10, 0(%0)\n.set pop" : : "r"(tempLine));
		tempLine += DCACHE_LINE_SIZE;
	} while(tempLine < tempEnd);

	// The branch prediction may remember where the old instructions went: this bit of the register Config7 empties it.
	uint32_t tempConfig;
	__asm__ __volatile__(".set push\n.set mips32\nmfc0 %0, $16, 7\n.set pop" : "=r"(tempConfig));
	tempConfig |= 2;
	__asm__ __volatile__(".set push\n.set mips32\nmtc0 %0, $16, 7\nnop\n.set pop" : : "r"(tempConfig));
}

#else

void __dcache_writeback_range(const void* inPtr, uintptr_t inSize) {
	(void)inPtr;
	if(inSize != 0)
		__dcache_writeback_all();
}

void __icache_invalidate_range(const void* inPtr, uintptr_t inSize) {
	(void)inPtr;
	if(inSize == 0)
		return;
	__dcache_writeback_all();
	__icache_invalidate_all();
}

#endif

int cacheflush(void* addr, int size, int op) {
	if(size <= 0)
		return 0;
	if(op & ICACHE)
		__icache_invalidate_range(addr, size);
	else if(op & DCACHE)
		__dcache_writeback_range(addr, size);
	return 0;
}

void _flush_cache(char* addr, int size, int op) {
	cacheflush(addr, size, op);
}
