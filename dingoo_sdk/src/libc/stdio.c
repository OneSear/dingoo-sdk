#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <ctype.h>
#include <locale.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <dingoo/fastmem.h>
#include <dingoo/ucos2.h>
#ifdef MPU_JZ4740
#include <dingoo/dl.h>
#endif



typedef enum {
	_file_type_none, // Nothing can be read or written.
	_file_type_file,
	_file_type_mem
} _file_type_e;

typedef struct {
	_file_type_e type;
	void*        data;
	bool         eof;
	bool         error;        // Some bytes of the buffer could not be written.
	bool         failed;       // The card could not be read. The firmware does not remember it, unlike a card that was removed.
	bool         append;       // The writes always go to the end of the file.
	bool         buffer_none;  // Asked by setbuf(stream, NULL). ungetc() may still allocate a buffer.
	bool         buffer_alloc; // Allocated by _file_buffer_get(), not given to setbuf().
	bool         buffer_write; // The small writes may wait in the buffer.
	bool         buffer_busy;  // The buffer is being written: meanwhile, the writes of the other tasks do without it.
	bool         sync;         // Each write goes to the drive at once: stderr, once freopen() has given it a file.
	bool         internal;     // A file of the firmware, on the z drive. See _file_at_end().
	uint16_t     buffer_out;   // Number of bytes to write. buffer_pos and buffer_len are then 0.
	uint8_t*     buffer;       // Bytes read ahead or written late by the small accesses, NULL until the first one.
	size_t       buffer_pos;   // Next byte that the application will read.
	size_t       buffer_len;   // Number of bytes read from the file.
} _file_t;

// A file in memory is its own buffer, so that it is read like the others. buffer_len is buffer_pos when there is nothing to
// read there: the file is only written, or the position is after its contents.
typedef struct {
	size_t size; // Size of the buffer.
	size_t used; // Size of the contents: nobody has written the bytes that come after them.
	bool   read, write;
} _file_mem_t;



// The standard streams
static _file_t _file_none[4];
FILE*  stdin  = (FILE*)&_file_none[0];
FILE*  stdout = (FILE*)&_file_none[1];
FILE*  stderr = (FILE*)&_file_none[2];
FILE* _serial = (FILE*)&_file_none[3];



extern char* _app_path;

// GameMain() calls it at the end. fopen() sets it, so that the applications without files do not take this code.
void (*_stdio_cleanup)(void) = NULL;

// The open files, closed at the end if the application has not done it. Beyond this number, the writes have no buffer.
#define _FILE_LIST_SIZE 16
static _file_t* _file_list[_FILE_LIST_SIZE];



// Copies a few bytes. Most of the time there are 1, 2 or 4 of them.
static inline void _file_copy(uint8_t* outDest, const uint8_t* inSrc, size_t inSize) {
	if(inSize == 1) {
		outDest[0] = inSrc[0];
	} else if(inSize == 4) {
		__word_anywhere(outDest, 0) = __word_anywhere(inSrc, 0);
	} else if(inSize == 2) {
		uint8_t tempSecond = inSrc[1];
		outDest[0] = inSrc[0];
		outDest[1] = tempSecond;
	} else {
		memcpy(outDest, inSrc, inSize);
	}
}

// Two tasks may write in the same file, and one may stop the other at any instruction, unless the interrupts are off.

// Adds bytes to those that are waiting. Returns false if there is no room, or if the buffer is being written.
static inline bool _file_buffer_add(_file_t* inFile, const void* inPtr, size_t inSize) {
	uint32_t tempStatus = OSCPUSaveSR();
	bool     tempRoom   = (!inFile->buffer_busy && ((inFile->buffer_out + inSize) <= BUFSIZ));
	if(tempRoom) {
		_file_copy(&inFile->buffer[inFile->buffer_out], (const uint8_t*)inPtr, inSize);
		inFile->buffer_out += inSize;
	}
	OSCPURestoreSR(tempStatus);
	return tempRoom;
}

// Changes the position in a file in memory.
static void _file_mem_move(_file_t* inFile, size_t inPos) {
	_file_mem_t* tempFileMem = (_file_mem_t*)inFile->data;
	inFile->buffer_pos = inPos;
	inFile->buffer_len = (tempFileMem->read && (inPos < tempFileMem->used) ? tempFileMem->used : inPos);
}

// Writes the bytes that were waiting in the buffer.
static bool _file_buffer_flush(_file_t* inFile) {
	uint32_t tempStatus = OSCPUSaveSR();
	int      tempOut    = inFile->buffer_out;
	if(tempOut != 0) {
		inFile->buffer_busy = true;
		inFile->buffer_out  = 0;
	}
	OSCPURestoreSR(tempStatus);
	if(tempOut == 0)
		return true;
	bool tempDone = (fsys_fwrite(inFile->buffer, 1, tempOut, (FILE*)inFile->data) == tempOut);
	inFile->buffer_busy = false;
	if(!tempDone)
		inFile->error = true;
	return tempDone;
}

// Returns false if the file must do without a buffer.
static bool _file_buffer_get(_file_t* inFile) {
	if(inFile->buffer == NULL) {
		inFile->buffer       = (uint8_t*)malloc(BUFSIZ);
		inFile->buffer_alloc = (inFile->buffer != NULL);
	}
	return (inFile->buffer != NULL);
}

// Forgets the bytes read ahead, and returns how many of them the application has not read.
static long int _file_buffer_clear(_file_t* inFile) {
	_file_buffer_flush(inFile);
	long int tempAhead = (inFile->buffer_len - inFile->buffer_pos);
	inFile->buffer_pos = 0;
	inFile->buffer_len = 0;
	return tempAhead;
}

// Same, but also puts the file back where the application believes it is.
static void _file_buffer_sync(_file_t* inFile) {
	long int tempAhead = _file_buffer_clear(inFile);
	if(tempAhead != 0)
		fsys_fseek((FILE*)inFile->data, -tempAhead, FSYS_SEEK_CUR);
}

// Is a file at its end? The firmware has another kind of structure for the files of the z drive, smaller than what fsys_feof(),
// fsys_ferror() and fsys_clearerr() expect: the first two would answer at random, and the last one write in a block of someone else.
static bool _file_at_end(_file_t* inFile) {
	FILE* tempFile = (FILE*)inFile->data;
	if(!inFile->internal)
		return fsys_feof(tempFile);
	uint32_t tempPos = fsys_ftell(tempFile); // Maybe out of the file: see fseek().
	if((uint32_t)fsys_fseek(tempFile, 0, FSYS_SEEK_END) <= tempPos)
		return true;
	fsys_fseek(tempFile, tempPos, FSYS_SEEK_SET);
	return false;
}

// Reads a file of the firmware, and returns the number of bytes read.
static size_t _file_read(_file_t* inFile, void* outPtr, size_t inLength) {
	if(_file_at_end(inFile))
		return 0;
	int tempRead = fsys_fread(outPtr, 1, inLength, (FILE*)inFile->data);
	if(tempRead > 0)
		return tempRead;
	inFile->failed = true; // This was not the end of the file.
	return 0;
}



char* _file_path(const char* inPath) {
	if(inPath == NULL)
		return NULL;

	if((inPath[0] == '/') || (inPath[0] == '\\')) {
		// TODO - Fix unix style absolute paths.
		return NULL;
	}

	const char* tempBase = (((inPath[0] != '\0') && (inPath[1] == ':')) ? "" : _app_path);
	uintptr_t   tempLen  = strlen(tempBase);
	char*       tempPath = (char*)malloc(tempLen + strlen(inPath) + 1);
	if(tempPath == NULL)
		return NULL;
	strcpy(tempPath, tempBase);
	strcpy(&tempPath[tempLen], inPath);

	// Copies the path on itself, one name after the other: "." and ".." are resolved, and '\' is the only separator left.
	char* tempIn  = tempPath;
	char* tempOut = tempPath;
	while(*tempIn != '\0') {
		for(tempLen = 0; (tempIn[tempLen] != '\0') && (tempIn[tempLen] != '/') && (tempIn[tempLen] != '\\'); tempLen++);
		bool tempMore = (tempIn[tempLen] != '\0');
		if((tempLen == 2) && (tempIn[0] == '.') && (tempIn[1] == '.')) {
			// Removes the previous name, but not the drive.
			if((tempOut - tempPath) > 3) {
				tempOut--;
				while((tempOut != tempPath) && (tempOut[-1] != '\\'))
					tempOut--;
			}
		} else if((tempLen != 0) && ((tempLen != 1) || (tempIn[0] != '.'))) {
			uintptr_t i;
			for(i = 0; i < tempLen; i++)
				*tempOut++ = tempIn[i];
			if(tempMore)
				*tempOut++ = '\\';
		}
		tempIn += (tempLen + tempMore);
	}
	*tempOut = '\0';

	return tempPath;
}



// Longest path that the firmware can take: it copies it in a block of this size, without any check.
#define _FILE_PATH_MAX 260

// Gives the path to pass to the firmware, in a block to free, or NULL and a value of errno.
char* _file_path_get(const char* inPath) {
	if(inPath == NULL) {
		errno = EINVAL;
		return NULL;
	}
	char* tempPath = _file_path(inPath);
	if(tempPath == NULL)
		tempPath = strdup(inPath);
	if(tempPath == NULL) {
		errno = ENOMEM;
	} else if(strlen(tempPath) > _FILE_PATH_MAX) {
		free(tempPath);
		tempPath = NULL;
		errno = ENAMETOOLONG;
	}
	return tempPath;
}

// The firmware does not say why it refuses to change a file: either it does not exist, or this other reason.
static int _file_refused(const char* inPath, int inReason) {
	struct stat tempStat;
	errno = (stat(inPath, &tempStat) == 0 ? inReason : ENOENT);
	return -1;
}



#ifdef MPU_JZ4740
// Opens a file stored in the application. It is read at once, and kept in memory until fclose().
static FILE* _file_open_resource(const char* inName, const char* inMode) {
	if((inMode[0] != 'r') || (strchr(inMode, '+') != NULL))
		return NULL; // These files can only be read.

	// elf2app stores the names without their folder, and in lower case.
	uintptr_t i, j;
	for(i = 0, j = 0; inName[i] != '\0'; i++) {
		if((inName[i] == '/') || (inName[i] == '\\'))
			j = (i + 1);
	}
	char* tempName = (char*)malloc((i - j) + 1);
	if(tempName == NULL)
		return NULL;
	for(i = 0; inName[j + i] != '\0'; i++)
		tempName[i] = tolower(inName[j + i]);
	tempName[i] = '\0';

	void* tempResource = dl_res_open(get_dl_handle(), 0, tempName, 0);
	free(tempName);
	if(tempResource == NULL)
		return NULL;

	_file_t* tempFile = NULL;
	int      tempSize = dl_res_get_size(tempResource);
	if(tempSize >= 0)
		tempFile = (_file_t*)fmemopen(NULL, (tempSize + 1), "r"); // The file may be empty.
	if(tempFile != NULL) {
		((_file_mem_t*)tempFile->data)->size = tempSize;
		((_file_mem_t*)tempFile->data)->used = tempSize;
		tempFile->buffer_len = tempSize;
		if(tempSize != 0)
			dl_res_get_data(tempResource, tempFile->buffer, 1, tempSize);
	}
	dl_res_close(tempResource);
	return (FILE*)tempFile;
}
#endif

static void _file_list_close(void) {
	uintptr_t i;
	for(i = 0; i < _FILE_LIST_SIZE; i++) {
		if(_file_list[i] != NULL)
			fclose((FILE*)_file_list[i]);
	}
}

// Replaces a file by another one, NULL being a free place.
static bool _file_list_replace(_file_t* inOld, _file_t* inNew) {
	uint32_t  tempStatus = OSCPUSaveSR();
	uintptr_t i;
	for(i = 0; (i < _FILE_LIST_SIZE) && (_file_list[i] != inOld); i++);
	if(i < _FILE_LIST_SIZE)
		_file_list[i] = inNew;
	OSCPURestoreSR(tempStatus);
	return (i < _FILE_LIST_SIZE);
}

static void* _file_open_checked(const char* inPath, const char* inMode) {
	void* tempFile = (void*)fsys_fopen(inPath, inMode);
	if(tempFile == (void*)-1) { // The firmware has no memory left.
		errno = ENOMEM;
		return NULL;
	}
	if(tempFile == NULL)
		errno = (inMode[0] == 'r' ? ENOENT : EACCES);
	return tempFile;
}

#ifdef MPU_JZ4740

// Opens a file of the firmware, whose modes are not those of C:
// - with '+', it never empties the file, even after 'w': the file is emptied first, then opened again;
// - it copies the mode in 10 bytes without any check: it only gets the few modes below;
// - 'f', for a file which is only read, makes it keep the place of each cluster of the file: without it, going back in a
//   large file follows the whole chain of its clusters again.
static void* _file_open(const char* inPath, const char* inMode) {
	bool  tempBoth = (strchr(inMode, '+') != NULL);
	void* tempFile;
	switch(inMode[0]) {
		case 'r':
			if(tempBoth)
				return _file_open_checked(inPath, "rb+");
			tempFile = _file_open_checked(inPath, "rbf");
			return (tempFile != NULL ? tempFile : _file_open_checked(inPath, "rb"));
		case 'w':
			tempFile = _file_open_checked(inPath, "wb");
			if(!tempBoth || (tempFile == NULL))
				return tempFile;
			fsys_fclose((FILE*)tempFile);
			return _file_open_checked(inPath, "rb+");
		case 'a':
			return _file_open_checked(inPath, (tempBoth ? "ab+" : "ab"));
		default:
			errno = EINVAL;
			return NULL;
	}
}
#else
#define _file_open _file_open_checked
#endif

FILE* fopen(const char* filename, const char* mode) {
	if(strcmp(filename, "COM0") == 0)
		return _serial;
#ifdef MPU_JZ4740
	if(strncmp(filename, "res:", 4) == 0) {
		FILE* tempResource = _file_open_resource(&filename[4], mode);
		if(tempResource == NULL)
			errno = ENOENT;
		return tempResource;
	}
#endif

	char* tempPath = _file_path_get(filename);
	if(tempPath == NULL)
		return NULL;
	_file_t* tempFile = (_file_t*)malloc(sizeof(_file_t));
	if(tempFile == NULL) {
		free(tempPath);
		errno = ENOMEM;
		return NULL;
	}

	memset(tempFile, 0, sizeof(_file_t));
	tempFile->type     = _file_type_file;
	tempFile->internal = ((tempPath[0] == 'z') || (tempPath[0] == 'Z'));
	if(tempFile->internal && ((mode[0] != 'r') || (strchr(mode, '+') != NULL)))
		errno = EROFS; // The console needs these files to start.
	else
		tempFile->data = _file_open(tempPath, mode);
	free(tempPath);
	if(tempFile->data == NULL) {
		free(tempFile);
		return NULL;
	}

	tempFile->append       = (mode[0] == 'a');
	tempFile->buffer_write = (_file_list_replace(NULL, tempFile) && ((mode[0] != 'r') || (strchr(mode, '+') != NULL)));
	if(tempFile->buffer_write)
		_file_buffer_get(tempFile); // Not at the first write, that two tasks may do at the same time.
	_stdio_cleanup = _file_list_close;

	return (FILE*)tempFile;
}

// The files of open()
_fd_t* _fd_list  = NULL;
int    _fd_count = 0;

static int _fd_find(FILE* f);

// dup() makes several descriptors for one stream. Descriptor inFd is closed, or the one for which fdopen() has given the stream if inFd
// is -1. Returns true when others still have this stream, which has to stay open for them. Otherwise, it has no descriptor any more.
bool _fd_leave(FILE* inStream, int inFd) {
	uint32_t tempStatus = OSCPUSaveSR(); // Another task may make the list longer.
	int      tempCount  = 0;
	int      i;
	for(i = 0; i < _fd_count; i++) {
		if(_fd_list[i].stream == inStream) {
			tempCount++;
			if((inFd < 0) && (_fd_list[i].flags & _F_STREAM))
				inFd = i;
		}
	}
	bool tempShared = ((tempCount > 1) && (inFd >= 0));
	for(i = 0; i < _fd_count; i++) {
		if((_fd_list[i].stream == inStream) && (!tempShared || (i == inFd)))
			_fd_list[i].stream = NULL;
	}
	OSCPURestoreSR(tempStatus);
	return tempShared;
}

static bool _file_is_standard(const _file_t* inFile) {
	return ((inFile >= &_file_none[0]) && (inFile <= &_file_none[3]));
}

int fclose(FILE* stream) {
	_file_t* tempFile = (_file_t*)stream;
	if(tempFile->type == _file_type_none)
		return 0;

	if(_fd_leave(stream, -1))
		return fflush(stream);

	int res = 0;
	if(tempFile->type == _file_type_file) {
		_file_buffer_flush(tempFile);
		_file_list_replace(tempFile, NULL);
		res = fsys_fclose((FILE*)tempFile->data);
		if(tempFile->error)
			res = EOF;
	}

	if(tempFile->buffer_alloc)
		free(tempFile->buffer);
	if(_file_is_standard(tempFile))
		memset(tempFile, 0, sizeof(_file_t)); // The stream writes nowhere again.
	else
		free(tempFile);
	return res;
}

// The console shows nothing of what printf() and the error messages write. freopen("log.txt", "w", stdout) sends them to a
// file, like any stream. Each write to stderr then goes to the drive at once, which is slow, so that the last message is
// there even if the application stops for good. The bytes of the other streams wait until fclose() or fsync().
FILE* freopen(const char* filename, const char* mode, FILE* stream) {
	_file_t* tempFile = (_file_t*)stream;
	if(tempFile == NULL)
		return NULL;

	// The stream leaves its file and keeps its structure. This file is closed first: the new one may be the same, and the
	// firmware only writes the size of a file in its folder when it closes it.
	uint32_t tempStatus = OSCPUSaveSR();
	int      fd;
	while((fd = _fd_find(stream)) >= 0)
		_fd_list[fd].stream = NULL;
	OSCPURestoreSR(tempStatus);
	if(tempFile->type == _file_type_file) {
		_file_buffer_flush(tempFile);
		_file_list_replace(tempFile, NULL);
		fsys_fclose((FILE*)tempFile->data);
	}
	if(tempFile->buffer_alloc)
		free(tempFile->buffer);
	memset(tempFile, 0, sizeof(_file_t));

	_file_t* tempNew = (filename != NULL ? (_file_t*)fopen(filename, mode) : NULL);
	if((tempNew == NULL) || (tempNew->type != _file_type_file)) {
		if(tempNew != NULL)
			fclose((FILE*)tempNew);
		if(!_file_is_standard(tempFile))
			free(tempFile);
		return NULL;
	}

	tempStatus = OSCPUSaveSR();
	*tempFile = *tempNew;
	if(tempFile == &_file_none[2]) {
		tempFile->sync         = true;
		tempFile->buffer_write = false;
	}
	_file_list_replace(tempNew, tempFile);
	OSCPURestoreSR(tempStatus);
	free(tempNew);
	return stream;
}

FILE *fdopen(int fd, const char *mode) {
    if ((fd < 0) || (fd >= _fd_count) || (_fd_list[fd].stream == NULL))
    	return NULL;
    switch (_fd_list[fd].flags & 3)
    {
    	case O_RDONLY:
        	if (strchr(mode, 'w') != NULL)
                	return NULL;
        	break;
        case O_WRONLY:
        	if (strchr(mode, 'r') != NULL)
                	return NULL;
        	break;
        case O_RDWR:
        	break;
        default:
        	return NULL;
    }
    _fd_list[fd].flags |= _F_STREAM;
    return _fd_list[fd].stream;
}

static int _fd_find(FILE* f) {
    int fd;
    for (fd=0; fd < _fd_count; ++fd)
    {
    	if (_fd_list[fd].stream == f)
        {
        	return fd;
        }
    }
    return -1;
}

// A file of fopen() gets its descriptor when it is first asked for, so that fstat(fileno(f)) and fsync(fileno(f)) work.
int fileno(FILE *f) {
	int fd = _fd_find(f);
	if((fd < 0) && (f != NULL) && (((_file_t*)f)->type == _file_type_file))
		fd = _fd_add(f, O_RDWR);
	return fd;
}

// Writes on the drive the bytes of a stream which wait in memory, in this library then in the firmware.
int _file_sync(FILE* stream) {
	_file_t* tempFile = (_file_t*)stream;
	if(fflush(stream) != 0)
		return EOF;
	if((tempFile->type == _file_type_file) && (fsys_flush_cache((FILE*)tempFile->data) < 0))
		return EOF;
	return 0;
}

// NULL means that there must be no buffer.
void setbuf(FILE *stream, char *buf) {
	_file_t* tempFile = (_file_t*)stream;
	if((tempFile == NULL) || (tempFile->type != _file_type_file))
		return;

	_file_buffer_sync(tempFile);
	if(tempFile->buffer_alloc)
		free(tempFile->buffer);
	tempFile->buffer_alloc = false;
	tempFile->buffer_none  = (buf == NULL);
	tempFile->buffer       = (uint8_t*)buf;
}

// The buffer always has BUFSIZ bytes: a smaller one is not used. A line must not wait in it, so _IOLBF means no buffer.
__attribute__((weak)) int setvbuf(FILE* stream, char* buf, int mode, size_t size) {
	if((mode != _IOFBF) && (mode != _IOLBF) && (mode != _IONBF))
		return -1;
	setbuf(stream, (size >= BUFSIZ ? buf : NULL));
	if(stream != NULL)
		((_file_t*)stream)->buffer_none = (mode != _IOFBF);
	return 0;
}


#ifdef MPU_JZ4740
int _fseek(FILE* stream, long int offset, int origin) {
#else
int fseek(FILE* stream, long int offset, int origin) {
#endif
	_file_t* tempFile = (_file_t*)stream;

	if(tempFile->type == _file_type_file)
	{
		// A move inside the bytes read ahead does not need the firmware.
		if((tempFile->buffer_len != 0) && (origin != FSYS_SEEK_END)) {
			long int tempMove = (origin == FSYS_SEEK_SET ? (offset - ftell(stream)) : offset);
			if((tempFile->buffer_pos + tempMove) <= tempFile->buffer_len) {
				tempFile->buffer_pos += tempMove;
				tempFile->eof = false;
				return 0;
			}
		}

		// The firmware takes a place before the beginning of the file for one after its end, and goes to the end.
		long int tempFrom = ftell(stream);
		if(((origin != FSYS_SEEK_SET) && (origin != FSYS_SEEK_CUR) && (origin != FSYS_SEEK_END))
				|| ((origin == FSYS_SEEK_SET) && (offset < 0)) || ((origin == FSYS_SEEK_CUR) && ((tempFrom + offset) < 0))) {
			errno = EINVAL;
			return -1;
		}

		long int tempAhead = _file_buffer_clear(tempFile);
		if(origin == FSYS_SEEK_CUR)
			offset -= tempAhead;
		// On the z drive, a place counted from the end of the file may be out of it, even before its beginning.
		int pos = fsys_fseek((FILE*)tempFile->data, offset, origin);
		if((pos < 0) && !tempFile->internal) { // The card was removed.
			errno = EIO;
			return -1;
		}
		if((origin == FSYS_SEEK_END) && (offset < 0) && _file_at_end(tempFile)) {
			fsys_fseek((FILE*)tempFile->data, tempFrom, FSYS_SEEK_SET);
			errno = EINVAL;
			return -1;
		}
		if((origin == FSYS_SEEK_SET) && (pos != offset)) // The firmware does not go past the end of the file.
			return -1;
		tempFile->eof = false;
		return 0;
	}

	if(tempFile->type == _file_type_mem) {
		_file_mem_t* tempFileMem = (_file_mem_t*)tempFile->data;

		intptr_t tempOffset;
		switch(origin) {
			case SEEK_SET:
				tempOffset = offset;
				break;
			case SEEK_CUR:
				tempOffset = tempFile->buffer_pos + offset;
				break;
			case SEEK_END:
				tempOffset = tempFileMem->used + offset;
				break;
			default:
				return -1;
		}

		if((tempOffset < 0) || ((size_t)tempOffset > tempFileMem->size)) {
			errno = EINVAL;
			return -1;
		}

		_file_mem_move(tempFile, tempOffset);
		tempFile->eof = false;
		return 0;
	}

	return -1;
}

long int ftell(FILE* stream) {
	_file_t* tempFile = (_file_t*)stream;

	if(tempFile->type == _file_type_file) {
		if(tempFile->append)
			_file_buffer_flush(tempFile);
		long int tempPos = fsys_ftell((FILE*)tempFile->data);
		return (tempPos < 0 ? tempPos
				: (long int)(tempPos - (tempFile->buffer_len - tempFile->buffer_pos) + tempFile->buffer_out));
	}

	return (tempFile->type == _file_type_mem ? (long int)tempFile->buffer_pos : -1);
}



__attribute__((weak)) int fgetpos(FILE* stream, fpos_t* pos) {
	*pos = ftell(stream);
	return (*pos < 0 ? -1 : 0);
}

__attribute__((weak)) int fsetpos(FILE* stream, const fpos_t* pos) {
	return fseek(stream, *pos, SEEK_SET);
}



int ferror(FILE* stream) {
	_file_t* tempFile = (_file_t*)stream;

	if(tempFile->type == _file_type_file)
		return ((tempFile->error || tempFile->failed) ? 1 : (tempFile->internal ? 0 : fsys_ferror((FILE*)tempFile->data)));

	return 0;
}

int feof(FILE* stream) {
	return (((_file_t*)stream)->eof ? 1 : 0);
}



// Reads what is not in the buffer.
static size_t _file_read_more(void* ptr, size_t size, size_t count, _file_t* tempFile) {
	if((size == 0) || (count == 0))
		return 0;

	if(tempFile->type == _file_type_file) {
		uint8_t* tempPtr  = (uint8_t*)ptr;
		size_t   tempLeft = (size * count);
		size_t   tempRead = (tempFile->buffer_len - tempFile->buffer_pos);
		if(tempRead != 0) {
			memcpy(tempPtr, &tempFile->buffer[tempFile->buffer_pos], tempRead);
			tempPtr  += tempRead;
			tempLeft -= tempRead;
			tempFile->buffer_pos = tempFile->buffer_len;
		}

		// The big reads go straight to their destination.
		bool tempDirect = ((tempLeft >= BUFSIZ) || tempFile->buffer_none || !_file_buffer_get(tempFile));
		_file_buffer_clear(tempFile);

		while(tempLeft != 0) {
			if(tempDirect) {
				tempRead = _file_read(tempFile, tempPtr, tempLeft);
			} else {
				tempRead = tempFile->buffer_len = _file_read(tempFile, tempFile->buffer, BUFSIZ);
				if(tempRead > tempLeft)
					tempRead = tempLeft;
				_file_copy(tempPtr, tempFile->buffer, tempRead);
				tempFile->buffer_pos = tempRead;
			}
			if(tempRead == 0)
				break;
			tempPtr  += tempRead;
			tempLeft -= tempRead;
		}

		if(tempLeft == 0)
			return count;
		tempFile->eof = true;
		return (((size * count) - tempLeft) / size);
	}

	// Only whole elements are read from a file in memory.
	if((tempFile->type == _file_type_mem) && ((_file_mem_t*)tempFile->data)->read) {
		count = ((tempFile->buffer_len - tempFile->buffer_pos) / size);
		tempFile->eof = true;
		memcpy(ptr, &tempFile->buffer[tempFile->buffer_pos], (size * count));
		tempFile->buffer_pos += (size * count);
		return count;
	}

	// TODO - Implement stdin somehow, and synth the serial port using serial_getc().
	return 0;
}

#ifdef MPU_JZ4740
size_t _fread(void* ptr, size_t size, size_t count, FILE* stream) {
#else
size_t fread(void* ptr, size_t size, size_t count, FILE* stream) {
#endif
	_file_t* tempFile = (_file_t*)stream;
	size_t   tempPos  = tempFile->buffer_pos;
	size_t   tempSize = (size * count);
	if((tempSize == 0) || (tempSize > (tempFile->buffer_len - tempPos)))
		return _file_read_more(ptr, size, count, tempFile);
	tempFile->buffer_pos = (tempPos + tempSize);
	_file_copy((uint8_t*)ptr, &tempFile->buffer[tempPos], tempSize);
	return count;
}

// Writes what cannot wait in the buffer.
static size_t _file_write_now(const void* ptr, size_t size, size_t count, _file_t* tempFile) {
	if((size == 0) || (count == 0))
		return 0;

	if(tempFile->type == _file_type_file) {
		if(tempFile->buffer_len != 0)
			_file_buffer_sync(tempFile);

		// The small writes wait in the buffer, the big ones go straight to the file.
		size_t tempSize = (size * count);
		while(tempFile->buffer_write && !tempFile->buffer_none && !tempFile->buffer_busy && (tempSize < BUFSIZ)
				&& _file_buffer_get(tempFile)) {
			if(_file_buffer_add(tempFile, ptr, tempSize))
				return count;
			if(!_file_buffer_flush(tempFile))
				return 0;
		}
		if(!_file_buffer_flush(tempFile))
			return 0;

		int ret = fsys_fwrite(ptr, size, count, (FILE*)tempFile->data);
		if((ret < 0) || ((size_t)ret < count))
			tempFile->eof = true;
		if(tempFile->sync)
			fsys_flush_cache((FILE*)tempFile->data);
		return (ret < 0 ? 0 : ret);
	}

	if((tempFile->type == _file_type_mem) && ((_file_mem_t*)tempFile->data)->write) {
		_file_mem_t* tempFileMem  = (_file_mem_t*)tempFile->data;
		if(tempFile->append)
			tempFile->buffer_pos = tempFileMem->used;
		size_t       tempMaxCount = ((tempFileMem->size - tempFile->buffer_pos) / size);
		if(count > tempMaxCount) {
			count = tempMaxCount;
			tempFile->eof = true;
		}

		memcpy(&tempFile->buffer[tempFile->buffer_pos], ptr, (size * count));
		tempFile->buffer_pos += (size * count);
		if(tempFile->buffer_pos > tempFileMem->used) {
			tempFileMem->used = tempFile->buffer_pos;
			if(tempFileMem->used < tempFileMem->size)
				tempFile->buffer[tempFileMem->used] = '\0'; // What the file holds is a string, if there is room for its end.
		}
		_file_mem_move(tempFile, tempFile->buffer_pos);
		return count;
	}

	// The standard streams write nowhere until freopen() gives them a file.
	return 0;
}

static inline size_t _file_write(const void* ptr, size_t size, size_t count, _file_t* tempFile) {
	size_t tempSize = (size * count);
	if(tempFile->buffer_write && !tempFile->buffer_none && (tempFile->buffer != NULL) && (tempFile->buffer_len == 0)
			&& ((tempSize - 1) < (BUFSIZ - 1)) && _file_buffer_add(tempFile, ptr, tempSize))
		return count;
	return _file_write_now(ptr, size, count, tempFile);
}

#ifdef MPU_JZ4740
size_t _fwrite(const void* ptr, size_t size, size_t count, FILE* stream) {
#else
size_t fwrite(const void* ptr, size_t size, size_t count, FILE* stream) {
#endif
	return _file_write(ptr, size, count, (_file_t*)stream);
}

int fflush(FILE* stream) {
	if(stream == NULL) {
		int       tempRet = 0;
		uintptr_t i;
		for(i = 0; i < _FILE_LIST_SIZE; i++) {
			if((_file_list[i] != NULL) && (_file_list[i]->buffer_out != 0) && (fflush((FILE*)_file_list[i]) != 0))
				tempRet = EOF;
		}
		return tempRet;
	}

	_file_t* tempFile = (_file_t*)stream;

	// The bytes go to the firmware, which keeps them in its own cache until the file is closed, or until fsync(): its only
	// function to write its cache, fsys_flush_cache(), writes the one of every drive and of every open file.
	if(tempFile->type == _file_type_file) {
		_file_buffer_sync(tempFile);
		if(tempFile->error)
			return EOF;
	}

	return 0;
}

void clearerr(FILE *stream) {
	_file_t* tempFile = (_file_t*)stream;

#ifdef MPU_JZ4740
	if((tempFile->type == _file_type_file) && !tempFile->internal)
		fsys_clearerr((FILE*)tempFile->data);
#endif

	tempFile->eof    = false;
	tempFile->error  = false;
	tempFile->failed = false;
}

void rewind(FILE *stream) {
	fseek(stream, 0L, SEEK_SET);
	clearerr(stream);
}



int remove(const char* filename) {
	char* tempPath = _file_path_get(filename);
	if(tempPath == NULL)
		return -1;
	int tempRet = fsys_remove(tempPath);
	if(tempRet != 0)
		tempRet = _file_refused(tempPath, EACCES);
	free(tempPath);
	return tempRet;
}

// The firmware refuses to give a file the name of another one, that rename() must replace: programs save this way. The other
// file is set aside until the new one has its name, so that none of them is lost if this fails.
static int _file_replace(const char* inOld, const char* inNew) {
	struct stat tempStat;
	if((stat(inOld, &tempStat) != 0) || S_ISDIR(tempStat.st_mode) || (stat(inNew, &tempStat) != 0) || S_ISDIR(tempStat.st_mode))
		return -1;
	if(strcasecmp(inOld, inNew) == 0)
		return 0;

	uintptr_t tempLen = strlen(inNew);
	char      tempAside[tempLen + 3];
	strcpy(tempAside, inNew);
	strcpy(&tempAside[tempLen], "~0");
	while(fsys_rename(inNew, tempAside) != 0) {
		if(++tempAside[tempLen + 1] > '9')
			return -1;
	}
	if(fsys_rename(inOld, inNew) != 0) {
		fsys_rename(tempAside, inNew);
		return -1;
	}
	fsys_remove(tempAside);
	return 0;
}

int rename(const char *oldpath, const char *newpath) {
	char* tempOldPath = _file_path_get(oldpath);
	char* tempNewPath = _file_path_get(newpath);
	int   tempRet     = -1;
	if((tempOldPath != NULL) && (tempNewPath != NULL)) {
		tempRet = fsys_rename(tempOldPath, tempNewPath);
		if((tempRet != 0) && (_file_replace(tempOldPath, tempNewPath) == 0))
			tempRet = 0;
		if(tempRet != 0)
			tempRet = _file_refused(tempOldPath, EACCES);
	}
	free(tempOldPath);
	free(tempNewPath);
	return tempRet;
}

FILE* fmemopen(void* buf, size_t size, const char* mode) {
	if(mode == NULL)
		return NULL;

	_file_t* tempFile = (_file_t*)malloc(sizeof(_file_t) + sizeof(_file_mem_t));
	if(tempFile == NULL)
		return NULL;

	_file_mem_t* tempFileMem = (_file_mem_t*)((uintptr_t)tempFile + sizeof(_file_t));

	memset(tempFile, 0, sizeof(_file_t));
	tempFile->type         = _file_type_mem;
	tempFile->data         = (void*)tempFileMem;
	tempFile->buffer_alloc = (buf == NULL);
	tempFile->buffer       = (uint8_t*)(buf == NULL ? malloc(size) : buf);
	if(tempFile->buffer == NULL) {
		free(tempFile);
		return NULL;
	}
	if((buf == NULL) && (size != 0))
		tempFile->buffer[0] = '\0'; // 'a' looks for the end of the text.

	tempFileMem->size  = size;
	tempFileMem->used  = size;
	tempFileMem->read  = (strpbrk(mode, "r+") != NULL);
	tempFileMem->write = (strpbrk(mode, "wa+") != NULL); // "rw" has always been accepted here.

	size_t tempPos = 0;
	if(strchr(mode, 'a') != NULL) {
		uint8_t* tempEnd = (uint8_t*)memchr(tempFile->buffer, '\0', size);
		tempPos          = (tempEnd != NULL ? (size_t)(tempEnd - tempFile->buffer) : size);
		tempFileMem->used = tempPos;
		tempFile->append  = true;
	} else if(strchr(mode, 'r') == NULL) {
		tempFileMem->used = 0; // 'w' empties the file.
	}
	_file_mem_move(tempFile, tempPos);

	return (FILE*)tempFile;
}

void perror(const char* prefix) {
	// In one piece: each write to stderr may go to the drive at once.
	char tempLine[160];
	int  tempLen;
	if((prefix != NULL) && (prefix[0] != '\0'))
		tempLen = snprintf(tempLine, sizeof(tempLine), "%s: %s\n", prefix, strerror(errno));
	else
		tempLen = snprintf(tempLine, sizeof(tempLine), "%s\n", strerror(errno));
	if(tempLen >= (int)sizeof(tempLine))
		tempLen = (sizeof(tempLine) - 1);
	if(tempLen > 0)
		fwrite(tempLine, 1, tempLen, stderr);
}

// Required for linking symbol externally.
#undef getc
int getc(FILE* stream) {
	return fgetc(stream);
}

// Required for linking symbol externally.
#undef getchar
int getchar() {
	return fgetc(stdin);
}

// Required for linking symbol externally.
#undef putc
__attribute__((weak)) int putc(int c, FILE* stream) {
	return fputc(c, stream);
}

// Required for linking symbol externally.
#undef putchar
__attribute__((weak)) int putchar(int c) {
	return fputc(c, stdout);
}

char* gets(char* s) {
	if(s == NULL)
		return NULL;
	int c;
	uintptr_t i;
	for(i = 0; !feof(stdin); i++) {
		c = getchar();
		if((c == '\n') || (c == EOF)) {
			if (c == EOF && i == 0)
				return NULL;
			s[i] = '\0';
			return s;
		}
		s[i] = c;
	}
	if (i == 0)
		return NULL;
	s[i] = '\0';
	return s;
}



int fgetc(FILE* stream) {
	_file_t* tempFile = (_file_t*)stream;
	size_t   tempPos  = tempFile->buffer_pos;
	if(tempPos != tempFile->buffer_len) {
		tempFile->buffer_pos = (tempPos + 1);
		return tempFile->buffer[tempPos];
	}

	unsigned char c;
	return (_file_read_more(&c, 1, 1, tempFile) == 1 ? c : EOF);
}

// The byte goes back in front of those that are still to be read. The position goes back too.
__attribute__((weak)) int ungetc(int c, FILE* stream) {
	_file_t* tempFile = (_file_t*)stream;
	if((c == EOF) || (tempFile->type == _file_type_none))
		return EOF;

	if(tempFile->type == _file_type_mem) {
		if((tempFile->buffer_pos == 0) || (tempFile->buffer[tempFile->buffer_pos - 1] != (uint8_t)c))
			return EOF;
		_file_mem_move(tempFile, (tempFile->buffer_pos - 1));
	} else {
		if(!_file_buffer_get(tempFile) || !_file_buffer_flush(tempFile))
			return EOF;
		if(tempFile->buffer_pos != 0) {
			tempFile->buffer_pos--;
		} else {
			if(tempFile->buffer_len == BUFSIZ)
				return EOF;
			memmove(&tempFile->buffer[1], tempFile->buffer, tempFile->buffer_len);
			tempFile->buffer_len++;
		}
		tempFile->buffer[tempFile->buffer_pos] = (uint8_t)c;
	}

	tempFile->eof = false;
	return (uint8_t)c;
}

int fputc(int c, FILE* stream) {
	unsigned char _c = (unsigned char)c;
	return (_file_write(&_c, 1, 1, (_file_t*)stream) == 1 ? _c : EOF);
}



char* fgets(char* s, int n, FILE* stream) {
	if((s == NULL) || (n < 0) || (stream == NULL))
		return NULL;
	if(n == 0) {
		s[0] = '\0';
		return s;
	}

	_file_t* tempFile = (_file_t*)stream;
	char*    tempOut  = s;
	size_t   tempLeft = (n - 1);
	while(tempLeft != 0) {
		// Copies the bytes of the buffer, up to the end of the line.
		const uint8_t* tempIn  = &tempFile->buffer[tempFile->buffer_pos];
		size_t         tempLen = (tempFile->buffer_len - tempFile->buffer_pos);
		if(tempLen == 0) {
			int c = fgetc(stream);
			if(c == EOF) {
				if(tempOut == s)
					return NULL;
				break;
			}
			*tempOut++ = c;
			tempLeft--;
			if(c == '\n')
				break;
			continue;
		}
		if(tempLen > tempLeft)
			tempLen = tempLeft;
		const uint8_t* tempEnd = (const uint8_t*)memchr(tempIn, '\n', tempLen);
		if(tempEnd != NULL)
			tempLen = ((tempEnd + 1) - tempIn);
		memcpy(tempOut, tempIn, tempLen);
		tempFile->buffer_pos += tempLen;
		tempOut              += tempLen;
		tempLeft             -= tempLen;
		if(tempEnd != NULL)
			break;
	}
	*tempOut = '\0';
	return s;
}

int fputs(const char* str, FILE* stream) {
	if(stream == NULL)
		return EOF;
	if(str == NULL)
		return 0;

	size_t len = strlen(str);
	if(fwrite(str, 1, len, stream) != len)
		return EOF;
	return 0;
}

int puts(const char* s)
{
	if(fputs(s, stdout) == EOF)
		return EOF;
	return fputc('\n', stdout);
}

// Maybe not the best place for this, but it's the most convinient for now
int mkdir(const char *path, mode_t mode) {
	(void) mode; /* avoid not used warnings */
	char* tempPath = _file_path_get(path);
	if(tempPath == NULL)
		return -1;
	int tempRet = fsys_mkdir(tempPath);
	if(tempRet != 0)
		tempRet = _file_refused(tempPath, EEXIST); // Or a folder of the path is missing.
	free(tempPath);
	return tempRet;
}

/*
** also not a good location, perhaps move to dirent they share similar code....
** (Partially) emulate POSIX stat()
** On success, zero is returned. On error, -1 is returned
*/
int stat(const char *path, struct stat *buf)
{
	if(buf == NULL) {
		errno = EINVAL;
		return -1;
	}
	char* tempPath = _file_path_get(path);
	if(tempPath == NULL)
		return -1;
	memset(buf, 0, sizeof(struct stat));

	/* fsys_findfirst() wants no slash at the end */
	uintptr_t tempLen = strlen(tempPath);
	while((tempLen > 3) && (tempPath[tempLen - 1] == '\\'))
		tempPath[--tempLen] = '\0';

	/* A drive letter, that may or may not have a slash: fsys_findfirst() treats this as a disk label */
	if((tempLen <= 3) && (tempLen >= 2) && (tempPath[1] == ':')) {
		free(tempPath);
		buf->st_mode = S_IFDIR;
		return 0;
	}

	fsys_file_info_t tempInfo;
	int tempRet = fsys_findfirst(tempPath, -1 /* All object types */, &tempInfo);
	free(tempPath);
	if(tempRet != 0) {
		errno = ENOENT;
		return -1;
	}
	fsys_findclose(&tempInfo);
	buf->st_mode  = tempInfo.attributes; /* or clean up and assign manually.... */
	buf->st_size  = (off_t)tempInfo.size; /* st_size is signed, data from fsys* is unsigned */
	buf->st_mtime = tempInfo.time;
	return 0;
}
