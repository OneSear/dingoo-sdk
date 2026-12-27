#include <malloc.h>
#include <errno.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#define _VALLOC_PAGE_BOUNDRY 4096



// Original OS functions.
//extern void* __malloc(size_t size);
//extern void* __realloc(void* ptr, size_t size);
//extern void  __free(void* ptr);
#undef malloc
#undef realloc
#undef free
#define __malloc malloc
#define __realloc realloc
#define __free free
extern void* malloc(size_t size);
extern void* realloc(void* ptr, size_t size);
extern void  free(void* ptr);

// Wrapper functions.
extern void* _malloc(size_t size);
extern void* _realloc(void* ptr, size_t size);
extern void  _free(void* ptr);



typedef struct {
	void* ptr[256];
	void* next;
} _alloc_block;

_alloc_block* _alloc_list = NULL;

static inline uint8_t _alloc_block_hash(void* inPtr) {
	uintptr_t tempPtr = (uintptr_t)inPtr;
	tempPtr ^= (tempPtr >> 8);
	tempPtr ^= (tempPtr >> 16);
	tempPtr ^= (tempPtr >> 24);
	return (uint8_t)(tempPtr & 0xFF);
}

_alloc_block* _alloc_block_create() {
	_alloc_block* tempBlock = (_alloc_block*)__malloc(sizeof(_alloc_block));
	if(tempBlock == NULL)
		return NULL;
	uintptr_t i;
	for(i = 0; i < 256; i++)
		tempBlock->ptr[i] = NULL;
	tempBlock->next = NULL;
	return tempBlock;
}

static inline bool _alloc_block_add(_alloc_block* inBlock, void* inPtr) {
	uint8_t tempHash = _alloc_block_hash(inPtr);
	for(; inBlock != NULL; inBlock = inBlock->next) {
		if(inBlock->ptr[tempHash] == NULL) {
			inBlock->ptr[tempHash] = inPtr;
			return true;
		}
		if(inBlock->next == NULL)
			inBlock->next = _alloc_block_create();
	}
	return false;
}

static inline bool _alloc_block_delete(_alloc_block* inBlock, void* inPtr) {
	uint8_t tempHash = _alloc_block_hash(inPtr);
	for(; inBlock != NULL; inBlock = inBlock->next) {
		if(inBlock->ptr[tempHash] == inPtr) {
			inBlock->ptr[tempHash] = NULL;
			return true;
		}
	}
	return false;
}

void _alloc_block_cleanup(_alloc_block* inBlock) {
	if(inBlock == NULL)
		return;
	_alloc_block_cleanup(inBlock->next);
	uintptr_t i;
	for(i = 0; i < 256; i++)
		__free(inBlock->ptr[i]);
	__free(inBlock);
}



// This is written just before each block given by memalign(). The blocks are found by their address, in one of a few lists.
typedef struct _align_block {
	struct _align_block* next;
	void*                real; // What to give back to the firmware.
	size_t               bound;
	size_t               size;
} _align_block;

#define _ALIGN_LIST_COUNT 16
static _align_block* _align_list[_ALIGN_LIST_COUNT];

// Returns what points to this block: *(_align_block_find(inPtr)) is NULL if memalign() did not give it.
static inline _align_block** _align_block_find(void* inPtr) {
	_align_block** tempLink = &_align_list[_alloc_block_hash(inPtr) & (_ALIGN_LIST_COUNT - 1)];
	while((*tempLink != NULL) && ((void*)(*tempLink + 1) != inPtr))
		tempLink = &((*tempLink)->next);
	return tempLink;
}

static void _align_block_cleanup() {
	uintptr_t i;
	for(i = 0; i < _ALIGN_LIST_COUNT; i++) {
		while(_align_list[i] != NULL) {
			_align_block* tempBlock = _align_list[i];
			_align_list[i] = tempBlock->next;
			__free(tempBlock->real);
		}
	}
}



void *_malloc(size_t size) {
	void* tempAlloc = __malloc(size);
	if(tempAlloc == NULL)
		return NULL;
	if(_alloc_block_add(_alloc_list, tempAlloc))
		return tempAlloc;
	__free(tempAlloc);
	return NULL;
}

void* _realloc(void* ptr, size_t size) {
	if(ptr == NULL)
		return _malloc(size);
	if(size == 0) {
		_free(ptr);
		return NULL;
	}

	void* tempAlloc;

	_align_block* tempAlign = *(_align_block_find(ptr));
	if(tempAlign != NULL) {
		tempAlloc = memalign(tempAlign->bound, size);
		if(tempAlloc == NULL)
			return NULL;
		memcpy(tempAlloc, ptr, (size < tempAlign->size ? size : tempAlign->size));
		_free(ptr);
		return tempAlloc;
	}

	tempAlloc = __realloc(ptr, size);
	if(tempAlloc == NULL)
		return NULL;
	if(tempAlloc == ptr)
		return tempAlloc;

	_alloc_block_delete(_alloc_list, ptr);
	_alloc_block_add(_alloc_list, tempAlloc);
	return tempAlloc;
}

void _free(void* ptr) {
	if(ptr == NULL)
		return;

	if(!_alloc_block_delete(_alloc_list, ptr)) {
		_align_block** tempLink  = _align_block_find(ptr);
		_align_block*  tempAlign = *tempLink;
		if(tempAlign != NULL) {
			*tempLink = tempAlign->next;
			ptr = tempAlign->real;
		}
	}
	__free(ptr);
}



void* calloc(size_t num, size_t size) {
	unsigned char* tempOut = (unsigned char*)_malloc(num * size);
	if(tempOut == NULL)
		return NULL;
	memset(tempOut, 0x00, (num * size));
	return (void*)tempOut;
}

void* memalign(size_t align, size_t size) {
	if((align == 0) || ((align & (align -1)) != 0)) {
		errno = EINVAL;
		return NULL;
	}

	void* tempOut = _malloc(size);
	if(tempOut == NULL)
		return NULL;
	if(((uintptr_t)tempOut & (align - 1)) == 0)
		return tempOut;
	_free(tempOut);

	void* tempAlloc = __malloc(sizeof(_align_block) + (align - 1) + size);
	if(tempAlloc == NULL)
		return NULL;
	tempOut = (void*)(((uintptr_t)tempAlloc + sizeof(_align_block) + (align - 1)) & ~(align - 1));

	_align_block** tempLink  = &_align_list[_alloc_block_hash(tempOut) & (_ALIGN_LIST_COUNT - 1)];
	_align_block*  tempBlock = ((_align_block*)tempOut - 1);
	tempBlock->next  = *tempLink;
	tempBlock->real  = tempAlloc;
	tempBlock->bound = align;
	tempBlock->size  = size;
	*tempLink = tempBlock;
	return tempOut;
}

void* valloc(size_t size) {
	return memalign(_VALLOC_PAGE_BOUNDRY, size); // TODO - Work out actual page boundary.
}

// The firmware has no function which tells how much of its memory is free: this one asks it for blocks of various sizes,
// and gives them back at once. A dozen of calls: the firmware looks for a block in a list, which is quick.
size_t malloc_largest(void) {
	size_t tempFits = 0;          // The largest size which is known to fit.
	size_t tempFails = (32 << 20); // The console has 32 MB in all.
	while((tempFails - tempFits) > 4096) {
		size_t tempSize  = (tempFits + ((tempFails - tempFits) >> 1));
		void*  tempBlock = __malloc(tempSize);
		if(tempBlock != NULL) {
			__free(tempBlock);
			tempFits = tempSize;
		} else {
			tempFails = tempSize;
		}
	}
	return tempFits;
}

size_t malloc_available(void) {
	// Takes the largest block left, again and again, then gives them all back. Each one holds the address of the previous one.
	void*  tempList  = NULL;
	size_t tempTotal = 0;
	for(;;) {
		size_t tempSize = malloc_largest();
		if(tempSize < 4096)
			break;
		void** tempBlock = (void**)__malloc(tempSize);
		if(tempBlock == NULL)
			break;
		*tempBlock = tempList;
		tempList   = tempBlock;
		tempTotal += tempSize;
	}
	while(tempList != NULL) {
		void* tempNext = *(void**)tempList;
		__free(tempList);
		tempList = tempNext;
	}
	return tempTotal;
}



bool _memsys_init() {
	_alloc_list = _alloc_block_create();
	return (_alloc_list != NULL);
}

void _memsys_cleanup() {
	_alloc_block_cleanup(_alloc_list);
	_align_block_cleanup();
}
