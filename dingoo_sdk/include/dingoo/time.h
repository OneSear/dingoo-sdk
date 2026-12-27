#ifndef __dingoo_time_h__
#define __dingoo_time_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <dingoo/ucos2.h>

// Returns the number of ticks since the start of the system, like OSTimeGet(), and gives in outFraction the part of the next
// tick which has already gone, out of 2^32. On the A320 it reads the timer which makes the ticks. This part is always 0 if this
// timer can't be found, and on the CC1800. clock(), gettimeofday() and SDL_GetTicks() use this function.
extern uint32_t _ticks_get(uint32_t* outFraction);

extern unsigned int GetTickCount();
#define GetTickCount_Resolution 1000000
// The macro below fixes the problems with GetTickCount, but the function shouldn't be used.
extern unsigned int _tick_count_get();
#define GetTickCount() _tick_count_get()

extern void detect_clock();

extern void udelay(uint32_t);
extern void mdelay(uint32_t);

extern void delay_ms(uint32_t);

#ifdef __cplusplus
}
#endif

#endif
