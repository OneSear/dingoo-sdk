#include <fgl/fgl_buffer.h>

#include <dingoo/cache.h>
#include "_fgl.h"

fgl_texture* _fgl_draw_buffer = NULL;
uint16_t*    _fgl_depth_buffer = NULL;
fgl_color_t  _fgl_clear_color = 0x0000;
uint16_t     _fgl_clear_depth = 0xFFFF;



void fgl_draw_buffer_set(fgl_texture* inBuffer) {
	_fgl_draw_buffer = inBuffer;
	_fgl_clip_width  = (inBuffer != NULL ? (inBuffer->width << 16) : 0);
	_fgl_clip_height = (inBuffer != NULL ? (inBuffer->height << 16) : 0);
}

fgl_texture* fgl_draw_buffer_get() {
	return _fgl_draw_buffer;
}



void fgl_depth_buffer_set(uint16_t* inBuffer) {
	_fgl_depth_buffer = inBuffer;
}

uint16_t* fgl_depth_buffer_get() {
	return _fgl_depth_buffer;
}



void fgl_clear_color(fgl_color_t inColor) {
	_fgl_clear_color = inColor;
}

void fgl_clear_depth(uint16_t inDepth) {
	_fgl_clear_depth = inDepth;
}

typedef uint32_t __attribute__((may_alias)) _fgl_word_t;

static void _fgl_fill(uint16_t* outDest, uint16_t inValue, uint32_t inCount) {
	uint32_t tempValue = (((uint32_t)inValue << 16) | inValue);
	if(inCount && ((uintptr_t)outDest & 2)) {
		*(outDest++) = inValue;
		inCount--;
	}
	_fgl_word_t* tempDest  = (_fgl_word_t*)outDest;
	int32_t      tempCount = (inCount >> 1);
	if(tempCount >= (DCACHE_PREPARE_MIN >> 2)) {
		for(; (uintptr_t)tempDest & (DCACHE_LINE_SIZE - 1); tempCount--)
			*(tempDest++) = tempValue;
		for(; tempCount >= 8; tempCount -= 8, tempDest += 8) {
			__dcache_line_prepare(tempDest);
			tempDest[0] = tempValue;
			tempDest[1] = tempValue;
			tempDest[2] = tempValue;
			tempDest[3] = tempValue;
			tempDest[4] = tempValue;
			tempDest[5] = tempValue;
			tempDest[6] = tempValue;
			tempDest[7] = tempValue;
		}
	}
	for(; tempCount > 0; tempCount--)
		*(tempDest++) = tempValue;
	if(inCount & 1)
		*(uint16_t*)tempDest = inValue;
}

void fgl_clear(uint8_t inMask) {
	if(_fgl_draw_buffer == NULL)
		return;

	uint32_t tempCount = (_fgl_draw_buffer->width * _fgl_draw_buffer->height);
	if(inMask & FGL_COLOR_BUFFER_BIT)
		_fgl_fill(_fgl_draw_buffer->data, _fgl_clear_color, tempCount);
	if((inMask & FGL_DEPTH_BUFFER_BIT) && (_fgl_depth_buffer != NULL))
		_fgl_fill(_fgl_depth_buffer, _fgl_clear_depth, tempCount);
}
