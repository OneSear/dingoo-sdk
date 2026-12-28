#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>

// What GCC 12 and the newer ones need for "-fprofile-generate -fno-profile-values": the application counts how many times each
// of its parts runs, and these functions write the counters to the card when it ends. tools/gcda gives them to the compiler,
// which makes the application faster with "-fprofile-use": see doc/gcc12.txt.
// Without -fno-profile-values, the compiler also counts other things, and uses rdhwr, an instruction that the processor of the
// console does not have: the linker then stops on the functions which are missing here.



// The tables that the compiler makes for each source file.
typedef struct _gcov_file _gcov_file;

typedef struct {
	const _gcov_file* owner; // A function that several source files define belongs to only one of them.
	uint32_t          number;
	uint32_t          checksum[2];
	uint32_t          count;
	int64_t*          counter;
} _gcov_function;

struct _gcov_file {
	uint32_t    version;
	_gcov_file* next;
	uint32_t    stamp;
	uint32_t    checksum;
	const char* name; // Path of the file to give to the compiler, on the computer.
	// One word for each kind of counters that the compiler has: the address of __gcov_merge_add() for the first one, which is the
	// only one used here, then 0. There are 8 of them for GCC 12 and 13, and 9 for GCC 14. The number of functions comes after
	// them, then the address of their table.
	uint32_t    rest[1];
};

#define _GCOV_FIRST_VERSION 0x4232 // "B2": GCC 12. The older ones have other tables.
#define _GCOV_KINDS_MAX     16
#define _GCOV_MAGIC         0x67636461 // "gcda"
#define _GCOV_TAG_SUMMARY   0xA1000000
#define _GCOV_TAG_FUNCTION  0x01000000
#define _GCOV_TAG_COUNTERS  0x01A10000

static _gcov_file* _gcov_list = NULL;
static bool        _gcov_done = false;
static uint32_t    _gcov_buffer[512];
static uintptr_t   _gcov_used;



// The compiler only needs its address.
void __gcov_merge_add(int64_t* ioValue, uint32_t inCount) {
	(void)ioValue;
	(void)inCount;
}

// Returns the number of functions of a source file, and their table. A function may have no entry there.
static uint32_t _gcov_functions(const _gcov_file* inFile, const _gcov_function* const** outTable) {
	uint32_t i;
	for(i = 1; (i < _GCOV_KINDS_MAX) && (inFile->rest[i] == 0); i++);
	if((i == _GCOV_KINDS_MAX) || (inFile->rest[0] != (uint32_t)__gcov_merge_add) || (inFile->rest[i] == (uint32_t)__gcov_merge_add))
		return 0;
	*outTable = (const _gcov_function* const*)inFile->rest[i + 1];
	return inFile->rest[i];
}

// Called before main(), once for each source file.
void __gcov_init(_gcov_file* inFile) {
	const _gcov_function* const* tempTable;
	if(((inFile->version >> 16) < _GCOV_FIRST_VERSION) || (_gcov_functions(inFile, &tempTable) == 0))
		return;
	inFile->next = _gcov_list;
	_gcov_list   = inFile;
}

static void _gcov_write(FILE* inStream, uint32_t inWord) {
	_gcov_buffer[_gcov_used++] = inWord;
	if(_gcov_used == (sizeof(_gcov_buffer) / sizeof(uint32_t))) {
		fwrite(_gcov_buffer, sizeof(uint32_t), _gcov_used, inStream);
		_gcov_used = 0;
	}
}

// Returns the largest counter of the application, and sets them all to 0 if asked to.
static uint32_t _gcov_scan(bool inClear) {
	int64_t           tempLargest = 0;
	const _gcov_file* tempFile;
	for(tempFile = _gcov_list; tempFile != NULL; tempFile = tempFile->next) {
		const _gcov_function* const* tempTable;
		uint32_t i, j, tempCount = _gcov_functions(tempFile, &tempTable);
		for(i = 0; i < tempCount; i++) {
			const _gcov_function* tempFunction = tempTable[i];
			if((tempFunction == NULL) || (tempFunction->owner != tempFile))
				continue;
			for(j = 0; j < tempFunction->count; j++) {
				if(tempFunction->counter[j] > tempLargest)
					tempLargest = tempFunction->counter[j];
				if(inClear)
					tempFunction->counter[j] = 0;
			}
		}
	}
	return (uint32_t)tempLargest;
}

// For each source file, the size of its name, its name, and what the libgcov of GCC writes in a file which has this name.
static void _gcov_write_file(FILE* inStream, const _gcov_file* inFile, uint32_t inLargest) {
	uint32_t i, j, tempSize = 0;
	while(inFile->name[tempSize++] != '\0');
	_gcov_write(inStream, ((tempSize + 3) & ~3));
	for(i = 0; i < tempSize; i += 4) {
		uint32_t tempWord = 0;
		for(j = 0; (j < 4) && ((i + j) < tempSize); j++)
			tempWord |= ((uint32_t)(uint8_t)inFile->name[i + j] << (8 * j));
		_gcov_write(inStream, tempWord);
	}

	_gcov_write(inStream, _GCOV_MAGIC);
	_gcov_write(inStream, inFile->version);
	_gcov_write(inStream, inFile->stamp);
	_gcov_write(inStream, inFile->checksum);
	_gcov_write(inStream, _GCOV_TAG_SUMMARY);
	_gcov_write(inStream, 8);
	_gcov_write(inStream, 1); // Times the application was run.
	_gcov_write(inStream, inLargest);
	const _gcov_function* const* tempTable;
	uint32_t tempCount = _gcov_functions(inFile, &tempTable);
	for(i = 0; i < tempCount; i++) {
		const _gcov_function* tempFunction = tempTable[i];
		bool                  tempOwned    = ((tempFunction != NULL) && (tempFunction->owner == inFile));
		_gcov_write(inStream, _GCOV_TAG_FUNCTION);
		_gcov_write(inStream, (tempOwned ? 12 : 0));
		if(!tempOwned)
			continue;
		_gcov_write(inStream, tempFunction->number);
		_gcov_write(inStream, tempFunction->checksum[0]);
		_gcov_write(inStream, tempFunction->checksum[1]);
		// Counters that are all 0 are not written: the size is negative.
		for(j = 0; (j < tempFunction->count) && (tempFunction->counter[j] == 0); j++);
		bool tempZero = (j == tempFunction->count);
		_gcov_write(inStream, _GCOV_TAG_COUNTERS);
		_gcov_write(inStream, (tempZero ? -(tempFunction->count * 8) : (tempFunction->count * 8)));
		for(j = 0; (j < tempFunction->count) && !tempZero; j++) {
			_gcov_write(inStream, (uint32_t)tempFunction->counter[j]);
			_gcov_write(inStream, (uint32_t)(tempFunction->counter[j] >> 32));
		}
	}
	_gcov_write(inStream, 0);
}

// Writes the counters in the directory of the application, in a new file each time: GCOV00.DAT, GCOV01.DAT...
void __gcov_dump(void) {
	if(_gcov_done || (_gcov_list == NULL))
		return;
	_gcov_done = true;

	char     tempName[] = "GCOV00.DAT";
	FILE*    tempStream;
	uint32_t i;
	for(i = 1; (tempStream = fopen(tempName, "rb")) != NULL; i++) {
		fclose(tempStream);
		if(i == 100)
			return;
		tempName[4] = ('0' + (i / 10));
		tempName[5] = ('0' + (i % 10));
	}
	tempStream = fopen(tempName, "wb");
	if(tempStream == NULL)
		return;

	uint32_t          tempLargest = _gcov_scan(false);
	const _gcov_file* tempFile;
	_gcov_used = 0;
	for(tempFile = _gcov_list; tempFile != NULL; tempFile = tempFile->next)
		_gcov_write_file(tempStream, tempFile, tempLargest);
	if(_gcov_used != 0)
		fwrite(_gcov_buffer, sizeof(uint32_t), _gcov_used, tempStream);
	fclose(tempStream);
}

// Sets the counters to 0. An application may count from here, and up to a call to __gcov_dump(), only what matters: the game
// itself and not the loading, for instance.
void __gcov_reset(void) {
	_gcov_scan(true);
	_gcov_done = false;
}

// Called when the application ends, once for each source file: the first one writes everything.
void __gcov_exit(void) {
	__gcov_dump();
}
