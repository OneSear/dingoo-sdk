#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdbool.h>
#include <string.h>
#include <errno.h>
#include <dingoo/ucos2.h>
#include "fcntl.h"


extern _fd_t* _fd_list; // from stdio.c
extern int    _fd_count;

int open(const char* path, int oflag, ... ) {
	int  tempAccess = (oflag & O_ACCMODE);
	bool tempExists = true;

	if((tempAccess == 0) || (oflag & _O_UNSUPPORTED)) {
		errno = EINVAL;
		return -1;
	}

	if((tempAccess != O_RDONLY) || (oflag & O_CREAT)) {
		FILE* tempTest = fopen(path, "rb");
		tempExists = (tempTest != NULL);
		if(tempExists)
			fclose(tempTest);
		if(tempExists && (oflag & O_CREAT) && (oflag & O_EXCL)) {
			errno = EEXIST;
			return -1;
		}
		if(!tempExists && !(oflag & O_CREAT)) {
			errno = ENOENT;
			return -1;
		}
	}

	bool        tempErase = (!tempExists || ((oflag & O_TRUNC) && (tempAccess != O_RDONLY)));
	const char* tempMode;
	if(tempAccess == O_RDONLY)
		tempMode = "rb";
	else if(oflag & O_APPEND)
		tempMode = (tempAccess == O_RDWR ? "ab+" : "ab");
	else if(tempErase)
		tempMode = (tempAccess == O_RDWR ? "wb+" : "wb");
	else
		tempMode = "rb+"; // "wb" would erase the file.

	FILE* tempFile;
	if(tempErase && (tempMode[0] != 'w')) {
		tempFile = fopen(path, "wb");
		if(tempFile != NULL)
			fclose(tempFile);
	}
	tempFile = fopen(path, tempMode);
	if(tempFile == NULL)
		return -1; // fopen() has set errno.

	int fd = _fd_add(tempFile, oflag);
	if(fd < 0)
		fclose(tempFile);
	return fd;
}

// Gives a descriptor to a stream, or returns -1 if the list of the descriptors can't grow.
int _fd_add(FILE* inStream, int inFlags) {
	// Two tasks may open files at the same time: the list only changes while the interrupts are off.
	while(true) {
		uint32_t tempStatus = OSCPUSaveSR();
		int      tempCount  = _fd_count;
		int      i;
		for(i = 0; (i < tempCount) && (_fd_list[i].stream != NULL); i++);
		if(i < tempCount) {
			_fd_list[i].stream = inStream;
			_fd_list[i].flags  = inFlags;
		}
		OSCPURestoreSR(tempStatus);
		if(i < tempCount)
			return i;

		int    tempLonger = (tempCount == 0 ? 8 : (tempCount << 1));
		_fd_t* tempList   = (_fd_t*)calloc(tempLonger, sizeof(_fd_t));
		if(tempList == NULL) {
			errno = ENOMEM;
			return -1;
		}
		tempStatus = OSCPUSaveSR();
		if(_fd_count == tempCount) { // Otherwise, another task has just made the list longer.
			_fd_t* tempOld = _fd_list;
			memcpy(tempList, tempOld, (tempCount * sizeof(_fd_t)));
			_fd_list  = tempList;
			_fd_count = tempLonger;
			tempList  = tempOld;
		}
		OSCPURestoreSR(tempStatus);
		free(tempList);
	}
}

int fcntl(int fildes, int cmd, ...) {
	int   arg=0;
	void* flock=NULL;
    
	if((fildes < 0) || (fildes >= _fd_count) || (_fd_list[fildes].stream == NULL)) {
		errno = EBADF;
		return -1;
	}
	if((cmd <= 0) || (cmd > _F_LAST)) {
		errno = EINVAL;
		return -1;
	}

	va_list ap;

	switch(cmd) {
		case F_SETFD:
		case F_SETFL:
		case F_SETOWN:
			va_start(ap, cmd);
			arg = va_arg(ap, int);
			va_end(ap);
			break;
		case F_GETLK:
		case F_SETLK:
			va_start(ap, cmd);
			flock = va_arg(ap, void*);
			va_end(ap);
			break;
	}

	switch(cmd) {
		case F_DUPFD: // Duplicate file descriptors not supported.
			errno = EINVAL;
			return -1;
		case F_GETFD:
			return (_fd_list[fildes].flags & _F_FILE_DESC);
		case F_SETFD:
			arg &= _F_FILE_DESC;
			_fd_list[fildes].flags &= ~_F_FILE_DESC;
			_fd_list[fildes].flags |= arg;
			return 0;
		case F_GETFL:
			return (_fd_list[fildes].flags & (O_ACCMODE | _O_FILE_STATUS));
		case F_SETFL:
			// The other bits, as the mode of access, are ignored. The place where write() writes is chosen when the file is opened.
			arg &= _O_FILE_STATUS;
			if((arg & _O_UNSUPPORTED) || ((arg ^ _fd_list[fildes].flags) & O_APPEND)) {
				errno = EINVAL;
				return -1;
			}
			_fd_list[fildes].flags &= ~_O_FILE_STATUS;
			_fd_list[fildes].flags |= arg;
			return 0;
		case F_GETOWN:
		case F_SETOWN:
			errno = EINVAL;
			return -1;
		case F_GETLK:
		case F_SETLK:
		case F_SETLKW:
			return -1;
	}

	errno = EINVAL;
	return -1;
}
