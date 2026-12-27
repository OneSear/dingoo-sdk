#ifndef __libc_strings_h__
#define __libc_strings_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stddef.h>
#include <string.h>

extern int ffs(int i);

// Functions of the SDK, also declared in <string.h>. Only the letters without an accent have two cases.
extern int strcasecmp(const char *s1, const char *s2);
extern int strncasecmp(const char *s1, const char *s2, size_t n);

#ifdef __cplusplus
}
#endif

#endif
