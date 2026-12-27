#include <sys/stat.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>

extern _fd_t* _fd_list; // from stdio.c
extern int    _fd_count;

// The firmware only tells the size of an open file by where it ends: the position goes there, then comes back. Nothing tells
// its date, so st_mtime is 0.
int fstat(int fildes, struct stat* buf) {
	if((fildes < 0) || (fildes >= _fd_count) || (_fd_list[fildes].stream == NULL)) {
		errno = EBADF;
		return -1;
	}

	FILE*    tempFile = _fd_list[fildes].stream;
	int      tempEnd  = feof(tempFile);
	long int tempPos  = ftell(tempFile);
	if((tempPos < 0) || (fseek(tempFile, 0, SEEK_END) != 0)) {
		errno = EIO;
		return -1;
	}
	long int tempSize = ftell(tempFile);
	fseek(tempFile, tempPos, SEEK_SET);
	// fseek() has cleared what feof() tells. At the end of the file, reading sets it again, and reads nothing.
	if(tempEnd && (fgetc(tempFile) != EOF))
		fseek(tempFile, tempPos, SEEK_SET);
	if(tempSize < 0) {
		errno = EIO;
		return -1;
	}

	memset(buf, 0, sizeof(struct stat));
	buf->st_mode = S_IFREG;
	buf->st_size = (off_t)tempSize;
	return 0;
}
