// gcda : gives to the compiler the counters that an application wrote on the console.
//
//   gcda GCOV00.DAT [GCOV01.DAT...]
//
// The application was compiled with "-fprofile-generate -fno-profile-values" and wrote these files when it ended. This makes the
// .gcda files that "-fprofile-use" looks for, one for each source file, next to the .o files. The counters of several files of
// the same application are added. doc/gcc12.txt tells how to use it.
//
// Each file contains, for each source file of the application:
//   - the size in bytes of the path of its .gcda file, a multiple of 4, then this path;
//   - what the .gcda file must contain: "gcda", 3 words, then blocks made of a word which says what they are, a size in bytes and
//     that many bytes, up to a word equal to 0. A negative size is the one of counters that are all equal to 0.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define MAGIC        0x67636461
#define TAG_SUMMARY  0xA1000000
#define TAG_COUNTERS 0x01A10000

typedef struct {
	char*     name;
	uint32_t* word;  // The content of the .gcda file, but counters are always written, even if they are all 0.
	size_t    count;
	size_t    room;
} gcda_file;

static gcda_file* files      = NULL;
static size_t     file_count = 0;

static void fail(const char* inMessage, const char* inName) {
	fprintf(stderr, "gcda: %s: %s\n", inName, inMessage);
	exit(EXIT_FAILURE);
}

static void* grow(void* inPtr, size_t inSize) {
	void* tempOut = realloc(inPtr, inSize);
	if(tempOut == NULL)
		fail("not enough memory", "error");
	return tempOut;
}

static uint32_t read_word(const uint8_t* inData) {
	return (inData[0] | (inData[1] << 8) | (inData[2] << 16) | ((uint32_t)inData[3] << 24));
}

static void put(gcda_file* ioFile, uint32_t inWord) {
	if(ioFile->count == ioFile->room) {
		ioFile->room = (ioFile->room * 2) + 256;
		ioFile->word = (uint32_t*)grow(ioFile->word, (ioFile->room * sizeof(uint32_t)));
	}
	ioFile->word[ioFile->count++] = inWord;
}

// Reads the counters of a source file, from inData. Returns the number of bytes, or 0 if they are not right.
static size_t read_file(gcda_file* outFile, const uint8_t* inData, size_t inSize) {
	size_t i, j;
	if((inSize < 20) || (read_word(inData) != MAGIC))
		return 0;
	for(i = 0; i < 16; i += 4)
		put(outFile, read_word(&inData[i]));
	while((i + 4) <= inSize) {
		uint32_t tempTag = read_word(&inData[i]);
		put(outFile, tempTag);
		i += 4;
		if(tempTag == 0)
			return i;
		if((i + 4) > inSize)
			return 0;
		uint32_t tempSize = read_word(&inData[i]);
		int      tempZero = (tempSize >> 31);
		if(tempZero)
			tempSize = -tempSize;
		i += 4;
		if(((tempSize & 3) != 0) || (!tempZero && (tempSize > (inSize - i))) || (tempSize > (1 << 28)))
			return 0;
		put(outFile, tempSize);
		for(j = 0; j < tempSize; j += 4)
			put(outFile, (tempZero ? 0 : read_word(&inData[i + j])));
		if(!tempZero)
			i += tempSize;
	}
	return 0;
}

// Adds the counters of the same source file. Returns 0 if they are not from the same application.
static int add_file(gcda_file* ioFile, const gcda_file* inFile) {
	size_t i, j;
	if((ioFile->count != inFile->count) || (memcmp(ioFile->word, inFile->word, 16) != 0))
		return 0;
	for(i = 4; ioFile->word[i] != 0; i += (2 + (ioFile->word[i + 1] / 4))) {
		uint32_t* tempTo   = &ioFile->word[i];
		uint32_t* tempFrom = &inFile->word[i];
		if((tempTo[0] != tempFrom[0]) || (tempTo[1] != tempFrom[1]))
			return 0;
		if(tempTo[0] == TAG_SUMMARY) { // Times the application was run, and the sum of the largest counters of each time.
			tempTo[2] += tempFrom[2];
			tempTo[3] += tempFrom[3];
		} else if(tempTo[0] >= TAG_COUNTERS) {
			for(j = 2; j < (2 + (tempTo[1] / 4)); j += 2) {
				uint64_t tempSum = ((((uint64_t)tempTo[j + 1] << 32) | tempTo[j]) + (((uint64_t)tempFrom[j + 1] << 32) | tempFrom[j]));
				tempTo[j]     = (uint32_t)tempSum;
				tempTo[j + 1] = (uint32_t)(tempSum >> 32);
			}
		} else if(memcmp(&tempTo[2], &tempFrom[2], tempTo[1]) != 0)
			return 0;
	}
	return 1;
}

static void read_all(const char* inName) {
	FILE* tempStream = fopen(inName, "rb");
	if(tempStream == NULL)
		fail("cannot be read", inName);
	uint8_t* tempData = NULL;
	size_t   tempSize = 0, tempRead;
	do {
		tempData  = (uint8_t*)grow(tempData, (tempSize + 65536));
		tempRead  = fread(&tempData[tempSize], 1, 65536, tempStream);
		tempSize += tempRead;
	} while(tempRead != 0);
	fclose(tempStream);

	size_t i = 0, j;
	while(i < tempSize) {
		uint32_t tempLength = ((tempSize - i) >= 4 ? read_word(&tempData[i]) : 0);
		i += 4;
		if((tempLength == 0) || (tempLength > 65536) || (tempLength > (tempSize - i)) || (tempData[i + tempLength - 1] != '\0'))
			fail("not the counters of an application", inName);
		gcda_file tempFile = { (char*)&tempData[i], NULL, 0, 0 };
		i += tempLength;
		tempRead = read_file(&tempFile, &tempData[i], (tempSize - i));
		if(tempRead == 0)
			fail("not the counters of an application, or incomplete", inName);
		i += tempRead;

		for(j = 0; (j < file_count) && (strcmp(files[j].name, tempFile.name) != 0); j++);
		if(j == file_count) {
			files = (gcda_file*)grow(files, ((file_count + 1) * sizeof(gcda_file)));
			tempFile.name = strcpy((char*)grow(NULL, (strlen(tempFile.name) + 1)), tempFile.name);
			files[file_count++] = tempFile;
		} else {
			if(!add_file(&files[j], &tempFile))
				fail("not from the same application as the file before it", inName);
			free(tempFile.word);
		}
	}
	free(tempData);
}

static void write_word(FILE* inStream, uint32_t inWord) {
	fputc((inWord & 0xFF), inStream);
	fputc(((inWord >> 8) & 0xFF), inStream);
	fputc(((inWord >> 16) & 0xFF), inStream);
	fputc((inWord >> 24), inStream);
}

static void write_file(const gcda_file* inFile) {
	FILE* tempStream = fopen(inFile->name, "wb");
	if(tempStream == NULL)
		fail("cannot be written", inFile->name);
	size_t i, j, tempSize;
	for(i = 0; i < 4; i++)
		write_word(tempStream, inFile->word[i]);
	for(; inFile->word[i] != 0; i += (2 + tempSize)) {
		tempSize = (inFile->word[i + 1] / 4);
		for(j = 0; (j < tempSize) && (inFile->word[i + 2 + j] == 0); j++);
		int tempZero = ((inFile->word[i] >= TAG_COUNTERS) && (inFile->word[i] != TAG_SUMMARY) && (j == tempSize));
		write_word(tempStream, inFile->word[i]);
		write_word(tempStream, (tempZero ? -inFile->word[i + 1] : inFile->word[i + 1]));
		for(j = 0; (j < tempSize) && !tempZero; j++)
			write_word(tempStream, inFile->word[i + 2 + j]);
	}
	write_word(tempStream, 0);
	if(fclose(tempStream) != 0)
		fail("cannot be written", inFile->name);
}

int main(int argc, char** argv) {
	int i;
	if(argc < 2) {
		fprintf(stderr, "usage: gcda GCOV00.DAT [GCOV01.DAT...]\n");
		return EXIT_FAILURE;
	}
	for(i = 1; i < argc; i++)
		read_all(argv[i]);
	size_t j;
	for(j = 0; j < file_count; j++)
		write_file(&files[j]);
	printf("gcda: %u files written\n", (unsigned int)file_count);
	return EXIT_SUCCESS;
}
