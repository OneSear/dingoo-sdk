#ifndef __mman_h__
#define __mman_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stddef.h>
#include <sys/types.h>

/*
** Enough for the programs that take their large buffers from mmap(), and for those that read a file through it. The memory comes
** from malloc() and starts at a multiple of 4096. Nothing protects it: it can always be read, written and run.
** A file is read whole at once, and what is written in the memory never goes to it: MAP_SHARED with PROT_WRITE is refused.
** The address asked for is ignored, and MAP_FIXED is refused: tlb_map(), in <jz4740/tlb.h>, gives an address of its own to some
** memory.
*/
#define PROT_NONE  0
#define PROT_READ  1
#define PROT_WRITE 2
#define PROT_EXEC  4

#define MAP_SHARED    0x001
#define MAP_PRIVATE   0x002
#define MAP_FIXED     0x010
#define MAP_ANONYMOUS 0x800
#define MAP_ANON      MAP_ANONYMOUS
#define MAP_FAILED    ((void*)-1)

#define MREMAP_MAYMOVE 1

#define MS_ASYNC      1
#define MS_INVALIDATE 2
#define MS_SYNC       4

extern void* mmap(void* addr, size_t length, int prot, int flags, int fildes, off_t offset);
extern int   munmap(void* addr, size_t length);
extern void* mremap(void* old_addr, size_t old_length, size_t new_length, int flags, ...);
extern int   mprotect(void* addr, size_t length, int prot);
extern int   msync(void* addr, size_t length, int flags);

#ifdef __cplusplus
}
#endif

#endif
