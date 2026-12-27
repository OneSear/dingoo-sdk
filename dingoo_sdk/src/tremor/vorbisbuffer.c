/*
Extension of tremor, supports ogg files from buffer.
Thanks to http://www.devmaster.net/articles/openal-ogg-file/
*/

#include <stdlib.h>
#include "ivorbisbuffer.h"

typedef struct
{
	const char*	dataPtr;	// Pointer to the data in memory
	size_t		dataSize;	// Size of the data
	size_t		dataRead;	// How much data we have read so far
} SOggFile;

// Like fread(), from memory
static size_t VorbisRead(void *ptr, size_t byteSize, size_t sizeToRead, void *datasource)
{
	SOggFile* vorbisData = (SOggFile*)datasource;
	size_t size = byteSize * sizeToRead;
	size_t spaceToEOF = vorbisData->dataSize - vorbisData->dataRead;

	if (size > spaceToEOF)
		size = spaceToEOF;
	memcpy(ptr, vorbisData->dataPtr + vorbisData->dataRead, size);
	vorbisData->dataRead += size;
	return size;
}

// Like fseek(). A place outside of the data becomes its start or its end
static int VorbisSeek(void *datasource, ogg_int64_t offset, int whence)
{
	SOggFile* vorbisData = (SOggFile*)datasource;

	if (whence == SEEK_CUR)
		offset += vorbisData->dataRead;
	else if (whence == SEEK_END)
		offset += vorbisData->dataSize;
	if (offset < 0)
		offset = 0;
	if (offset > vorbisData->dataSize)
		offset = vorbisData->dataSize;
	vorbisData->dataRead = (size_t)offset;
	return 0;
}

// Called by ov_clear(). The data itself belongs to the program
static int VorbisClose(void *datasource)
{
	free(datasource);
	return 0;
}

static long VorbisTell(void *datasource)
{
	return ((SOggFile*)datasource)->dataRead;
}

int ov_open_buffer(OggVorbis_File *vf, char* buffer, int length)
{
	ov_callbacks callbacks = { VorbisRead, VorbisSeek, VorbisClose, VorbisTell };
	// Each file has its own place in its data: several of them can be open
	SOggFile* vorbisData = malloc(sizeof(SOggFile));
	int result;

	if (vorbisData == NULL)
		return OV_EFAULT;
	vorbisData->dataPtr = buffer;
	vorbisData->dataSize = length;
	vorbisData->dataRead = 0;

	result = ov_open_callbacks(vorbisData, vf, NULL, 0, callbacks);
	if (result != 0)
		free(vorbisData); // VorbisClose() is not called when the opening fails
	return result;
}
