#include "dirent.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>

#include <dingoo/fsys.h>



typedef struct {
	fsys_file_info_t info;
	int              type;
	char*            path;
	bool             eod;
	bool             opened; // fsys_findclose() is still to be called.
	struct dirent    cur_entry;
	bool             was_read;
	long             offset;
} _dir_t;


extern char* _file_path_get(const char* inPath); /* from stdio.c  */

static unsigned char D_Type(unsigned int fsys_attributes)
{
	if(FSYS_ISDIR(fsys_attributes))
		return DT_DIR;
	else if(FSYS_ISFILE(fsys_attributes))
		return DT_REG;
	else
		return DT_UNKNOWN;
}

DIR* opendir(const char* name) {
	char* tempPath = _file_path_get(name);
	if(tempPath == NULL)
		return NULL;

	/* fsys_findfirst() finds nothing if the path has several separators in a row, and takes 260 characters, "\\*" included. */
	uintptr_t tempLen = strlen(tempPath);
	while((tempLen != 0) && (tempPath[tempLen - 1] == '\\'))
		tempLen--;
	if(tempLen > 258) {
		free(tempPath);
		errno = ENAMETOOLONG;
		return NULL;
	}
	char tempMask[tempLen + 3];
	memcpy(tempMask, tempPath, tempLen);
	strcpy(&tempMask[tempLen], "\\*");

	_dir_t* tempDir = (_dir_t*)malloc(sizeof(_dir_t));
	if(tempDir == NULL) {
		free(tempPath);
		errno = ENOMEM;
		return NULL;
	}
	tempDir->path     = tempPath;
	tempDir->offset   = 0;
	tempDir->type     = -1; /* All object types */
	tempDir->was_read = false;
	tempDir->opened   = (fsys_findfirst(tempMask, tempDir->type, &(tempDir->info)) == 0);
	tempDir->eod      = !tempDir->opened;

	if(!tempDir->eod) {
		/* TODO hide attributes & FSYS_ATTR_DISKLABEL ?*/
		tempDir->cur_entry.d_ino  = tempDir->info.handle;
		strcpy(tempDir->cur_entry.d_name, tempDir->info.name);
		tempDir->cur_entry.d_type = D_Type(tempDir->info.attributes);
		return (DIR*)tempDir;
	}

	/* The firmware finds nothing in an empty folder, and nothing either in what is not a folder. */
	struct stat tempStat;
	if(stat(tempPath, &tempStat) == 0) {
		if(S_ISDIR(tempStat.st_mode))
			return (DIR*)tempDir;
		errno = ENOTDIR;
	}
	closedir((DIR*)tempDir);
	return NULL;
}

int closedir(DIR* dir) {
	_dir_t* tempDir = (_dir_t*)dir;

	if(dir == NULL)
		return -1;

	if(tempDir->opened)
		fsys_findclose(&(tempDir->info));
	if(tempDir->path != NULL)
		free(tempDir->path);
	free(tempDir);

	return 0;
}



struct dirent* readdir(DIR* dir) {
	_dir_t* tempDir = (_dir_t*)dir;

	if(dir == NULL)
		return NULL;

	if(tempDir->eod)
		return NULL;

	if(!tempDir->was_read) {
		tempDir->was_read = true;
		return &(tempDir->cur_entry);
	}

	if(fsys_findnext(&(tempDir->info)) != 0) {
		tempDir->eod = true;
		return NULL;
	}

	tempDir->offset++;
	/* TODO hide attributes & FSYS_ATTR_DISKLABEL ?*/
	tempDir->cur_entry.d_ino  = tempDir->info.handle;
	strcpy(tempDir->cur_entry.d_name, tempDir->info.name);
	tempDir->cur_entry.d_type = D_Type(tempDir->info.attributes);

	return &(tempDir->cur_entry);
}



/*
** rewinddir(), seekdir(), telldir() have not been tested
** rewinddir() almost certainly does not work
** Code commented out to ensure potential problems are
** detected at build time rather than runtime
*/

#ifdef DINGOO_BUILD_COMMENTED_OUT_CODE
void rewinddir(DIR* dir) {
	if(dir == NULL)
		return;

	_dir_t* tempDir = (_dir_t*)dir;
	if(!tempDir->was_read)
		return;

	if(!tempDir->eod)
		fsys_findclose(&(tempDir->info));

	tempDir->eod    = false;
	tempDir->offset = 0;
	tempDir->type   = FSYS_FIND_DIRECTORY;

	char tempMask[strlen(tempDir->path) + 3];
	sprintf(tempMask, "%s/*", tempDir->path);
	if(fsys_findfirst(tempMask, tempDir->type, &(tempDir->info)) != 0) {
		tempDir->type = FSYS_FIND_FILE;
		if(fsys_findfirst(tempMask, tempDir->type, &(tempDir->info)) != 0) {
			tempDir->eod = true;
		}
	}

	if(!tempDir->eod) {
		tempDir->cur_entry.d_ino  = tempDir->info.handle;
		strcpy(tempDir->cur_entry.d_name, tempDir->info.name);
	}
	tempDir->was_read = false;
}

void seekdir(DIR* dir, long offset) {
	if(dir == NULL)
		return;

	_dir_t* tempDir = (_dir_t*)dir;
	if(tempDir->offset == offset)
		return;
	if(tempDir->offset > offset)
		rewinddir(dir);
	while(tempDir->offset < offset)
		readdir(dir);
}

long telldir(DIR* dir) {
	if(dir == NULL)
		return -1;
	_dir_t* tempDir = (_dir_t*)dir;
	return tempDir->offset;
}
#endif /* DINGOO_BUILD_COMMENTED_OUT_CODE */
