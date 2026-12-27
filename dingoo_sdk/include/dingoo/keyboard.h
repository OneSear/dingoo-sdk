#ifndef __keyboard_h__
#define __keyboard_h__

#ifdef __cplusplus
extern "C"
{
#endif

typedef struct {
	unsigned long pressed;
	unsigned long released;
	unsigned long status;
} KEY_STATUS;

// The firmware of the A320 reads the keys 20 ms after the first one goes down, then every 20 ms as long as one is held:
// status is what it found at that moment, pressed and released what changed then.
//extern void kbd_get_status(KEY_STATUS* ks);
extern void _kbd_get_status(KEY_STATUS* ks);

// The same bits as status, read from the pins of the processor: the keys held at this very moment. The firmware goes on
// reading them on its side. The keys aren't filtered: a contact may bounce for a few milliseconds when a key moves.
extern unsigned long _kbd_read_now(void);

#ifdef __cplusplus
}
#endif

#endif
