#ifndef __jz4740_tlb_h__
#define __jz4740_tlb_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

// An application runs at the addresses 0x80000000 to 0x9FFFFFFF, which the processor uses as they are. It translates those
// below 0x80000000 with a table of 32 entries, the TLB, which the firmware of the A320 leaves unused. These functions make
// memory of the application appear at such an address: an emulator can then give the memory of its machine the addresses
// that its code expects, or see the same memory at several addresses.
//
// Each entry holds two pages which follow each other, of 4 KB, 16 KB, 64 KB, 256 KB, 1 MB, 4 MB or 16 MB each, and nothing
// refills the table: every page stays in it. Reading or writing an address below 0x80000000 which has no page is an error,
// as it is without these functions: it stops the application, on the error screen (see dingoo/entry.h).
//
// Never give one of these addresses to a function of the firmware, to read a file in it for instance: the firmware and the
// devices which copy memory by themselves only know the real addresses. Give them the one of the memory itself.
//
// For the compiler, two different addresses are two different pieces of memory: when the same memory is seen at several
// addresses which are written in the program, it may read through one before it writes through the other. Go through
// pointers that are volatile, or that it can't know.
//
// Read in the manual of the processor and tried in the simulator of the bench, not on a console.

// Makes the inSize bytes at inMemory appear at inVirtual. inPage is the size of a page; inVirtual, inMemory and inSize must be
// multiples of it: take the memory from memalign(). When inWritable is false, writing there is an error as well. The same
// memory can be mapped several times. Returns false, and changes nothing, if an argument is wrong, if a part of these
// addresses is already mapped, or if there are not enough free entries: one for two pages, a page which begins at an odd
// multiple of inPage or ends at one taking an entry for itself.
extern bool      tlb_map(void* inVirtual, void* inMemory, uintptr_t inSize, uintptr_t inPage, bool inWritable);
// Removes all the mappings. Also done when the application ends.
extern void      tlb_reset(void);
// Number of entries which are free, out of 32.
extern uintptr_t tlb_free(void);

#ifdef __cplusplus
}
#endif

#endif
