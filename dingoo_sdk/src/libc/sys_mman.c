#include <sys/mman.h>
#include <errno.h>
#include <malloc.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#define _MAP_PAGE 4096
#define _round_up(inLength) (((inLength) + (_MAP_PAGE - 1)) & ~(size_t)(_MAP_PAGE - 1))

// What mmap() gave. Some programs give a part of it back first, to keep a block at a rounder address: the memory only goes back
// to malloc() once munmap() has been called for all of it.
typedef struct _map_t {
	struct _map_t* next;
	uint8_t*       memory;
	size_t         size;
	size_t         left; // What munmap() has not been called for yet.
} _map_t;

static _map_t* _map_list = NULL;

// Returns what points to the block which holds these bytes: *(_map_find(...)) is NULL if there is none.
static _map_t** _map_find(const void* inAddr, size_t inLength) {
	_map_t** tempLink = &_map_list;
	while(*tempLink != NULL) {
		size_t tempOffset = ((uintptr_t)inAddr - (uintptr_t)(*tempLink)->memory);
		if((tempOffset < (*tempLink)->size) && (inLength <= ((*tempLink)->size - tempOffset)))
			break;
		tempLink = &((*tempLink)->next);
	}
	return tempLink;
}

void* mmap(void* addr, size_t length, int prot, int flags, int fildes, off_t offset) {
	(void)addr;
	if((length == 0) || (length > (SIZE_MAX - _MAP_PAGE)) || (flags & MAP_FIXED)
	   || (!(flags & MAP_ANONYMOUS) && (flags & MAP_SHARED) && (prot & PROT_WRITE))) {
		errno = EINVAL;
		return MAP_FAILED;
	}

	size_t   tempSize = _round_up(length);
	_map_t*  tempMap  = (_map_t*)malloc(sizeof(_map_t));
	uint8_t* tempMem  = (uint8_t*)memalign(_MAP_PAGE, tempSize);
	if((tempMap == NULL) || (tempMem == NULL)) {
		free(tempMap);
		free(tempMem);
		errno = ENOMEM;
		return MAP_FAILED;
	}

	size_t tempRead = 0;
	if(!(flags & MAP_ANONYMOUS)) {
		off_t   tempPos  = lseek(fildes, 0, SEEK_CUR);
		ssize_t tempDone = -1;
		if((tempPos >= 0) && (lseek(fildes, offset, SEEK_SET) >= 0)) {
			tempDone = read(fildes, tempMem, length);
			if((tempDone >= 0) && ((size_t)tempDone < length) && (lseek(fildes, 0, SEEK_END) != (offset + tempDone))) {
				tempDone = -1; // This was not the end of the file: the card was removed.
				errno    = EIO;
			}
			lseek(fildes, tempPos, SEEK_SET);
		}
		if(tempDone < 0) { // errno tells why.
			free(tempMap);
			free(tempMem);
			return MAP_FAILED;
		}
		tempRead = (size_t)tempDone;
	}
	memset(&tempMem[tempRead], 0, (tempSize - tempRead));

	tempMap->memory = tempMem;
	tempMap->size   = tempSize;
	tempMap->left   = tempSize;
	tempMap->next   = _map_list;
	_map_list       = tempMap;
	return tempMem;
}

int munmap(void* addr, size_t length) {
	size_t   tempSize = _round_up(length);
	_map_t** tempLink = _map_find(addr, tempSize);
	_map_t*  tempMap  = *tempLink;
	if((length == 0) || (tempMap == NULL)) {
		errno = EINVAL;
		return -1;
	}

	tempMap->left -= (tempSize < tempMap->left ? tempSize : tempMap->left);
	if(tempMap->left == 0) {
		*tempLink = tempMap->next;
		free(tempMap->memory);
		free(tempMap);
	}
	return 0;
}

void* mremap(void* old_addr, size_t old_length, size_t new_length, int flags, ...) {
	_map_t* tempMap = *(_map_find(old_addr, old_length));
	if((tempMap == NULL) || (new_length == 0)) {
		errno = EINVAL;
		return MAP_FAILED;
	}

	size_t tempOld = _round_up(old_length);
	size_t tempNew = _round_up(new_length);
	if(tempNew <= tempOld) {
		if(tempNew < tempOld)
			munmap(((uint8_t*)old_addr + tempNew), (tempOld - tempNew));
		return old_addr;
	}
	if(!(flags & MREMAP_MAYMOVE)) {
		errno = ENOMEM;
		return MAP_FAILED;
	}

	void* tempAddr = mmap(NULL, new_length, (PROT_READ | PROT_WRITE), (MAP_PRIVATE | MAP_ANONYMOUS), -1, 0);
	if(tempAddr == MAP_FAILED)
		return MAP_FAILED;
	memcpy(tempAddr, old_addr, old_length);
	munmap(old_addr, old_length);
	return tempAddr;
}

int mprotect(void* addr, size_t length, int prot) {
	(void)addr;
	(void)length;
	(void)prot;
	return 0;
}

int msync(void* addr, size_t length, int flags) {
	(void)addr;
	(void)length;
	(void)flags;
	return 0;
}
