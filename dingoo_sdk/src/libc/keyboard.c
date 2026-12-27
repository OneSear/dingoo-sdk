#include <dingoo/keyboard.h>

#ifdef MPU_JZ4740
#include <stdint.h>
#include <dingoo/jz4740.h>

// The keys of the A320 are on port D of the processor, START on port C. A pin is low while its key is held.
unsigned long _kbd_read_now(void) {
	uint32_t d = ~REG_GPIO_PXPIN(3);
	uint32_t c = ~REG_GPIO_PXPIN(2);
	return (((d & (1 << 0)) << 31)     // A
	      | ((d & (1 << 1)) << 20)     // B
	      | ((d & (1 << 2)) << 4)      // Y
	      | ((d >> 3) & (1 << 16))     // X, pin 19
	      | ((d & (1 << 6)) << 14)     // Up
	      | (d & (1 << 27))            // Down
	      | ((d & (1 << 5)) << 23)     // Left
	      | (d & (1 << 18))            // Right
	      | ((d >> 6) & (1 << 8))      // L, pin 14
	      | ((d & (1 << 15)) << 14)    // R
	      | ((d >> 7) & (1 << 10))     // SELECT, pin 17
	      | ((c >> 6) & (1 << 11))     // START, pin 17 of port C
	      | ((d >> 22) & (1 << 7)));   // POWER, pin 29
}

#else

unsigned long _kbd_read_now(void) {
	KEY_STATUS tempStatus;
	_kbd_get_status(&tempStatus);
	return tempStatus.status;
}

#endif
