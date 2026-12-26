#include <dingoo/entry.h>
int entry_c(void) { return (int)sizeof(__to_unicode_le("a")[0]); }
