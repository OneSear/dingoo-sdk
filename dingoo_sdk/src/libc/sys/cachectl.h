#ifndef __sys_cachectl_h__
#define __sys_cachectl_h__

#include <dingoo/cache.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define ICACHE (1 << 0)
#define DCACHE (1 << 1)
#define BCACHE (ICACHE | DCACHE)

// As in Linux. With ICACHE or BCACHE, the processor can run the instructions which have just been written in size bytes at
// addr: see __icache_invalidate_range() in dingoo/cache.h. With DCACHE alone, they are only written back to memory.
extern int  cacheflush(void* addr, int size, int op);
// The function that GCC calls for __builtin___clear_cache().
extern void _flush_cache(char* addr, int size, int op);

#ifdef __cplusplus
}
#endif

#endif
