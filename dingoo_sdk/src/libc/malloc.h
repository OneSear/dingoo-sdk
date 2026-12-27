#ifndef __malloc_h__
#define __malloc_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stddef.h>

#define malloc _malloc
#define realloc _realloc
#define free _free

extern void* _malloc(size_t size);
extern void* _realloc(void* ptr, size_t size);
extern void  _free(void* ptr);

//extern void* malloc(size_t size);
//extern void* realloc(void* ptr, size_t size);
//extern void  free(void* ptr);

extern void* calloc(size_t num, size_t size);
extern void* memalign(size_t align, size_t size);
extern void* valloc(size_t size);

// The memory given by malloc() is the one of the firmware: 16 MB on the A320, less what the firmware uses itself, with no
// function which tells how much is left. malloc_largest() returns the size of the largest block which can be taken now, to
// the nearest 4 KB below, and malloc_available() what can be taken in all, in blocks of 4 KB or more. They ask the firmware
// for blocks and give them back at once: to be called when the application chooses the size of its large buffers, not
// often. The firmware and the other tasks take their memory from the same place.
extern size_t malloc_largest(void);
extern size_t malloc_available(void);

#ifdef __cplusplus
}
#endif

#endif
