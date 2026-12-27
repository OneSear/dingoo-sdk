#ifndef __libc_unistd_h__
#define __libc_unistd_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <sys/types.h>
#include <stdio.h>

#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4

extern int close(int fildes);

extern off_t lseek(int fildes, off_t offset, int whence);

extern ssize_t read(int fildes, void* buf, size_t nbyte);
extern ssize_t write(int fildes, const void* buf, size_t nbyte);

extern int chdir(const char *path);
extern char *getcwd(char *buf, size_t size);

extern int isatty(int fildes);

// These wait for at least the time given: asleep for the whole ticks of the system (10 ms), then awake on the clock.
extern int          usleep(unsigned int useconds);
extern unsigned int sleep(unsigned int seconds);

// Writes what the small writes have left in memory, then asks the firmware to write what it keeps itself.
extern int fsync(int fildes);
// Always fails: two descriptors cannot share a file, which the first close() would free.
extern int dup(int fildes);
// The files of the card have no permissions: whatever amode asks for, a file or a folder that exists passes.
extern int access(const char *path, int amode);

#ifdef __cplusplus
}
#endif

#endif
