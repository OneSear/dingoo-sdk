#ifndef __jz4740_cpu_h__
#define __jz4740_cpu_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

// Sets the clock of the core, in Hz, and the other ones along with it. The memory and the buses get what the firmware gives
// them: a third of it, or more for a slow core, as long as it isn't above their clock at the first call (112 MHz). The memory
// card and the screen run as fast as they did at the first call, or a bit slower. The firmware uses 336 MHz, and 360 MHz to
// play videos; its own function accepts up to 420 MHz.
extern bool cpu_clock_set(uintptr_t inCore);
// The same, with a limit for the clock of the memory and of the buses: they get the largest clock which divides the one of the
// core by 1, 2, 3, 4, 6, 8... without exceeding it. cpu_clock_set_bus(432000000, 112000000) makes the core faster, and leaves
// the memory at 108 MHz, below the 112 MHz of the firmware.
extern bool cpu_clock_set_bus(uintptr_t inCore, uintptr_t inBusMax);
// Brings back the clocks found at the first change, those of the firmware. This is also done when the application ends.
extern void cpu_clock_reset();
extern void cpu_clock_get(uintptr_t* outCore, uintptr_t* outMem);

#ifdef __cplusplus
}
#endif

#endif
