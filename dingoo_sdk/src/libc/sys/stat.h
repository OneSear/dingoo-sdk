#ifndef __stat_h__
#define __stat_h__

#ifdef __cplusplus
extern "C"
{
#endif
    
#include <time.h>
#include <sys/types.h>

typedef unsigned int mode_t;

    
struct stat {
    mode_t    st_mode;    /* protection */
    off_t     st_size;    /* total size, in bytes */
    time_t    st_mtime;   /* time of last modification */
    int FAKE_STAT; /* this is not a copy/paste of a posix struct, this is bare min for some apps */
};

#define S_IFDIR     FSYS_ATTR_DIR
#define S_IFREG     FSYS_ATTR_FILE

#define S_ISREG(m) ((m) & S_IFREG)
#define S_ISDIR(m) ((m) & S_IFDIR)
// The card has nothing else.
#define S_ISCHR(m) 0
#define S_ISBLK(m) 0
#define S_ISFIFO(m) 0
#define S_ISLNK(m) 0
#define S_ISSOCK(m) 0

/*
** Permissions, for the mode that open() and mkdir() are given and ignore: the files of the card have none.
** st_mode never tells them: it holds the attributes of the file, of which only S_IFDIR and S_IFREG have a name here.
*/
#define S_IRWXU 0700
#define S_IRUSR 0400
#define S_IWUSR 0200
#define S_IXUSR 0100
#define S_IRWXG 0070
#define S_IRGRP 0040
#define S_IWGRP 0020
#define S_IXGRP 0010
#define S_IRWXO 0007
#define S_IROTH 0004
#define S_IWOTH 0002
#define S_IXOTH 0001


int mkdir(const char *path, mode_t mode);
int stat(const char *path, struct stat *buf);
/* For a file of open(): st_mode is S_IFREG, st_size is its size, and st_mtime is 0 because nothing tells its date. */
int fstat(int fildes, struct stat *buf);

#ifdef __cplusplus
}
#endif

#endif
