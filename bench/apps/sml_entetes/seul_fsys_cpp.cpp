#include <dingoo/fsys.h>
extern "C" int fsys_cpp(void) { return fsys_fopen("absent.txt", "rb") == 0; }
