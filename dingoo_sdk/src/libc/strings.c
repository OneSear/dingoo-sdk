#include <strings.h>

int ffs(int i) {
	return (i != 0 ? (32 - __builtin_clz(i & -(unsigned int)i)) : 0);
}
