/* Chaque en-tête suffit à ce qu'il déclare : off_t, fseeko() et ftello() avec <stdio.h> seul, strcasecmp() et strncasecmp()
 * avec <string.h> seul, et <sys/ioctl.h>, qui est vide, se laisse inclure. */
#include <stdio.h>
#include <sys/ioctl.h>

off_t position_with_stdio_only(FILE* f) {
	off_t where = ftello(f);
	return fseeko(f, where, SEEK_SET) == 0 ? where : (off_t)-1;
}

#include <string.h>

int compare_with_string_only(const char* a, const char* b) { return strcasecmp(a, b) == 0 && strncasecmp(a, b, 2) == 0; }
