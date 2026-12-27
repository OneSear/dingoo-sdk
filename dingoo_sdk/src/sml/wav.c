#include <sml/wav.h>

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include <sml/adpcm.h>
#include <sml/fixmath.h>
#include <sml/graphics.h>
#include <sml/control.h>



typedef struct {
	char     wrcChunkID[4];
	uint32_t wrcChunkSize;
	char     wrcFormat[4];
} wavRiffChunk;

typedef struct {
	char     wfcSubchunk1ID[4];
	uint32_t wfcSubchunk1Size;
	uint16_t wfcAudioFormat;
	uint16_t wfcNumChannels;
	uint32_t wfcSampleRate;
	uint32_t wfcByteRate;
	uint16_t wfcBlockAlign;
	uint16_t wfcBitsPerSample;
} wavFmtChunk;

typedef struct {
	char   wdcSubchunk2ID[4];
	uint32_t wdcSubchunk2Size;
} wavDataChunk;



void wav_error(const char* inError, const uint32_t inNumber) {
	// TODO - Report error somehow.
}

sound_t* _wav_load(FILE* tempFile) {
	if(tempFile == NULL) {
		wav_error("Unable to open file.", 2);
		return NULL;
	}

	fseek(tempFile, 0, SEEK_END);
	uint32_t tempLen = ftell(tempFile);
	fseek(tempFile, 0, SEEK_SET);

	sound_t* tempOut = NULL;

	wavRiffChunk tempRiffChunk;
	if((fread(&tempRiffChunk, sizeof(tempRiffChunk), 1, tempFile) != 1) || (strncmp(tempRiffChunk.wrcChunkID, "RIFF", 4) != 0)) {
		wav_error("Not RIFF file.", 3);
		goto wav_load_end;
	}
	if(strncmp(tempRiffChunk.wrcFormat, "WAVE", 4) != 0) {
		wav_error("Not wave file.", 4);
		goto wav_load_end;
	}

	// The format comes before the data. There may be other chunks around them, which are skipped.
	wavFmtChunk  tempFmtChunk;
	wavDataChunk tempDataChunk;
	bool         tempFmtFound = false;
	uint32_t     tempFact     = 0xFFFFFFFF;
	uint32_t     tempLeft;
	while(true) {
		if(fread(&tempDataChunk, sizeof(tempDataChunk), 1, tempFile) != 1) {
			wav_error("No data chunk detected.", 8);
			goto wav_load_end;
		}
		tempLeft = (tempLen - ftell(tempFile));
		if(strncmp(tempDataChunk.wdcSubchunk2ID, "data", 4) == 0)
			break;
		if(tempDataChunk.wdcSubchunk2Size >= tempLeft) {
			wav_error("No data chunk detected.", 8);
			goto wav_load_end;
		}

		uint32_t tempSkip = (tempDataChunk.wdcSubchunk2Size + (tempDataChunk.wdcSubchunk2Size & 1)); // Chunks have an even size.
		if((strncmp(tempDataChunk.wdcSubchunk2ID, "fmt ", 4) == 0) && (tempSkip >= 16)) {
			fread(&tempFmtChunk.wfcAudioFormat, 16, 1, tempFile);
			tempFmtFound = true;
			tempSkip    -= 16;
		} else if((strncmp(tempDataChunk.wdcSubchunk2ID, "fact", 4) == 0) && (tempSkip >= 4)) {
			fread(&tempFact, 4, 1, tempFile);
			tempSkip -= 4;
		}
		if(tempSkip != 0)
			fseek(tempFile, tempSkip, SEEK_CUR);
	}

	if(!tempFmtFound) {
		wav_error("No fmt chunk detected.", 6);
		goto wav_load_end;
	}

	if(tempDataChunk.wdcSubchunk2Size > tempLeft)
		tempDataChunk.wdcSubchunk2Size = tempLeft; // Truncated file: keep what there is.

	// An IMA ADPCM sound stays as it is: sound_play() decodes it. The fact chunk tells where it ends in the last block.
	if((tempFmtChunk.wfcAudioFormat == 0x11) && (tempFmtChunk.wfcBitsPerSample == 4)) {
		uint32_t tempCount = adpcm_sample_count(tempDataChunk.wdcSubchunk2Size, tempFmtChunk.wfcBlockAlign, tempFmtChunk.wfcNumChannels);
		if(tempCount == 0) {
			wav_error("Invalid IMA ADPCM format.", 12);
			goto wav_load_end;
		}

		tempOut = (sound_t*)malloc(sizeof(sound_t) + tempDataChunk.wdcSubchunk2Size);
		if(tempOut == NULL) {
			wav_error("Unable to allocate wav buffer.", 11);
			goto wav_load_end;
		}
		tempOut->sample_data  = (int16_t*)((uintptr_t)tempOut + sizeof(sound_t));
		tempOut->sample_count = ((tempFact != 0) && (tempFact < tempCount) ? tempFact : tempCount);
		tempOut->sample_rate  = tempFmtChunk.wfcSampleRate;
		tempOut->sample_bits  = 4;
		tempOut->channels     = tempFmtChunk.wfcNumChannels;
		tempOut->block_size   = tempFmtChunk.wfcBlockAlign;
		fread(tempOut->sample_data, 1, tempDataChunk.wdcSubchunk2Size, tempFile);
		goto wav_load_end;
	}

	if(tempFmtChunk.wfcAudioFormat != 1) {
		wav_error("Incompatible audio format.", 7);
		goto wav_load_end;
	}
	if((tempFmtChunk.wfcBitsPerSample == 0) || (tempFmtChunk.wfcBitsPerSample > 32) || (tempFmtChunk.wfcBitsPerSample & 7)) {
		wav_error("Incompatible number of bits.", 9);
		goto wav_load_end;
	}
	if((tempFmtChunk.wfcBlockAlign == 0) || (tempFmtChunk.wfcBlockAlign < ((tempFmtChunk.wfcBitsPerSample * tempFmtChunk.wfcNumChannels) >> 3))) {
		wav_error("Invalid block align value in format chunk.", 10);
		goto wav_load_end;
	}

	uint32_t tempSampleCount = (tempDataChunk.wdcSubchunk2Size / tempFmtChunk.wfcBlockAlign);
	uint32_t tempSampleSize = ((tempFmtChunk.wfcBitsPerSample * tempFmtChunk.wfcNumChannels) >> 3);
	uint32_t tempSampleSkip = tempFmtChunk.wfcBlockAlign - tempSampleSize;

	tempOut = (sound_t*)malloc(sizeof(sound_t) + (tempSampleCount * tempSampleSize));
	if(tempOut == NULL) {
		wav_error("Unable to allocate wav buffer.", 11);
		goto wav_load_end;
	}
	tempOut->sample_data  = (int16_t*)((uintptr_t)tempOut + sizeof(sound_t));
	tempOut->sample_count = tempSampleCount;
	tempOut->sample_rate  = tempFmtChunk.wfcSampleRate;
	tempOut->sample_bits  = tempFmtChunk.wfcBitsPerSample;
	tempOut->channels     = tempFmtChunk.wfcNumChannels;
	tempOut->block_size   = 0;

	uint32_t i;
	uint8_t* tempSamplePtr;
	if(tempSampleSkip > 0) {
		tempSamplePtr = (uint8_t*)tempOut->sample_data;
		for(i = 0; i < tempSampleCount; i++, tempSamplePtr += tempSampleSize) {
			fread(tempSamplePtr, tempSampleSize, 1, tempFile);
			fseek(tempFile, tempSampleSkip, SEEK_CUR);
		}
	} else {
		fread(tempOut->sample_data, tempSampleSize, tempSampleCount, tempFile);
	}

	// The sounds have 8 or 16 bits: only the high 16 bits of the larger values are kept.
	if(tempOut->sample_bits > 16) {
		uint32_t tempBytes = (tempOut->sample_bits >> 3);
		int16_t* tempDest  = tempOut->sample_data;
		tempSamplePtr = ((uint8_t*)tempOut->sample_data + tempBytes - 2);
		for(i = (tempSampleCount * tempOut->channels); i != 0; i--, tempSamplePtr += tempBytes)
			*(tempDest++) = (tempSamplePtr[0] | (tempSamplePtr[1] << 8));
		tempOut->sample_bits = 16;
	}

wav_load_end:
	fclose(tempFile);
	return tempOut;
}

sound_t* wav_load(char* inFile) {
	if(inFile == NULL)
		return NULL;

	FILE* tempFile = fopen(inFile, "rb");
	return _wav_load(tempFile);
}

sound_t* wav_load_from_buffer(uint8_t* buffer, size_t size) {
	if(buffer == NULL)
		return NULL;

	FILE* tempFile = fmemopen(buffer, size, "rb");
	return _wav_load(tempFile);
}

void wav_delete(sound_t* inBuffer) {
	free(inBuffer);
}
