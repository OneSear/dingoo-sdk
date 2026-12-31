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

// Finds the format, then the samples: there may be other chunks around them, which are skipped. The file is left at the first
// sample.
static bool _wav_header_read(FILE* inFile, wavFmtChunk* outFmt, uint32_t* outFact, uint32_t* outSize) {
	fseek(inFile, 0, SEEK_END);
	uint32_t tempLen = ftell(inFile);
	fseek(inFile, 0, SEEK_SET);

	wavRiffChunk tempRiffChunk;
	if((fread(&tempRiffChunk, sizeof(tempRiffChunk), 1, inFile) != 1) || (strncmp(tempRiffChunk.wrcChunkID, "RIFF", 4) != 0)) {
		wav_error("Not RIFF file.", 3);
		return false;
	}
	if(strncmp(tempRiffChunk.wrcFormat, "WAVE", 4) != 0) {
		wav_error("Not wave file.", 4);
		return false;
	}

	bool         tempFmtFound = false;
	wavDataChunk tempChunk;
	while(fread(&tempChunk, sizeof(tempChunk), 1, inFile) == 1) {
		uint32_t tempLeft = (tempLen - ftell(inFile));
		if(strncmp(tempChunk.wdcSubchunk2ID, "data", 4) == 0) {
			if(!tempFmtFound) {
				wav_error("No fmt chunk detected.", 6);
				return false;
			}
			*outSize = (tempChunk.wdcSubchunk2Size > tempLeft ? tempLeft : tempChunk.wdcSubchunk2Size); // Truncated file: keep what there is.
			return true;
		}
		if(tempChunk.wdcSubchunk2Size >= tempLeft)
			break;

		uint32_t tempSkip = (tempChunk.wdcSubchunk2Size + (tempChunk.wdcSubchunk2Size & 1)); // Chunks have an even size.
		if((strncmp(tempChunk.wdcSubchunk2ID, "fmt ", 4) == 0) && (tempSkip >= 16)) {
			tempFmtFound = (fread(&outFmt->wfcAudioFormat, 16, 1, inFile) == 1);
			tempSkip    -= 16;
		} else if((strncmp(tempChunk.wdcSubchunk2ID, "fact", 4) == 0) && (tempSkip >= 4)) {
			if(fread(outFact, 4, 1, inFile) != 1)
				break;
			tempSkip -= 4;
		}
		if(tempSkip != 0)
			fseek(inFile, tempSkip, SEEK_CUR);
	}

	wav_error("No data chunk detected.", 8);
	return false;
}

// Makes a sound, with room for its samples right after it.
static sound_t* _wav_sound_create(const wavFmtChunk* inFmt, uint32_t inCount, uint32_t inSize) {
	sound_t* tempOut = (sound_t*)malloc(sizeof(sound_t) + inSize);
	if(tempOut == NULL) {
		wav_error("Unable to allocate wav buffer.", 11);
		return NULL;
	}
	tempOut->sample_data  = (int16_t*)((uintptr_t)tempOut + sizeof(sound_t));
	tempOut->sample_count = inCount;
	tempOut->sample_rate  = inFmt->wfcSampleRate;
	tempOut->sample_bits  = inFmt->wfcBitsPerSample;
	tempOut->channels     = inFmt->wfcNumChannels;
	tempOut->block_size   = 0;
	return tempOut;
}

// The card was removed: the samples that are missing would be heard as noise.
static sound_t* _wav_read_failed(sound_t* inSound) {
	wav_error("Unable to read the samples.", 13);
	free(inSound);
	return NULL;
}

// An IMA ADPCM sound stays as it is: sound_play() decodes it. The fact chunk tells where it ends in the last block.
static sound_t* _wav_adpcm_read(FILE* inFile, const wavFmtChunk* inFmt, uint32_t inFact, uint32_t inSize) {
	uint32_t tempCount = adpcm_sample_count(inSize, inFmt->wfcBlockAlign, inFmt->wfcNumChannels);
	if(tempCount == 0) {
		wav_error("Invalid IMA ADPCM format.", 12);
		return NULL;
	}

	sound_t* tempOut = _wav_sound_create(inFmt, ((inFact != 0) && (inFact < tempCount) ? inFact : tempCount), inSize);
	if(tempOut == NULL)
		return NULL;
	tempOut->block_size = inFmt->wfcBlockAlign;
	if(fread(tempOut->sample_data, 1, inSize, inFile) != inSize)
		return _wav_read_failed(tempOut);
	return tempOut;
}

// The samples of the file may be larger than they need to be: what comes after each of them is skipped.
static sound_t* _wav_pcm_read(FILE* inFile, const wavFmtChunk* inFmt, uint32_t inSize) {
	uint32_t tempSampleSize = ((inFmt->wfcBitsPerSample * inFmt->wfcNumChannels) >> 3);
	if((inFmt->wfcBitsPerSample == 0) || (inFmt->wfcBitsPerSample > 32) || (inFmt->wfcBitsPerSample & 7)) {
		wav_error("Incompatible number of bits.", 9);
		return NULL;
	}
	if((inFmt->wfcBlockAlign == 0) || (inFmt->wfcBlockAlign < tempSampleSize)) {
		wav_error("Invalid block align value in format chunk.", 10);
		return NULL;
	}

	uint32_t tempSampleCount = (inSize / inFmt->wfcBlockAlign);
	uint32_t tempSampleSkip  = (inFmt->wfcBlockAlign - tempSampleSize);
	sound_t* tempOut         = _wav_sound_create(inFmt, tempSampleCount, (tempSampleCount * tempSampleSize));
	if(tempOut == NULL)
		return NULL;

	uint32_t i;
	uint8_t* tempSamplePtr = (uint8_t*)tempOut->sample_data;
	if(tempSampleSkip == 0) {
		if(fread(tempSamplePtr, tempSampleSize, tempSampleCount, inFile) != tempSampleCount)
			return _wav_read_failed(tempOut);
	} else {
		for(i = 0; i < tempSampleCount; i++, tempSamplePtr += tempSampleSize) {
			if(fread(tempSamplePtr, tempSampleSize, 1, inFile) != 1)
				return _wav_read_failed(tempOut);
			fseek(inFile, tempSampleSkip, SEEK_CUR);
		}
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
	return tempOut;
}

static sound_t* _wav_load(FILE* inFile) {
	if(inFile == NULL) {
		wav_error("Unable to open file.", 2);
		return NULL;
	}

	wavFmtChunk tempFmt;
	uint32_t    tempSize, tempFact = 0;
	sound_t*    tempOut  = NULL;
	if(_wav_header_read(inFile, &tempFmt, &tempFact, &tempSize)) {
		if((tempFmt.wfcAudioFormat == 0x11) && (tempFmt.wfcBitsPerSample == 4))
			tempOut = _wav_adpcm_read(inFile, &tempFmt, tempFact, tempSize);
		else if(tempFmt.wfcAudioFormat == 1)
			tempOut = _wav_pcm_read(inFile, &tempFmt, tempSize);
		else
			wav_error("Incompatible audio format.", 7);
	}

	fclose(inFile);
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
