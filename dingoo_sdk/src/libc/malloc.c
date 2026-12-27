#include <malloc.h>
#include <errno.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <dingoo/ucos2.h>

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

// Changes a pointer if it still has the value that was read: another task may have changed it since. Tells whether it did.
static bool _alloc_swap(void** ioPtr, void* inOld, void* inNew) {
	uint32_t tempStatus = OSCPUSaveSR();
	bool     tempSame   = (*ioPtr == inOld);
	if(tempSame)
		*ioPtr = inNew;
	OSCPURestoreSR(tempStatus);
	return tempSame;
}

static inline bool _alloc_block_add(_alloc_block* inBlock, void* inPtr) {
	uint8_t tempHash = _alloc_block_hash(inPtr);
	for(; inBlock != NULL; inBlock = inBlock->next) {
		if((inBlock->ptr[tempHash] == NULL) && _alloc_swap(&inBlock->ptr[tempHash], NULL, inPtr))
			return true;
		if(inBlock->next == NULL) {
			_alloc_block* tempNext = _alloc_block_create();
			if((tempNext != NULL) && !_alloc_swap(&inBlock->next, NULL, tempNext))
				__free(tempNext);
		}
	}
	return false;
}

static inline bool _alloc_block_delete(_alloc_block* inBlock, void* inPtr) {
	uint8_t tempHash = _alloc_block_hash(inPtr);
	for(; inBlock != NULL; inBlock = inBlock->next) {
		if((inBlock->ptr[tempHash] == inPtr) && _alloc_swap(&inBlock->ptr[tempHash], inPtr, NULL))
			return true;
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



// The small blocks do not come from the firmware one by one. It keeps a table of all its blocks, and reads it from the
// beginning at each malloc() and at each free(): with 1000 blocks, both together take 20000 cycles. It also adds 24 bytes to
// each block. Here they are cut out of larger blocks of the firmware, the arenas, whose pages of 1 KB hold blocks of the same
// size. What is known of a page is apart from the blocks: a program which writes after the end of a block, or frees it
// twice, does no more harm than with the firmware.
#define _POOL_MAX    252 // Bytes in the largest of the small blocks.
#define _POOL_SPARE  4   // Bytes left after each block: many a program forgets the end of a text, and the firmware leaves 16.
#define _POOL_PAGE   1024
#define _POOL_KINDS  20
#define _POOL_ARENAS 24
#define _POOL_AFTER  32  // The first ones come from the firmware all the same: a program with few of them needs no arena.

// Size of the blocks of each kind, in units of 8 bytes: those above 16 units are chosen to fill a page.
static const uint8_t  _pool_units[_POOL_KINDS] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 18, 21, 25, 32 };
static const uint8_t  _pool_kind[16] = { 16, 16, 17, 17, 17, 18, 18, 18, 18, 19, 19, 19, 19, 19, 19, 19 }; // From 17 units.
// 32768 / size, rounded up: tells which block of a page an address is in, without a division.
#define _inverse(inUnits) ((32768 + (inUnits) - 1) / (inUnits))
static const uint16_t _pool_inverse[_POOL_KINDS] = {
	_inverse(1),  _inverse(2),  _inverse(3),  _inverse(4),  _inverse(5),  _inverse(6),  _inverse(7),  _inverse(8),  _inverse(9),  _inverse(10),
	_inverse(11), _inverse(12), _inverse(13), _inverse(14), _inverse(15), _inverse(16), _inverse(18), _inverse(21), _inverse(25), _inverse(32)
};

typedef struct _pool_page {
	struct _pool_page* next;     // Pages of the same kind which have a free block, or empty pages of the same arena.
	struct _pool_page* previous;
	uint8_t*           memory;
	uint32_t           free[4];  // A bit for each block, from the highest one: set when it is free.
	uint8_t            kind;
	uint8_t            count;    // Blocks in the page.
	uint8_t            left;     // How many are free.
} _pool_page;

typedef struct {
	uint8_t*    memory; // The pages, and their size in bytes.
	uintptr_t   size;
	_pool_page* page;   // What is known of them, in the same order.
	_pool_page* empty;  // Those without any block.
	uintptr_t   left;   // How many there are.
	void*       block;  // What the firmware gave.
} _pool_arena;

static _pool_arena _pool_list[_POOL_ARENAS];
static uintptr_t   _pool_count = 0;
static _pool_page* _pool_ready[_POOL_KINDS];
static uintptr_t   _pool_asked = 0; // Small blocks asked for, until _POOL_AFTER.

// Takes more memory from the firmware. Each arena makes the whole larger by half.
static bool _pool_grow(void) {
	uintptr_t i, tempPages = 0;
	for(i = 0; i < _pool_count; i++)
		tempPages += (_pool_list[i].size / _POOL_PAGE);
	tempPages >>= 1;
	if(tempPages < 8)
		tempPages = 8;
	if(tempPages > 1024)
		tempPages = 1024;

	void* tempBlock = NULL;
	if(_pool_count < _POOL_ARENAS)
		tempBlock = __malloc((tempPages * (_POOL_PAGE + sizeof(_pool_page))) + 31);
	if((tempBlock == NULL) && (tempPages > 8) && (_pool_count < _POOL_ARENAS)) {
		tempPages = 8;
		tempBlock = __malloc((tempPages * (_POOL_PAGE + sizeof(_pool_page))) + 31);
	}
	if(tempBlock == NULL)
		return false;

	_pool_arena tempArena;
	tempArena.block  = tempBlock;
	tempArena.memory = (uint8_t*)(((uintptr_t)tempBlock + 31) & ~(uintptr_t)31);
	tempArena.size   = (tempPages * _POOL_PAGE);
	tempArena.page   = (_pool_page*)(tempArena.memory + tempArena.size);
	tempArena.left   = tempPages;
	tempArena.empty  = NULL;
	for(i = tempPages; i-- != 0;) {
		_pool_page* tempPage = &tempArena.page[i];
		tempPage->memory = (tempArena.memory + (i * _POOL_PAGE));
		tempPage->kind   = 0;
		tempPage->count  = 0; // It has no block: free() finds nothing there.
		tempPage->left   = 0;
		tempPage->next   = tempArena.empty;
		tempArena.empty  = tempPage;
	}

	uint32_t tempStatus = OSCPUSaveSR();
	bool     tempRoom   = (_pool_count < _POOL_ARENAS); // Another task may have taken the last place.
	if(tempRoom)
		_pool_list[_pool_count++] = tempArena;
	OSCPURestoreSR(tempStatus);
	if(!tempRoom)
		__free(tempBlock);
	return tempRoom;
}

// Gives an empty page to a kind of blocks: one of the oldest arena that has some, so that the others may become empty.
static _pool_page* _pool_page_take(uint32_t inKind) {
	uintptr_t i;
	for(i = 0; (i < _pool_count) && (_pool_list[i].empty == NULL); i++);
	if(i == _pool_count)
		return NULL;
	_pool_page* tempPage = _pool_list[i].empty;
	_pool_list[i].empty = tempPage->next;
	_pool_list[i].left--;

	uint32_t tempCount = ((_POOL_PAGE / 8) / _pool_units[inKind]);
	tempPage->kind     = inKind;
	tempPage->count    = tempCount;
	tempPage->left     = tempCount;
	tempPage->next     = NULL;
	tempPage->previous = NULL;
	for(i = 0; i < 4; i++, tempCount -= (tempCount < 32 ? tempCount : 32))
		tempPage->free[i] = (tempCount >= 32 ? 0xFFFFFFFF : ~(0xFFFFFFFF >> tempCount));
	_pool_ready[inKind] = tempPage;
	return tempPage;
}

static void* _pool_malloc(size_t inSize) {
	uint32_t tempUnits = ((inSize + _POOL_SPARE + 7) >> 3);
	uint32_t tempKind  = (tempUnits <= 16 ? (tempUnits - 1) : _pool_kind[tempUnits - 17]);
	uint32_t tempStatus;
	_pool_page* tempPage;
	for(;;) {
		tempStatus = OSCPUSaveSR();
		tempPage   = _pool_ready[tempKind];
		if((tempPage != NULL) || ((tempPage = _pool_page_take(tempKind)) != NULL))
			break;
		OSCPURestoreSR(tempStatus);
		if((_pool_asked < _POOL_AFTER) || !_pool_grow()) {
			_pool_asked++;
			return NULL;
		}
	}

	uint32_t* tempWord = tempPage->free;
	uint32_t  tempFree = *tempWord;
	uint32_t  tempAt   = 0;
	for(; tempFree == 0; tempAt += 32)
		tempFree = *(++tempWord);
	uint32_t tempBit = __builtin_clz(tempFree);
	*tempWord = (tempFree & ~(0x80000000 >> tempBit));
	void* tempOut = (tempPage->memory + ((tempAt + tempBit) * (_pool_units[tempKind] << 3)));
	if(--tempPage->left == 0) {
		_pool_ready[tempKind] = tempPage->next;
		if(tempPage->next != NULL)
			tempPage->next->previous = NULL;
	}
	OSCPURestoreSR(tempStatus);
	return tempOut;
}

// The page which holds an address, or NULL if it is not one of a small block. Also gives the arena.
static inline _pool_page* _pool_find(const void* inPtr, _pool_arena** outArena) {
	_pool_arena* tempArena = &_pool_list[_pool_count];
	while(tempArena != _pool_list) {
		tempArena--;
		uintptr_t tempOffset = ((uintptr_t)inPtr - (uintptr_t)tempArena->memory);
		if(tempOffset < tempArena->size) {
			*outArena = tempArena;
			return &tempArena->page[tempOffset / _POOL_PAGE];
		}
	}
	return NULL;
}

// Returns false if the block is not one of these.
static bool _pool_free(void* inPtr) {
	void*        tempBlock  = NULL;
	uint32_t     tempStatus = OSCPUSaveSR();
	_pool_arena* tempArena;
	_pool_page*  tempPage = _pool_find(inPtr, &tempArena);
	if(tempPage == NULL) {
		OSCPURestoreSR(tempStatus);
		return false;
	}

	uint32_t tempKind   = tempPage->kind;
	uint32_t tempUnits  = _pool_units[tempKind];
	uint32_t tempOffset = ((uintptr_t)inPtr - (uintptr_t)tempPage->memory);
	uint32_t tempAt     = (((tempOffset >> 3) * _pool_inverse[tempKind]) >> 15);
	uint32_t tempBit    = (0x80000000 >> (tempAt & 31));
	// Like the firmware, ignores the address of something else than a block, and a block which is free already.
	if((tempAt < tempPage->count) && ((tempAt * (tempUnits << 3)) == tempOffset) && !(tempPage->free[tempAt >> 5] & tempBit)) {
		tempPage->free[tempAt >> 5] |= tempBit;
		if(tempPage->left++ == 0) {
			tempPage->next     = _pool_ready[tempKind];
			tempPage->previous = NULL;
			if(tempPage->next != NULL)
				tempPage->next->previous = tempPage;
			_pool_ready[tempKind] = tempPage;
		}
		if(tempPage->left == tempPage->count) {
			if(tempPage->previous != NULL)
				tempPage->previous->next = tempPage->next;
			else
				_pool_ready[tempKind] = tempPage->next;
			if(tempPage->next != NULL)
				tempPage->next->previous = tempPage->previous;
			tempPage->next   = tempArena->empty;
			tempArena->empty = tempPage;
			tempArena->left++;
			// An arena without any block goes back to the firmware, except the first one. A small one stays as long as the
			// others have little room, or a program that always takes and frees the same blocks might need it at once.
			if(((tempArena->left * _POOL_PAGE) == tempArena->size) && (tempArena != _pool_list)) {
				_pool_arena* tempLast  = &_pool_list[_pool_count - 1];
				uintptr_t    tempOther = 0, i;
				for(i = 0; i < _pool_count; i++)
					tempOther += _pool_list[i].left;
				if((tempArena->left > 32) || ((tempOther - tempArena->left) >= 4)) {
					tempBlock = tempArena->block;
					for(; tempArena != tempLast; tempArena++)
						tempArena[0] = tempArena[1];
					_pool_count--;
				}
			}
		}
	}
	OSCPURestoreSR(tempStatus);
	if(tempBlock != NULL)
		__free(tempBlock);
	return true;
}

// Size of a small block, or 0 if it is not one.
static size_t _pool_size(const void* inPtr) {
	uint32_t     tempStatus = OSCPUSaveSR();
	_pool_arena* tempArena;
	_pool_page*  tempPage = _pool_find(inPtr, &tempArena);
	size_t       tempSize = (tempPage != NULL ? (size_t)((_pool_units[tempPage->kind] << 3) - _POOL_SPARE) : 0);
	OSCPURestoreSR(tempStatus);
	return tempSize;
}


// Bytes in the small blocks which are taken: for the tests of the bench, which look for what is never freed.
size_t _pool_used(void) {
	uint32_t  tempStatus = OSCPUSaveSR();
	size_t    tempUsed   = 0;
	uintptr_t i, j;
	for(i = 0; i < _pool_count; i++) {
		for(j = 0; j < (_pool_list[i].size / _POOL_PAGE); j++) {
			_pool_page* tempPage = &_pool_list[i].page[j];
			tempUsed += ((uint32_t)(tempPage->count - tempPage->left) * (_pool_units[tempPage->kind] << 3));
		}
	}
	OSCPURestoreSR(tempStatus);
	return tempUsed;
}



void *_malloc(size_t size) {
	if(size <= _POOL_MAX) {
		void* tempSmall = _pool_malloc(size);
		if(tempSmall != NULL)
			return tempSmall;
	}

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

	size_t tempSmall = _pool_size(ptr);
	if(tempSmall != 0) {
		if((size <= tempSmall) && ((size > (tempSmall >> 1)) || (tempSmall <= 28)))
			return ptr;
		tempAlloc = _malloc(size);
		if(tempAlloc == NULL)
			return NULL;
		memcpy(tempAlloc, ptr, (size < tempSmall ? size : tempSmall));
		_free(ptr);
		return tempAlloc;
	}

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
	if((ptr == NULL) || _pool_free(ptr))
		return;

	if(!_alloc_block_delete(_alloc_list, ptr)) {
		uint32_t       tempStatus = OSCPUSaveSR();
		_align_block** tempLink   = _align_block_find(ptr);
		_align_block*  tempAlign  = *tempLink;
		if(tempAlign != NULL) {
			*tempLink = tempAlign->next;
			ptr = tempAlign->real;
		}
		OSCPURestoreSR(tempStatus);
	}
	__free(ptr);
}



void* calloc(size_t num, size_t size) {
	if(((uint64_t)num * size) > SIZE_MAX)
		return NULL;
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
	tempBlock->real  = tempAlloc;
	tempBlock->bound = align;
	tempBlock->size  = size;
	uint32_t tempStatus = OSCPUSaveSR();
	tempBlock->next = *tempLink;
	*tempLink = tempBlock;
	OSCPURestoreSR(tempStatus);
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
	while(_pool_count != 0)
		__free(_pool_list[--_pool_count].block);
	_alloc_block_cleanup(_alloc_list);
	_align_block_cleanup();
}
