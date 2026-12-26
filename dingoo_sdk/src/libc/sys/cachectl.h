#ifndef __sys_cachectl_h__
#define __sys_cachectl_h__

#include <dingoo/cache.h>

static const int ICACHE = (1 << 0);
static const int DCACHE = (1 << 1);
#define BCACHE (ICACHE | DCACHE)

static inline int cacheflush(void* addr, const int size, int op)
{
	(void)addr; /* Not used. */
	(void)size; /* Not used. */
	if (op != ICACHE) __dcache_writeback_all();
	if (op != DCACHE) __icache_invalidate_all();
	return 0;
}

#endif
