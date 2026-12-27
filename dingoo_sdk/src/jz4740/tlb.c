#include "tlb.h"

#include <stdlib.h>
#include <dingoo/ucos2.h>

#define _TLB_ENTRIES 32

// Bits of the registers EntryLo0 and EntryLo1: the page is kept in the cache like the memory of the application, can be
// written, is valid, and doesn't depend on the number of the address space, which this system never changes.
#define _TLB_CACHED (3 << 3)
#define _TLB_WRITE  (1 << 2)
#define _TLB_VALID  (1 << 1)
#define _TLB_GLOBAL (1 << 0)

static bool      _tlb_ready = false;
static uintptr_t _tlb_used  = 0;
// Addresses that each used entry covers: its two pages.
static struct {
	uintptr_t start, size;
} _tlb_range[_TLB_ENTRIES];

// Writes an entry. The registers of the processor: Index (0), EntryLo0 (2), EntryLo1 (3), PageMask (5) and EntryHi (10),
// which also holds the number of the address space and is given back its value. The processor needs a few instructions
// between the writing of a register and its use.
static void _tlb_write(uintptr_t inIndex, uint32_t inHi, uint32_t inLo0, uint32_t inLo1, uint32_t inMask) {
	uint32_t tempStatus = OSCPUSaveSR();
	uint32_t tempHi;
	__asm__ __volatile__(
		".set push\n.set noreorder\n.set mips32\n"
		"mfc0 %0, $10\n"
		"mtc0 %5, $5\n"
		"mtc0 %2, $10\n"
		"mtc0 %3, $2\n"
		"mtc0 %4, $3\n"
		"mtc0 %1, $0\n"
		"nop\nnop\nnop\nnop\n"
		"tlbwi\n"
		"nop\nnop\nnop\nnop\n"
		"mtc0 %0, $10\n"
		"mtc0 $0, $5\n"
		"nop\nnop\nnop\nnop\n"
		".set pop"
		: "=&r"(tempHi) : "r"(inIndex), "r"(inHi), "r"(inLo0), "r"(inLo1), "r"(inMask));
	OSCPURestoreSR(tempStatus);
}

// An entry which translates nothing. Each one gets an address of its own, which the processor never translates: two entries
// for the same address would be an error.
static void _tlb_clear(uintptr_t inIndex) {
	_tlb_write(inIndex, (0x80000000 + (inIndex << 13)), 0, 0, 0);
}

void tlb_reset(void) {
	uintptr_t i;
	for(i = 0; i < (_tlb_ready ? _tlb_used : _TLB_ENTRIES); i++)
		_tlb_clear(i);
	_tlb_used = 0;
}

uintptr_t tlb_free(void) {
	return (_TLB_ENTRIES - _tlb_used);
}

bool tlb_map(void* inVirtual, void* inMemory, uintptr_t inSize, uintptr_t inPage, bool inWritable) {
	uintptr_t tempVirtual = (uintptr_t)inVirtual;
	uintptr_t tempMemory  = (uintptr_t)inMemory;
	uintptr_t tempPair    = (inPage << 1);
	uintptr_t i;

	// A page of 4 KB times a power of 4, 16 MB at most.
	if((inPage < 4096) || (inPage > (16 << 20)) || ((inPage & (inPage - 1)) != 0) || ((inPage & 0x01555000) == 0))
		return false;
	if((inSize == 0) || (((tempVirtual | tempMemory | inSize) & (inPage - 1)) != 0))
		return false;
	if((tempVirtual >= 0x80000000) || (inSize > (0x80000000 - tempVirtual)))
		return false;
	// The memory is given by the address at which the application sees it: its real address is in the 29 lowest bits.
	if((tempMemory < 0x80000000) || (tempMemory >= 0xC0000000) || (inSize > (0xC0000000 - tempMemory)))
		return false;

	uintptr_t tempStart = (tempVirtual & ~(tempPair - 1));
	uintptr_t tempEnd   = ((tempVirtual + inSize + (tempPair - 1)) & ~(tempPair - 1));
	uintptr_t tempCount = ((tempEnd - tempStart) / tempPair);
	if(tempCount > (_TLB_ENTRIES - _tlb_used))
		return false;
	for(i = 0; i < _tlb_used; i++) {
		if((tempStart < (_tlb_range[i].start + _tlb_range[i].size)) && (_tlb_range[i].start < tempEnd))
			return false;
	}

	if(!_tlb_ready) {
		// What the table holds when the application starts is unknown.
		tlb_reset();
		_tlb_ready = true;
		atexit(tlb_reset);
	}

	uint32_t  tempFlags = (_TLB_CACHED | _TLB_VALID | _TLB_GLOBAL | (inWritable ? _TLB_WRITE : 0));
	uintptr_t tempLast  = (tempVirtual + inSize);
	uintptr_t tempAt;
	for(tempAt = tempStart; tempAt != tempEnd; tempAt += tempPair) {
		// The two pages of the entry: those which are not part of the mapping translate nothing.
		uint32_t tempLo[2];
		for(i = 0; i < 2; i++) {
			uintptr_t tempPage = (tempAt + (i * inPage));
			tempLo[i] = _TLB_GLOBAL;
			if((tempPage >= tempVirtual) && (tempPage < tempLast))
				tempLo[i] = (((((tempMemory + (tempPage - tempVirtual)) & 0x1FFFFFFF) >> 12) << 6) | tempFlags);
		}
		_tlb_range[_tlb_used].start = tempAt;
		_tlb_range[_tlb_used].size  = tempPair;
		_tlb_write(_tlb_used, tempAt, tempLo[0], tempLo[1], ((inPage - 4096) << 1));
		_tlb_used++;
	}
	return true;
}
