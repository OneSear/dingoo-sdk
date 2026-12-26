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
#include <dingoo/ucos2.h>
#ifdef MPU_JZ4740
#include <dingoo/dl.h>
#endif



uint32_t _stream_reserved = 0;

FILE*  stdin  = (FILE*)((uintptr_t)&_stream_reserved + 0);
FILE*  stdout = (FILE*)((uintptr_t)&_stream_reserved + 1);
FILE*  stderr = (FILE*)((uintptr_t)&_stream_reserved + 2);
FILE* _serial = (FILE*)((uintptr_t)&_stream_reserved + 3);



typedef enum {
	_file_type_file,
	_file_type_mem
} _file_type_e;

typedef struct {
	_file_type_e type;
	void*        data;
	bool         eof;
	bool         error;        // Some bytes of the buffer could not be written.
	bool         append;       // The writes always go to the end of the file.
	bool         buffer_none;  // Asked by setbuf(stream, NULL). ungetc() may still allocate a buffer.
	bool         buffer_alloc; // Allocated by _file_buffer_get(), not given to setbuf().
	bool         buffer_write; // The small writes may wait in the buffer.
	bool         buffer_busy;  // The buffer is being written: meanwhile, the writes of the other tasks do without it.
	uint16_t     buffer_pos;   // Next byte that the application will read.
	uint16_t     buffer_len;   // Number of bytes read from the file.
	uint16_t     buffer_out;   // Number of bytes to write. The two others are then 0.
	uint8_t*     buffer;       // Bytes read ahead or written late by the small accesses, NULL until the first one.
} _file_t;

typedef struct {
	void*     base;
	uintptr_t size;
	uintptr_t offset;
	bool      read, write;
	bool      alloc;
} _file_mem_t;



extern char* _app_path;

// GameMain() calls it at the end. fopen() sets it, so that the applications without files do not take this code.
void (*_stdio_cleanup)(void) = NULL;

// The open files, closed at the end if the application has not done it. Beyond this number, the writes have no buffer.
#define _FILE_LIST_SIZE 16
static _file_t* _file_list[_FILE_LIST_SIZE];



// The standard streams are only addresses: there is no _file_t behind them.
static inline bool _file_reserved(FILE* stream) {
	return (((uintptr_t)stream - (uintptr_t)&_stream_reserved) < sizeof(_stream_reserved));
}

// Two tasks may write in the same file, and one may stop the other at any instruction, unless the interrupts are off.

// Adds bytes to those that are waiting. Returns false if there is no room, or if the buffer is being written.
static bool _file_buffer_add(_file_t* inFile, const void* inPtr, size_t inSize) {
	uint32_t tempStatus = OSCPUSaveSR();
	bool     tempRoom   = (!inFile->buffer_busy && ((inFile->buffer_out + inSize) <= BUFSIZ));
	if(tempRoom) {
		memcpy(&inFile->buffer[inFile->buffer_out], inPtr, inSize);
		inFile->buffer_out += inSize;
	}
	OSCPURestoreSR(tempStatus);
	return tempRoom;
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

// Reads a file of the firmware, and returns the number of bytes read.
static size_t _file_read(_file_t* inFile, void* outPtr, size_t inLength) {
	if(fsys_feof((FILE*)inFile->data))
		return 0;
	int tempRead = fsys_fread(outPtr, 1, inLength, (FILE*)inFile->data);
	return (tempRead > 0 ? tempRead : 0);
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
		_file_mem_t* tempFileMem = (_file_mem_t*)tempFile->data;
		tempFileMem->size = tempSize;
		if(tempSize != 0)
			dl_res_get_data(tempResource, tempFileMem->base, 1, tempSize);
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

FILE* fopen(const char* filename, const char* mode) {
	if(strcmp(filename, "COM0") == 0)
		return _serial;
#ifdef MPU_JZ4740
	if(strncmp(filename, "res:", 4) == 0)
		return _file_open_resource(&filename[4], mode);
#endif

	_file_t* tempFile = (_file_t*)malloc(sizeof(_file_t));
	if(tempFile == NULL) {
		return NULL;
	}

	tempFile->type = _file_type_file;

	char* tempPath = _file_path(filename);
	if(tempPath == NULL) {
		tempFile->data = (void*)fsys_fopen(filename, mode);
	} else {
		tempFile->data = (void*)fsys_fopen(tempPath, mode);
		free(tempPath);
	}

	if(tempFile->data == NULL) {
		free(tempFile);
		return NULL;
	}

	tempFile->eof          = false;
	tempFile->error        = false;
	tempFile->append       = (mode[0] == 'a');
	tempFile->buffer_none  = false;
	tempFile->buffer_alloc = false;
	tempFile->buffer_pos   = 0;
	tempFile->buffer_len   = 0;
	tempFile->buffer_out   = 0;
	tempFile->buffer_busy  = false;
	tempFile->buffer       = NULL;
	tempFile->buffer_write = (_file_list_replace(NULL, tempFile) && ((mode[0] != 'r') || (strchr(mode, '+') != NULL)));
	if(tempFile->buffer_write)
		_file_buffer_get(tempFile); // Not at the first write, that two tasks may do at the same time.
	_stdio_cleanup = _file_list_close;

	return (FILE*)tempFile;
}

// The files of open()
_fd_t* _fd_list  = NULL;
int    _fd_count = 0;

int fclose(FILE* stream) {
	if(_file_reserved(stream))
		return 0;

	uint32_t tempStatus = OSCPUSaveSR();
	int      fd         = fileno(stream); // The file may come from open() and fdopen().
	if(fd >= 0)
		_fd_list[fd].stream = NULL;
	OSCPURestoreSR(tempStatus);

	_file_t* tempFile = (_file_t*)stream;

	int res = 0;
	if(tempFile->type == _file_type_file) {
		_file_buffer_flush(tempFile);
		_file_list_replace(tempFile, NULL);
		res = fsys_fclose((FILE*)tempFile->data);
		if(tempFile->error)
			res = EOF;
		if(tempFile->buffer_alloc)
			free(tempFile->buffer);
	}

	if(tempFile->type == _file_type_mem) {
		_file_mem_t* tempFileMem = (_file_mem_t*)tempFile->data;
		if(tempFileMem->alloc)
			free(tempFileMem->base);
	}

	free(tempFile);
	return res;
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
    return _fd_list[fd].stream;
}

int fileno(FILE *f) {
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

// NULL means that there must be no buffer.
void setbuf(FILE *stream, char *buf) {
	if((stream == NULL) || _file_reserved(stream))
		return;

	_file_t* tempFile = (_file_t*)stream;
	if(tempFile->type != _file_type_file)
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
	if((stream != NULL) && !_file_reserved(stream))
		((_file_t*)stream)->buffer_none = (mode != _IOFBF);
	return 0;
}


#ifdef MPU_JZ4740
int _fseek(FILE* stream, long int offset, int origin) {
#else
int fseek(FILE* stream, long int offset, int origin) {
#endif
	if(_file_reserved(stream))
		return -1;

	_file_t* tempFile = (_file_t*)stream;

	if(tempFile->type == _file_type_file)
	{
		// A move inside the bytes read ahead does not need the firmware.
		if((tempFile->buffer_len != 0) && (origin != FSYS_SEEK_END)) {
			long int tempMove = (origin == FSYS_SEEK_SET ? (offset - ftell(stream)) : offset);
			if((tempMove >= -tempFile->buffer_pos) && (tempMove <= (tempFile->buffer_len - tempFile->buffer_pos))) {
				tempFile->buffer_pos += tempMove;
				tempFile->eof = false;
				return 0;
			}
		}

		long int tempAhead = _file_buffer_clear(tempFile);
		if(origin == FSYS_SEEK_CUR)
			offset -= tempAhead;
		int pos = fsys_fseek((FILE*)tempFile->data, offset, origin);
		//we can detect success only when SET mode
		if(origin == FSYS_SEEK_SET) {
			if(pos != offset)
				return -1;
			tempFile->eof = false;
			return 0; // Fix for non-standard behavior
		} else {
			tempFile->eof = false;
			return 0;
		}
	}

	if(tempFile->type == _file_type_mem) {
		_file_mem_t* tempFileMem = (_file_mem_t*)tempFile->data;

		intptr_t tempOffset;
		switch(origin) {
			case SEEK_SET:
				tempOffset = offset;
				break;
			case SEEK_CUR:
				tempOffset = tempFileMem->offset + offset;
				break;
			case SEEK_END:
				tempOffset = tempFileMem->size + offset;
				break;
			default:
				return -1;
		}

		if(tempOffset < 0)
			return -1;
		if((uintptr_t)tempOffset > tempFileMem->size)
			return -1;

		tempFileMem->offset = (uintptr_t)tempOffset;
		tempFile->eof = false;
		return 0;
	}

	return -1;
}

long int ftell(FILE* stream) {
	if(_file_reserved(stream))
		return -1;

	_file_t* tempFile = (_file_t*)stream;

	if(tempFile->type == _file_type_file) {
		if(tempFile->append)
			_file_buffer_flush(tempFile);
		long int tempPos = fsys_ftell((FILE*)tempFile->data);
		return (tempPos < 0 ? tempPos : (tempPos - (tempFile->buffer_len - tempFile->buffer_pos) + tempFile->buffer_out));
	}

	if(tempFile->type == _file_type_mem) {
		_file_mem_t* tempFileMem = (_file_mem_t*)tempFile->data;
		return tempFileMem->offset;
	}

	return -1;
}



__attribute__((weak)) int fgetpos(FILE* stream, fpos_t* pos) {
	*pos = ftell(stream);
	return (*pos < 0 ? -1 : 0);
}

__attribute__((weak)) int fsetpos(FILE* stream, const fpos_t* pos) {
	return fseek(stream, *pos, SEEK_SET);
}



int ferror(FILE* stream) {
	if(_file_reserved(stream))
		return 0;

	_file_t* tempFile = (_file_t*)stream;

	if(tempFile->type == _file_type_file)
		return (tempFile->error ? 1 : fsys_ferror((FILE*)tempFile->data));

	return 0;
}

int feof(FILE* stream) {
	if(_file_reserved(stream))
		return 0;
	return (((_file_t*)stream)->eof ? 1 : 0);
}



#ifdef MPU_JZ4740
size_t _fread(void* ptr, size_t size, size_t count, FILE* stream) {
#else
size_t fread(void* ptr, size_t size, size_t count, FILE* stream) {
#endif
	if((size == 0) || (count == 0))
		return 0;
	if((stream == stdout) || (stream == stderr))
		return 0;
	if(stream == stdin) {
		// TODO - Implement stdin somehow.
		return 0;
	}
	if(stream == _serial) {
		// TODO - Synth using serial_getc().
		return 0;
		//return fread(NULL, size, count, stream);
	}

	_file_t* tempFile = (_file_t*)stream;

	if(tempFile->type == _file_type_file) {
		uint8_t* tempPtr  = (uint8_t*)ptr;
		size_t   tempLeft = (size * count);
		size_t   tempRead = (tempFile->buffer_len - tempFile->buffer_pos);
		if(tempRead > tempLeft)
			tempRead = tempLeft;
		if(tempRead != 0) {
			memcpy(tempPtr, &tempFile->buffer[tempFile->buffer_pos], tempRead);
			tempFile->buffer_pos += tempRead;
			if(tempRead == tempLeft)
				return count;
			tempPtr  += tempRead;
			tempLeft -= tempRead;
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
				memcpy(tempPtr, tempFile->buffer, tempRead);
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

	if(tempFile->type == _file_type_mem) {
		_file_mem_t* tempFileMem = (_file_mem_t*)tempFile->data;

		if(!tempFileMem->read)
			return 0;

		uintptr_t tempMaxCount = ((tempFileMem->size - tempFileMem->offset) / size);
		if(count > tempMaxCount) {
			count = tempMaxCount;
			tempFile->eof = true;
		}

		memcpy(ptr, (void*)((uintptr_t)tempFileMem->base + tempFileMem->offset), (size * count));
		tempFileMem->offset += (size * count);
		return count;
	}

	return 0;
}

#ifdef MPU_JZ4740
size_t _fwrite(const void* ptr, size_t size, size_t count, FILE* stream) {
#else
size_t fwrite(const void* ptr, size_t size, size_t count, FILE* stream) {
#endif
	if((size == 0) || (count == 0))
		return 0;
	if(stream == stdin)
		return 0;
	if(stream == stdout) {
		// TODO - Implement stdout.
		return 0;
	}
	if(stream == stderr) {
		// TODO - Implement stderr.
		return 0;
	}
	if(stream == _serial) {
		// TODO - Synth using serial_putc().
		return 0;
		//return fwrite(NULL, size, count, stream);
	}

	_file_t* tempFile = (_file_t*)stream;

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
		return (ret < 0 ? 0 : ret);
	}

	if(tempFile->type == _file_type_mem) {
		_file_mem_t* tempFileMem = (_file_mem_t*)tempFile->data;

		if(!tempFileMem->write)
			return 0;

		uintptr_t tempMaxCount = ((tempFileMem->size - tempFileMem->offset) / size);
		if(count > tempMaxCount) {
			count = tempMaxCount;
			tempFile->eof = true;
		}

		memcpy((void*)((uintptr_t)tempFileMem->base + tempFileMem->offset), ptr, (size * count));
		tempFileMem->offset += (size * count);
		return count;
	}

	return 0;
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
	if(_file_reserved(stream))
		return 0;

	_file_t* tempFile = (_file_t*)stream;

	if(tempFile->type == _file_type_file) {
		_file_buffer_sync(tempFile);
		if(tempFile->error)
			return EOF;
		return fsys_flush_cache((FILE*)tempFile->data);
	}

	return 0;
}

void clearerr(FILE *stream) {
	if(_file_reserved(stream))
		return;

	_file_t* tempFile = (_file_t*)stream;

#ifdef MPU_JZ4740
	if(tempFile->type == _file_type_file)
		fsys_clearerr((FILE*)tempFile->data);
#endif

	tempFile->eof   = false;
	tempFile->error = false;
}

void rewind(FILE *stream) {
	fseek(stream, 0L, SEEK_SET);
	clearerr(stream);
}



int remove(const char* filename) {
	char* tempPath = _file_path(filename);
	if(tempPath == NULL)
		return fsys_remove((char*)filename);
	int ret = fsys_remove(tempPath);
	free(tempPath);
	return ret;
}

int rename(const char *oldpath, const char *newpath) {
	int ret = 0;
	char* tempOldPath = NULL;
	char* tempNewPath = NULL;
    
	tempOldPath = _file_path(oldpath);
	if(tempOldPath == NULL)
		tempOldPath = (char *) oldpath;
    
	tempNewPath = _file_path(newpath);
	if(tempNewPath == NULL)
		tempNewPath = (char *) newpath;
    
	ret = fsys_rename(tempOldPath, tempNewPath);
	if (ret != 0)
		errno = EACCES;
    
	if(tempOldPath != oldpath)
		free(tempOldPath);
	if(tempNewPath != newpath)
		free(tempNewPath);
    
	return ret;
}

FILE* fmemopen(void* buf, size_t size, const char* mode) {
	if(mode == NULL)
		return NULL;

	_file_t* tempFile = (_file_t*)malloc(sizeof(_file_t) + sizeof(_file_mem_t));
	if(tempFile == NULL)
		return NULL;

	_file_mem_t* tempFileMem = (_file_mem_t*)((uintptr_t)tempFile + sizeof(_file_t));

	tempFile->type = _file_type_mem;
	tempFile->data = (void*)tempFileMem;
	tempFile->eof   = false;
	tempFile->error = false;

	tempFileMem->alloc = (buf == NULL);

	if(tempFileMem->alloc) {
		buf = malloc(size);
		if(buf == NULL) {
			free(tempFile);
			return NULL;
		}
	}

	tempFileMem->base   = buf;
	tempFileMem->size   = size;
	tempFileMem->offset = 0;
	tempFileMem->read   = (strpbrk(mode, "r+") != NULL);
	tempFileMem->write  = (strpbrk(mode, "wa+") != NULL); // "rw" has always been accepted here.

	if(strchr(mode, 'a') != NULL) {
		uintptr_t i;
		for(i = 0; i < tempFileMem->size; i++) {
			if(*((uint8_t*)((uintptr_t)tempFileMem->base + i)) == '\0') {
				tempFileMem->offset = i;
				break;
			}
		}
	}

	return (FILE*)tempFile;
}

void perror(const char* prefix) {
	(void) prefix; /* avoid not used warnings */
	// TODO implement using something like:
	//_fprintf(stderr, "%s: %s", prefix, strerror(errno));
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



static inline int _file_getc(FILE* stream) {
	if(!_file_reserved(stream)) {
		_file_t* tempFile = (_file_t*)stream;
		if((tempFile->type == _file_type_file) && (tempFile->buffer_pos != tempFile->buffer_len))
			return tempFile->buffer[tempFile->buffer_pos++];
	}

	unsigned char c;

	if (fread(&c, 1, 1, stream) != 1)
		return EOF;

	return (int)c;
}

int fgetc(FILE* stream) {
	return _file_getc(stream);
}

// The byte goes back in front of those that are still to be read. The position goes back too.
__attribute__((weak)) int ungetc(int c, FILE* stream) {
	if((c == EOF) || _file_reserved(stream))
		return EOF;

	_file_t* tempFile = (_file_t*)stream;

	if(tempFile->type == _file_type_mem) {
		_file_mem_t* tempFileMem = (_file_mem_t*)tempFile->data;
		uint8_t*     tempBase    = (uint8_t*)tempFileMem->base;
		if((tempFileMem->offset == 0) || (tempBase[tempFileMem->offset - 1] != (uint8_t)c))
			return EOF;
		tempFileMem->offset--;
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
	if(fwrite(&_c, 1, 1, stream) != 1)
		return EOF;
	return _c;
}



char* fgets(char* s, int n, FILE* stream) {
	if((s == NULL) || (n < 0) || (stream == NULL))
		return NULL;
	if(n == 0) {
		s[0] = '\0';
		return s;
	}

	int c;
	int i;
	for(i = 0; i < (n - 1); i++) {
		c = _file_getc(stream);
		if(c == EOF) {
			if (i == 0)
				return NULL;
			break;
		}
		s[i] = c;
		if(c == '\n') {
			i++;
			break;
		}
	}
	s[i] = '\0';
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
	int ret;
	char* tempPath = _file_path(path);
	(void) mode; /* avoid not used warnings */
	if(tempPath == NULL) {
		ret = fsys_mkdir(path);
	} else {
		ret = fsys_mkdir(tempPath);
		free(tempPath);
	}

	return ret;
}

/*
** also not a good location, perhaps move to dirent they share similar code....
** (Partially) emulate POSIX stat()
** On success, zero is returned. On error, -1 is returned
*/
int stat(const char *path, struct stat *buf)
{
    char* tempPath = NULL;
    int res = -1;
    fsys_file_info_t info;
    int tmp_len=0;
    char abs_path_str[FILENAME_MAX];
    
    /* dumb sanity checks */
    if (path == NULL)
        return -1;
    
    if (buf == NULL)
        return -1;
    
    /* normalize path before starting */
    tempPath = realpath(path, abs_path_str);
    if(tempPath == NULL)
        return -1;
    
    memset(buf, 0, sizeof(struct stat));

    /* fsys_findfirst() wants no slash at the end */
    tmp_len = strlen(tempPath);
    while (tmp_len > 3 && tempPath[tmp_len - 1] == '\\')
        tempPath[--tmp_len] = '\0';

    if (tmp_len <= 3 && tempPath[1] == ':')
    {
        /*
        ** we have a drive letter (that may or may not have a slash)
        ** fsys_findfirst() treats this is a disk label
        */
        buf->st_mode = S_IFDIR;
        return 0;
    }

    res = fsys_findfirst(tempPath, -1 /* All object types */, &info);
    if(res == 0)
    {
        buf->st_mode = info.attributes; /* or clean up and assign manually.... */
        buf->st_size = (off_t) info.size; /* st_size is signed, data from fsys* is unsigned */
        buf->st_mtime = info.time;
    }
    
    fsys_findclose(&info); /* not sure about this... */

    return res;
}
