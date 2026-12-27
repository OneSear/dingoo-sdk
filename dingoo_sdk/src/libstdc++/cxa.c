// What the newer versions of g++ call for the objects that last as long as the application: __cxa_atexit() to destroy them
// at the end, and __cxa_guard_*() to build only once those of a function, at its first call. The compiler of the SDK does
// the same with -fuse-cxa-atexit, and without -fno-threadsafe-statics.
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <dingoo/ucos2.h>

// g++ gives its address to __cxa_atexit(): it would tell a shared library from another, and there is none.
void* __dso_handle = NULL;

typedef struct {
	void (*function)(void*);
	void* argument;
} _cxa_exit_t;

// The destructors left to call. The table has room for 8 of them, then for twice the last power of two.
static _cxa_exit_t* _cxa_exit_table = NULL;
static uintptr_t    _cxa_exit_count = 0;

// Calls the last destructor. It forgets it first: the destructor may call exit().
static void _cxa_exit_last(void) {
	_cxa_exit_t tempLast = _cxa_exit_table[--_cxa_exit_count];
	if(_cxa_exit_count == 0) {
		free(_cxa_exit_table);
		_cxa_exit_table = NULL;
	}
	tempLast.function(tempLast.argument);
}

// Every call adds _cxa_exit_last() to the functions of atexit(): the end of the application then calls the destructors and
// these functions together, the last ones first, as the C++ standard asks. Like atexit(), it returns 0 if it has succeeded.
int __cxa_atexit(void (*func)(void*), void* arg, void* dso_handle) {
	(void)dso_handle;

	uintptr_t tempCount = _cxa_exit_count;
	if((tempCount < 8) ? (_cxa_exit_table == NULL) : ((tempCount & (tempCount - 1)) == 0)) {
		uintptr_t    tempRoom    = (tempCount < 8 ? 8 : (tempCount << 1));
		_cxa_exit_t* tempRealloc = (_cxa_exit_t*)realloc(_cxa_exit_table, (sizeof(_cxa_exit_t) * tempRoom));
		if(tempRealloc == NULL)
			return -1;
		_cxa_exit_table = tempRealloc;
	}
	if(atexit(_cxa_exit_last) != 0) {
		if(tempCount == 0) {
			free(_cxa_exit_table);
			_cxa_exit_table = NULL;
		}
		return -1;
	}
	_cxa_exit_table[tempCount].function = func;
	_cxa_exit_table[tempCount].argument = arg;
	_cxa_exit_count = (tempCount + 1);
	return 0;
}



// The guard of an object has 64 bits. Its first byte tells that the object is built: the code of the compiler reads it, and
// calls nothing once it is set. The second byte tells here that a task is building the object.

// Returns 1 if the caller must build the object, then call __cxa_guard_release(), or __cxa_guard_abort() if it fails.
// Returns 0 if the object is built, after having waited if another task was building it. The standard does not say what
// happens when a function builds its object by calling itself: here it waits for ever.
int __cxa_guard_acquire(int64_t* guard) {
	volatile uint8_t* tempGuard = (volatile uint8_t*)guard;
	while(true) {
		uint32_t tempStatus = OSCPUSaveSR();
		bool     tempBuilt  = (tempGuard[0] != 0);
		bool     tempBusy   = (tempGuard[1] != 0);
		if(!tempBuilt && !tempBusy)
			tempGuard[1] = 1;
		OSCPURestoreSR(tempStatus);
		if(tempBuilt)
			return 0;
		if(!tempBusy)
			return 1;
		OSTimeDly(1);
	}
}

void __cxa_guard_release(int64_t* guard) {
	volatile uint8_t* tempGuard = (volatile uint8_t*)guard;
	tempGuard[0] = 1;
	tempGuard[1] = 0;
}

void __cxa_guard_abort(int64_t* guard) {
	volatile uint8_t* tempGuard = (volatile uint8_t*)guard;
	tempGuard[1] = 0;
}
