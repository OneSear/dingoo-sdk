#ifndef __jz4740_dma_h__
#define __jz4740_dma_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

// Finds a channel which isn't in use, returns MAX_DMA_NUM if there is none.
extern uintptr_t dma_free();

// Waits for the end of the transfer, for inTimeout ticks of the OS (10 ms each) or without limit when it is 0. Returns false if
// the transfer isn't over by then, or if it failed.
extern bool      dma_wait(uintptr_t inChannel, uintptr_t inTimeout);

// Both of these start a transfer which goes on in the background, and return false if they can't. Until it is over, don't
// touch the destination, and don't change the source of dma_copy(). dma_set() repeats a source of 1, 2 or 4 bytes.
extern bool      dma_copy(uintptr_t inChannel, void* inDest, const void* inSource, uintptr_t inSize);
extern bool      dma_set(uintptr_t inChannel, void* inDest, uintptr_t inDestSize, void* inSource, uintptr_t inSourceSize);

#ifdef __cplusplus
}
#endif

#endif
