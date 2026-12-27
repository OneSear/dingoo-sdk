#include <stdio.h>

// The positions of the firmware have 32 bits, like long int and off_t: these are fseek() and ftell() under their POSIX names.
int fseeko(FILE* stream, off_t offset, int origin) {
	return fseek(stream, (long int)offset, origin);
}

off_t ftello(FILE* stream) {
	return (off_t)ftell(stream);
}
