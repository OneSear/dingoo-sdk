#ifndef __dingoo_time_h__
#define __dingoo_time_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <dingoo/ucos2.h>

// Returns the time since the start of the system in hundredths of a second, and gives in outFraction the part of the next
// one which has already gone, out of 2^32. On the A320, the first call starts a timer of the processor that the firmware
// doesn't use (channel 5 of the TCU, from the 12 MHz crystal): the time then has steps of 21 microseconds, whatever the clock
// of the processor. Without this timer it has those of the ticks of the system, 10.01 ms; on the CC1800 the result is
// OSTimeGet() itself. clock(), time(), gettimeofday(), usleep() and SDL_GetTicks() use this function.
extern uint32_t _ticks_get(uint32_t* outFraction);
// Tells whether _ticks_get() has the steps of the timer: true on the A320 once it has been called, unless the timer is found
// not to count.
extern bool     _ticks_fine(void);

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
