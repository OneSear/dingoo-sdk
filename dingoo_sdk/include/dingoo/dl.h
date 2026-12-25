#ifndef __dl_h__
#define __dl_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stddef.h>

/*
** Files stored in the application by elf2app, at the end of the .app file.
** The simplest way to read them is fopen("res:name", "rb"), see stdio.h.
*/

// The application that is running.
extern void* get_dl_handle(void);

/*
** Opens a file stored in the application. Its name has no folder, and is in lower case.
** The official applications always give 0 for the two other parameters.
** Returns NULL if there is no such file.
*/
extern void* dl_res_open(void* inHandle, int inUnknown0, const char* inName, int inUnknown1);
extern int   dl_res_get_size(void* inResource);

/*
** Reads the file. The size and the count have the same meaning as in fread().
** The official applications always read the whole file at once, and ignore the result.
*/
extern int   dl_res_get_data(void* inResource, void* outData, size_t inSize, size_t inCount);
extern int   dl_res_close(void* inResource);

#ifdef __cplusplus
}
#endif

#endif
