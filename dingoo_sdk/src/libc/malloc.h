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

// malloc() takes its memory from the firmware: 16 MB on the A320, less what the firmware uses itself, which leaves some 12 to 15
// MB. When there is none left, it takes what lies between the end of the application and these 16 MB, which nothing else uses:
// 6 MB less the size of the application, with its variables. Then it takes the 3.25 MB between the firmware and the application.
// In the end it takes three areas of the variables of the firmware, which only serve when it reads a book aloud, plays music or
// plays a film: 656 KB, 320 KB and 192 KB. An area which has served since the console was started is left alone.
// An emulator should then ask malloc() for its large buffers, rather than keep room for them in its variables: the memory that it
// does not need stays available.
//
// An application linked with dingoo-large.xn instead of dingoo.xn has these two parts in one piece: 9.25 MB for its code, its
// variables and these blocks.
//
// malloc_largest() returns the size of the largest block which can be taken now, to the nearest 4 KB below, and
// malloc_available() what can be taken in all, in blocks of 4 KB or more. They ask the firmware for blocks and give them back
// at once: to be called when the application chooses the size of its large buffers, not often. The firmware and the other tasks
// take their memory from the same place.
extern size_t malloc_largest(void);
extern size_t malloc_available(void);

// Gives another part of the memory to malloc(), for a program that knows that nothing else uses it. It is taken when the firmware
// has none left, until the program ends. Returns 0, and leaves this memory alone, if it is too small, if a part of it has been
// given already, or if malloc() has too many such blocks.
extern int malloc_add(void* inStart, size_t inSize);

#ifdef __cplusplus
}
#endif

#endif
