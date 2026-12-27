#include "unistd.h"
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <fcntl.h>
#include <ctype.h>
#include <sys/types.h>
#include <sys/stat.h>


extern _fd_t* _fd_list;
extern int    _fd_count;
extern int    _file_sync(FILE* stream); // from stdio.c



// The stream of a descriptor, or NULL and EBADF.
static FILE* _fd_stream(int inFile) {
    if((inFile >= 0) && (inFile < _fd_count) && (_fd_list[inFile].stream != NULL))
        return _fd_list[inFile].stream;
    errno = EBADF;
    return NULL;
}

int close(int fildes) {
    FILE* tempFile = _fd_stream(fildes);
    if(tempFile == NULL)
        return -1;
    if(fclose(tempFile) != EOF) // It also empties the slot.
        return 0;
    errno = EIO;
    return -1;
}



off_t lseek(int fildes, off_t offset, int whence) {
    FILE* tempFile = _fd_stream(fildes);
    if((tempFile == NULL) || (fseek(tempFile, offset, whence) != 0))
        return (off_t)-1;
    return (off_t)ftell(tempFile); // TODO - Change to ftello when complete.
}



ssize_t read(int fildes, void* buf, size_t nbyte) {
    FILE* tempFile = _fd_stream(fildes);
    if(tempFile == NULL)
        return -1;
    if(nbyte == 0)
        return 0;
    ssize_t tempRead = fread(buf, 1, nbyte, tempFile);
    if((tempRead == 0) && ferror(tempFile)) {
        errno = EIO;
        return -1;
    }
    return tempRead;
}

ssize_t write(int fildes, const void* buf, size_t nbyte) {
    FILE* tempFile = _fd_stream(fildes);
    if(tempFile == NULL)
        return -1;
    if(nbyte == 0)
        return 0;
    ssize_t tempWrite = fwrite(buf, 1, nbyte, tempFile);
    if(tempWrite == 0) {
        errno = ((_fd_list[fildes].flags & O_ACCMODE) == O_RDONLY ? EBADF : ENOSPC);
        return -1;
    }
    return tempWrite;
}

extern char* _app_path;

// Without a buffer, gives a block to free, as most of the C libraries do.
char *getcwd(char *buf, size_t size) {
    if((size == 0) && (buf != NULL)) {
        errno = EINVAL;
        return NULL;
    }

    // _app_path ends with a separator, that is only wanted at the root of a drive (A:\, B:\).
    size_t tempLen = strlen(_app_path);
    if((tempLen > 3) && (_app_path[tempLen - 1] == '\\'))
        tempLen--;
    if((size != 0) && (size <= tempLen)) {
        errno = ERANGE;
        return NULL;
    }

    if(buf == NULL) {
        buf = (char*)malloc(size != 0 ? size : (tempLen + 1));
        if(buf == NULL) {
            errno = ENOMEM;
            return NULL;
        }
    }
    memcpy(buf, _app_path, tempLen);
    buf[tempLen] = '\0';
    return buf;
}

/*
** chdir()
**
** Upon successful completion, a value of 0 is returned.  Otherwise, a value
** of -1 is returned
*/
int chdir(const char *path)
{
    char        tempPath[FILENAME_MAX]; // The size of _app_path.
    struct stat tempStat;
    size_t      tempLen;

    if(path == NULL) {
        errno = EINVAL;
        return -1;
    }

    /* first make a special handling for ".." */
    if(strcmp(path, "..") == 0) {
        tempLen = strlen(_app_path);
        memcpy(tempPath, _app_path, (tempLen + 1));
        if(tempLen > 3) {
            for(tempLen--; (tempLen > 3) && (tempPath[tempLen - 1] != '\\'); tempLen--);
        } else {
            /* change A:\ to b:\ and vice versa*/
            tempPath[0] = (tolower(tempPath[0]) == 'a' ? 'b' : 'a');
        }
        tempPath[tempLen] = '\0';
    } else {
        /* attempt to sanitize the path */
        char* tempReal = realpath(path, NULL);
        if(tempReal == NULL)
            return -1;
        tempLen = strlen(tempReal);
        if(tempLen < (FILENAME_MAX - 1))
            memcpy(tempPath, tempReal, (tempLen + 1));
        free(tempReal);
        if(tempLen >= (FILENAME_MAX - 1)) {
            errno = ENAMETOOLONG;
            return -1;
        }

        /*  ensure there is a (single) trailing slash on the path */
        while((tempLen > 1) && (tempPath[tempLen - 1] == '\\'))
            tempLen--;
        tempPath[tempLen++] = '\\';
        tempPath[tempLen]   = '\0';
    }

    /*
    ** make sure sanitized path is a directory
    ** NOTE stat() makes calls to _file_path() (which may use _app_path)
    */
    if(stat(tempPath, &tempStat) != 0)
        return -1;
    if(!S_ISDIR(tempStat.st_mode)) {
        errno = ENOTDIR;
        return -1;
    }
    memcpy(_app_path, tempPath, (tempLen + 1));
    return 0;
}

int isatty(int fildes)
{
    if((fildes < 0) || (fildes >= _fd_count) || (_fd_list[fildes].stream == NULL)) {
        errno = EBADF;
    }
    else
    {
        errno = ENOTTY;
    }
    return 0;
}

int fsync(int fildes)
{
    if((fildes < 0) || (fildes >= _fd_count) || (_fd_list[fildes].stream == NULL)) {
        errno = EBADF;
        return -1;
    }
    if(_file_sync(_fd_list[fildes].stream) != 0) {
        errno = EIO;
        return -1;
    }
    return 0;
}

/*
** dup()
**
** A second descriptor would keep the FILE that close() frees with the first one. As with fcntl(F_DUPFD), there is none.
*/
int dup(int fildes)
{
    if((fildes < 0) || (fildes >= _fd_count) || (_fd_list[fildes].stream == NULL)) {
        errno = EBADF;
        return -1;
    }
    errno = ENOSYS;
    return -1;
}

/*
** access()
**
** The files of the card have no permissions: what exists can be read, written and searched.
** A file is one that can be opened, as for open(). stat() tells whether the path is a folder.
*/
int access(const char *path, int amode)
{
    struct stat st;

    if((amode & ~(R_OK | W_OK | X_OK)) != 0) {
        errno = EINVAL;
        return -1;
    }

    FILE* tempFile = fopen(path, "rb");
    if(tempFile != NULL) {
        fclose(tempFile);
        return 0;
    }
    if((stat(path, &st) == 0) && S_ISDIR(st.st_mode))
        return 0;

    errno = ENOENT;
    return -1;
}
