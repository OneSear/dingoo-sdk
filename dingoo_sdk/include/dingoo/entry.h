#ifndef __entry_h__
#define __entry_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stddef.h>
#include <stdint.h>

// main() runs on the stack of the task of the firmware which starts the application: 64 KB on the A320, with tables of the
// system just below, which an overflow destroys. An application which needs more writes APP_STACK_SIZE(bytes); once, outside
// of any function: main() then runs on a stack of this size, taken from the memory of the firmware when the application
// starts, and given back when it ends.
#ifdef __cplusplus
#define APP_STACK_SIZE(inBytes) extern "C" const uintptr_t _app_stack_size = (inBytes)
#else
#define APP_STACK_SIZE(inBytes) const uintptr_t _app_stack_size = (inBytes)
#endif

// Tells what the firmware wants from the application, and takes no argument on the A320: -1 when the USB cable is plugged,
// -2 when X has been held for 0.9 s, then every 0.1 s, 0 otherwise. An application leaves when it gets a negative value.
// This function is also where the firmware does its own work while an application runs: switching the console off with the
// POWER slider or when the battery is empty, the warning of a low battery, a memory card put in or taken out. An application
// which never calls it has none of these: call it about once per image, as the emulators of the maker do, even to ignore
// its result.
extern int _sys_judge_event(void*);

extern wchar_t* __to_unicode_le(char*);
extern char*    __to_locale_ansi(wchar_t*);

#ifdef __cplusplus
}
#endif

#endif
