#include <malloc.h>
#include <errno.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <dingoo/ucos2.h>
#ifdef MPU_JZ4740
#include <dingoo/slcd.h>
#endif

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



// Nothing uses the memory between the end of the application and the heap of the firmware while the application runs: 3 to 5 MB
// for most of them. malloc() takes it when the firmware has none left. Then it takes the 3.25 MB between the end of the firmware
// and the beginning of the application, which nothing uses either, and in the end the three areas of _idle_list. It does the
// same with what malloc_add() is given.
// As in the firmware, what is known of the blocks is in a table, apart from them: a program that writes after the end of one of
// them does no more harm. This table is read from its beginning, which is quick: these blocks are few, since the small ones come
// from the arenas below.
typedef struct {
	uintptr_t start;
	uintptr_t size; // Up to the next block, a multiple of 32. Its lowest bit is set when the block is taken.
} _spare_block;

#define _SPARE_COUNT 256        // The most there can be, free ones included. They are in the order of their addresses.
#define _SPARE_AFTER 16         // Bytes left after each block: as many as the firmware leaves.
#define _HEAP_START  0x81000000 // Heap of the firmware of the A320. Its first block is the image of the screen.
#define _HEAP_END    0x82000000
#define _BOOT_TABLE  0x80E80000 // The firmware writes these few addresses when it starts: they are given back as they were.

// In all the versions of the firmware of the A320 that were read (1.01, 1.02, 1.03, 1.1, 1.20, 1.22 and four made from them), the
// last thing below the application is the stack of the task that runs it, 64 KB which end from 0x806B7D50 to 0x806BBEA0. No
// instruction makes an address between it and 0x80A00000. With another firmware, whose stack is somewhere else, nothing is
// taken there.
#define _STACK_FIRST 0x806A7D50
#define _STACK_LAST  0x806BBEA0
#define _LOW_START   0x806C0000

#ifdef MPU_JZ4740
// The firmware keeps these areas among its own variables for things which do not run at the same time as an application: the
// voice that reads its books, the echo of its music, and the stacks of the two tasks that play a film. In all the versions above,
// nothing that can run during an application makes an address in them. Two instructions of the firmware, lui and addiu, which
// make an address in the area, tell that it is there. It is taken only if it is still full of zeros: then nothing has been in it
// since the console was started. It is full of zeros again when the application ends.
typedef struct {
	uintptr_t code; // Where the two instructions are.
	uintptr_t made; // The address that they make.
	uintptr_t start;
	uintptr_t size;
} _idle_area;

#define _IDLE_VOICE(inCode, inMade) { (inCode), (inMade), ((inMade) - 511),     0xA4268 }
#define _IDLE_ECHO(inCode, inMade)  { (inCode), (inMade), (inMade),             0x50000 }
#define _IDLE_FILM(inCode, inMade)  { (inCode), (inMade), ((inMade) - 0x2FFFC), 0x30000 }
#define _IDLE_COUNT 16
static const _idle_area _idle_list[_IDLE_COUNT] = {
	_IDLE_VOICE(0x8001E480, 0x802D2B17), // 1.01, 1.02
	_IDLE_VOICE(0x8001E1C0, 0x802D2B27), // 1.03 and three made from it
	_IDLE_VOICE(0x8001EEF0, 0x802D3B27), // 1.1
	_IDLE_VOICE(0x8001EF00, 0x802D3B27), // 1.20 and one made from it
	_IDLE_VOICE(0x8001EFB0, 0x802D6B27), // 1.22
	_IDLE_ECHO(0x801245A8, 0x80441D90),  // 1.01
	_IDLE_ECHO(0x801245C8, 0x80441D90),  // 1.02
	_IDLE_ECHO(0x80124308, 0x80441DB0),  // 1.03
	_IDLE_ECHO(0x801250E8, 0x80442DB0),  // 1.1
	_IDLE_ECHO(0x801250E8, 0x80442E90),  // 1.20
	_IDLE_ECHO(0x80125328, 0x80445EB0),  // 1.22
	_IDLE_FILM(0x80021E3C, 0x8052BD8C),  // 1.01, 1.02
	_IDLE_FILM(0x80021B7C, 0x8052BDAC),  // 1.03
	_IDLE_FILM(0x800228AC, 0x8052CDAC),  // 1.1
	_IDLE_FILM(0x800228BC, 0x8052CE8C),  // 1.20
	_IDLE_FILM(0x8002297C, 0x8052FEDC)   // 1.22
};
static uint32_t _idle_taken = 0; // A bit for each area which has been taken.
#endif

static _spare_block* _spare_list  = NULL; // In the first part of this memory that is added.
static uintptr_t     _spare_count = 0;
static uintptr_t     _spare_step  = 0;    // How many of the parts below have been added: see _spare_more().
#ifdef MPU_JZ4740
extern uint8_t   _end[];                             // End of the application, from dingoo.xn.
extern uint8_t   _ftext[]     __attribute__((weak)); // Its beginning.
extern uintptr_t _start_stack __attribute__((weak)); // From start.c.
static uint32_t _boot_table[8];
static bool     _boot_saved = false;
#endif

static void _spare_insert(uintptr_t inIndex, uintptr_t inStart, uintptr_t inSize) {
	uintptr_t i;
	for(i = _spare_count++; i != inIndex; i--)
		_spare_list[i] = _spare_list[i - 1];
	_spare_list[inIndex].start = inStart;
	_spare_list[inIndex].size  = inSize;
}

// Joins a free block with the next one, when it is free too and follows it.
static void _spare_join(uintptr_t inIndex) {
	_spare_block* tempBlock = &_spare_list[inIndex];
	if(((inIndex + 1) >= _spare_count) || ((tempBlock[0].size | tempBlock[1].size) & 1))
		return;
	if((tempBlock[0].start + tempBlock[0].size) != tempBlock[1].start)
		return;
	tempBlock[0].size += tempBlock[1].size;
	_spare_count--;
	for(inIndex++; inIndex != _spare_count; inIndex++)
		_spare_list[inIndex] = _spare_list[inIndex + 1];
}

// Keeps the beginning of a free block, and makes another one with the rest. They stay together when the table is full.
static void _spare_cut(uintptr_t inIndex, uintptr_t inSize) {
	uintptr_t tempRest = (_spare_list[inIndex].size - inSize);
	if((tempRest == 0) || (_spare_count == _SPARE_COUNT))
		return;
	_spare_insert((inIndex + 1), (_spare_list[inIndex].start + inSize), tempRest);
	_spare_list[inIndex].size = inSize;
}

int malloc_add(void* inStart, size_t inSize) {
	uintptr_t tempStart = (((uintptr_t)inStart + 31) & ~(uintptr_t)31);
	uintptr_t tempEnd   = (((uintptr_t)inStart + inSize) & ~(uintptr_t)31);
	if((tempEnd <= tempStart) || ((tempEnd - tempStart) > inSize))
		return 0;

	uint32_t  tempStatus = OSCPUSaveSR();
	uintptr_t tempTable  = (_spare_list == NULL ? (_SPARE_COUNT * sizeof(_spare_block)) : 0);
	uintptr_t i;
	for(i = 0; (i < _spare_count) && (_spare_list[i].start < tempStart); i++);
	// Not twice the same memory.
	bool tempRoom = (((tempEnd - tempStart) > tempTable) && (_spare_count != _SPARE_COUNT));
	if((i != 0) && ((_spare_list[i - 1].start + (_spare_list[i - 1].size & ~(uintptr_t)1)) > tempStart))
		tempRoom = false;
	if((i != _spare_count) && (_spare_list[i].start < tempEnd))
		tempRoom = false;
	if(tempRoom) {
		if(_spare_list == NULL)
			_spare_list = (_spare_block*)tempStart;
		tempStart += tempTable;
		_spare_insert(i, tempStart, (tempEnd - tempStart));
		_spare_join(i);
		if(i != 0)
			_spare_join(i - 1);
	}
	OSCPURestoreSR(tempStatus);
	return tempRoom;
}

#ifdef MPU_JZ4740
// Tells whether this firmware has this area.
static inline bool _idle_exists(uintptr_t inIndex) {
	const uint32_t* tempCode = (const uint32_t*)_idle_list[inIndex].code;
	return (((tempCode[0] >> 26) == 0x0F) && ((tempCode[1] >> 26) == 0x09)
		&& (((tempCode[0] << 16) + (uint32_t)(int16_t)tempCode[1]) == _idle_list[inIndex].made));
}

// Tells which areas are there, and full of zeros. This reads up to 1.2 MB: the interrupts must not wait for it.
static uint32_t _idle_find(void) {
	uint32_t  tempFound = 0;
	uintptr_t i;
	for(i = 0; i < _IDLE_COUNT; i++) {
		if(!_idle_exists(i))
			continue;
		const uint32_t* tempWord = (const uint32_t*)((_idle_list[i].start + 31) & ~(uintptr_t)31);
		const uint32_t* tempEnd  = (const uint32_t*)((_idle_list[i].start + _idle_list[i].size) & ~(uintptr_t)31);
		for(; (tempWord != tempEnd) && ((tempWord[0] | tempWord[1] | tempWord[2] | tempWord[3]
			| tempWord[4] | tempWord[5] | tempWord[6] | tempWord[7]) == 0); tempWord += 8);
		if(tempWord == tempEnd)
			tempFound |= (1u << i);
	}
	return tempFound;
}
#endif

// Adds the next part of the memory that is known to be free: the one after the application first, then the one before it, and
// then what the firmware does not use while an application runs. It is given _spare_step as it was before the last try. Returns
// false when there has been nothing more to add since.
static bool _spare_more(uintptr_t inStep) {
#ifdef MPU_JZ4740
	// On a console whose screen is somewhere else, the memory may not be used as it is on the A320.
	bool      tempKnown  = (((uintptr_t)_lcd_get_frame() & 0xFFFF0000) == _HEAP_START);
	uint32_t  tempIdle   = (((inStep == 2) && tempKnown) ? _idle_find() : 0);
#endif
	uint32_t  tempStatus = OSCPUSaveSR();
	uintptr_t tempStep   = _spare_step;
	if((tempStep == inStep) && (tempStep < 3)) {
		_spare_step++;
#ifdef MPU_JZ4740
		if((tempStep == 0) && tempKnown && ((uintptr_t)_end < _HEAP_START)) {
			if((uintptr_t)_end <= _BOOT_TABLE) {
				memcpy(_boot_table, (const void*)_BOOT_TABLE, sizeof(_boot_table));
				_boot_saved = true;
			}
			malloc_add(_end, (_HEAP_START - (uintptr_t)_end));
		}
		if((tempStep == 1) && tempKnown && (&_start_stack != NULL) && (_start_stack > _STACK_FIRST) && (_start_stack < _STACK_LAST)
			&& ((uintptr_t)_ftext > _LOW_START))
			malloc_add((void*)_LOW_START, ((uintptr_t)_ftext - _LOW_START));
		if(tempStep == 2) {
			uintptr_t i;
			for(i = 0; i < _IDLE_COUNT; i++) {
				if((tempIdle & (1u << i)) && malloc_add((void*)_idle_list[i].start, _idle_list[i].size))
					_idle_taken |= (1u << i);
			}
		}
#endif
	}
	tempStep = _spare_step;
	OSCPURestoreSR(tempStatus);
	return (tempStep != inStep);
}

// At the end of the application.
static void _spare_stop(void) {
#ifdef MPU_JZ4740
	uintptr_t i;
	if(_boot_saved)
		memcpy((void*)_BOOT_TABLE, _boot_table, sizeof(_boot_table));
	_boot_saved = false;
	for(i = 0; i < _IDLE_COUNT; i++) {
		if(_idle_taken & (1u << i))
			memset((void*)_idle_list[i].start, 0, _idle_list[i].size);
	}
	_idle_taken = 0;
#endif
	_spare_count = 0;
	_spare_list  = NULL;
	_spare_step  = 0;
}

// What the table says of a block of this size.
static inline uintptr_t _spare_round(size_t inSize) {
	return ((inSize + _SPARE_AFTER + 31) & ~(uintptr_t)31);
}

// First block which is large enough, or _spare_count.
static uintptr_t _spare_fit(uintptr_t inIndex, uintptr_t inSize) {
	for(; (inIndex < _spare_count) && ((_spare_list[inIndex].size < inSize) || (_spare_list[inIndex].size & 1)); inIndex++);
	return inIndex;
}

static void* _spare_malloc(size_t inSize) {
	if(inSize > (SIZE_MAX >> 1))
		return NULL;
	void*     tempOut  = NULL;
	uintptr_t tempSize = _spare_round(inSize);
	uintptr_t tempStep;
	do {
		uint32_t  tempStatus = OSCPUSaveSR();
		uintptr_t i          = 0;
		tempStep = _spare_step;
#ifdef MPU_JZ4740
		// The memory before the application is only for the programs that would have none left otherwise, and that of the
		// firmware comes last.
		uintptr_t j;
		for(j = 0; (j < _spare_count) && (_spare_list[j].start < _LOW_START); j++);
		for(i = j; (i < _spare_count) && (_spare_list[i].start < (uintptr_t)_end); i++);
		i = _spare_fit(i, tempSize);
		if(i == _spare_count)
			i = _spare_fit(j, tempSize);
		if(i == _spare_count)
			i = 0;
#endif
		i = _spare_fit(i, tempSize);
		if(i != _spare_count) {
			_spare_cut(i, tempSize);
			_spare_list[i].size |= 1;
			tempOut = (void*)_spare_list[i].start;
		}
		OSCPURestoreSR(tempStatus);
	} while((tempOut == NULL) && _spare_more(tempStep));
	return tempOut;
}

// Number of the block at this address, or _spare_count if there is none which is taken.
static uintptr_t _spare_find(const void* inPtr) {
	uintptr_t i = 0;
	if((_spare_count != 0) && ((uintptr_t)inPtr <= _spare_list[_spare_count - 1].start))
		for(; (i < _spare_count) && ((_spare_list[i].start != (uintptr_t)inPtr) || !(_spare_list[i].size & 1)); i++);
	else
		i = _spare_count;
	return i;
}

// Returns false if the block is not one of these.
static bool _spare_free(void* inPtr) {
	uint32_t  tempStatus = OSCPUSaveSR();
	uintptr_t tempIndex  = _spare_find(inPtr);
	bool      tempFound  = (tempIndex != _spare_count);
	if(tempFound) {
		_spare_list[tempIndex].size &= ~(uintptr_t)1;
		_spare_join(tempIndex);
		if(tempIndex != 0)
			_spare_join(tempIndex - 1);
	}
	OSCPURestoreSR(tempStatus);
	return tempFound;
}

// Bytes in a block, or 0 if it is not one of these.
static size_t _spare_size(const void* inPtr) {
	uint32_t  tempStatus = OSCPUSaveSR();
	uintptr_t tempIndex  = _spare_find(inPtr);
	size_t    tempSize   = (tempIndex != _spare_count ? ((_spare_list[tempIndex].size & ~(uintptr_t)1) - _SPARE_AFTER) : 0);
	OSCPURestoreSR(tempStatus);
	return tempSize;
}

// Changes the size of a block where it is, which may need the next one to be free. Tells whether it is done.
static bool _spare_resize(void* inPtr, size_t inSize) {
	if(inSize > (SIZE_MAX >> 1))
		return false;
	uintptr_t tempSize   = _spare_round(inSize);
	uint32_t  tempStatus = OSCPUSaveSR();
	uintptr_t tempIndex  = _spare_find(inPtr);
	bool      tempDone   = false;
	if(tempIndex != _spare_count) {
		_spare_block* tempBlock = &_spare_list[tempIndex];
		uintptr_t     tempOld   = (tempBlock->size &= ~(uintptr_t)1);
		_spare_join(tempIndex);
		tempDone = (tempBlock->size >= tempSize);
		_spare_cut(tempIndex, (tempDone ? tempSize : tempOld));
		tempBlock->size |= 1;
	}
	OSCPURestoreSR(tempStatus);
	return tempDone;
}

// Bytes that can still be taken in these blocks: in the largest one, or in all those which have 4 KB or more.
static size_t _spare_left(bool inAll) {
	while(_spare_more(_spare_step));
	size_t    tempLeft   = 0;
	uint32_t  tempStatus = OSCPUSaveSR();
	uintptr_t i;
	for(i = 0; i < _spare_count; i++) {
		size_t tempSize = (_spare_list[i].size & 1 ? 0 : (_spare_list[i].size - _SPARE_AFTER));
		if(inAll)
			tempLeft += (tempSize >= 4096 ? tempSize : 0);
		else if(tempSize > tempLeft)
			tempLeft = tempSize;
	}
	OSCPURestoreSR(tempStatus);
	return tempLeft;
}

// The blocks that the SDK takes for itself: from the firmware first.
static void* _large_malloc(size_t inSize) {
	void* tempBlock = __malloc(inSize);
	return (tempBlock != NULL ? tempBlock : _spare_malloc(inSize));
}

static void _large_free(void* inPtr) {
	if(!_spare_free(inPtr))
		__free(inPtr);
}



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
	_alloc_block* tempBlock = (_alloc_block*)_large_malloc(sizeof(_alloc_block));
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
				_large_free(tempNext);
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
	_large_free(inBlock);
}



// This is written just before each block given by memalign(). The blocks are found by their address, in one of a few lists.
typedef struct _align_block {
	struct _align_block* next;
	void*                real; // What _large_malloc() gave.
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
			_large_free(tempBlock->real);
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
	void*       block;  // What _large_malloc() gave.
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
		tempBlock = _large_malloc((tempPages * (_POOL_PAGE + sizeof(_pool_page))) + 31);
	if((tempBlock == NULL) && (tempPages > 8) && (_pool_count < _POOL_ARENAS)) {
		tempPages = 8;
		tempBlock = _large_malloc((tempPages * (_POOL_PAGE + sizeof(_pool_page))) + 31);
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
		_large_free(tempBlock);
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
		_large_free(tempBlock);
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
		return _spare_malloc(size);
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

	size_t tempSpare = _spare_size(ptr);
	if(tempSpare != 0) {
		if(_spare_resize(ptr, size))
			return ptr;
		tempAlloc = _malloc(size);
		if(tempAlloc == NULL)
			return NULL;
		memcpy(tempAlloc, ptr, (size < tempSpare ? size : tempSpare));
		_free(ptr);
		return tempAlloc;
	}

	tempAlloc = __realloc(ptr, size);
#ifdef MPU_JZ4740
	if((tempAlloc == NULL) && ((tempAlloc = _spare_malloc(size)) != NULL)) {
		// The firmware always moves the block, and has no room for another one. How large it was is not known: what follows it is
		// copied too when it was smaller.
		size_t tempRead = (_HEAP_END - (uintptr_t)ptr);
		memcpy(tempAlloc, ptr, (size < tempRead ? size : tempRead));
		_alloc_block_delete(_alloc_list, ptr);
		__free(ptr);
		return tempAlloc;
	}
#endif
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
	_large_free(ptr);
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

	void* tempAlloc = _large_malloc(sizeof(_align_block) + (align - 1) + size);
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
static size_t _firmware_largest(void) {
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

size_t malloc_largest(void) {
	size_t tempFirmware = _firmware_largest();
	size_t tempSpare    = _spare_left(false);
	return (tempFirmware > tempSpare ? tempFirmware : tempSpare);
}

size_t malloc_available(void) {
	// Takes the largest block left, again and again, then gives them all back. Each one holds the address of the previous one.
	void*  tempList  = NULL;
	size_t tempTotal = 0;
	for(;;) {
		size_t tempSize = _firmware_largest();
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
	return (tempTotal + _spare_left(true));
}



bool _memsys_init() {
	_alloc_list = _alloc_block_create();
	return (_alloc_list != NULL);
}

void _memsys_cleanup() {
	while(_pool_count != 0)
		_large_free(_pool_list[--_pool_count].block);
	_alloc_block_cleanup(_alloc_list);
	_align_block_cleanup();
	_spare_stop();
}
