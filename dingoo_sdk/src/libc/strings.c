#include <strings.h>

int ffs(int i) {
	return (i != 0 ? (32 - __builtin_clz(i & -(unsigned int)i)) : 0);
}

// The firmware has a strncasecmp() too. No application imports it any more: its address would be written over this function.
int strcasecmp(const char* inStr0, const char* inStr1) {
	return _stricmp(inStr0, inStr1);
}

int strncasecmp(const char* inStr0, const char* inStr1, size_t inLength) {
	return _strnicmp(inStr0, inStr1, inLength);
}
