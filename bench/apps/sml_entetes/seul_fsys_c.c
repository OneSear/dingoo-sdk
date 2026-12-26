#include <dingoo/fsys.h>
int fsys_c(void) { return fsys_fopen("absent.txt", "rb") == 0; }
