#include "_fgl.h"

#include <stdlib.h>

// What is interpolated along a line, with 16 bits after the point (15 for the depth).
typedef struct {
	int32_t value, step;
} _fgl_line_attrib_t;

static void _fgl_line_attrib(_fgl_line_attrib_t* outAttrib, int32_t inValue0, int32_t inValue1, int32_t inCount) {
	outAttrib->value = inValue0;
	outAttrib->step  = (inCount ? ((inValue1 - inValue0) / inCount) : 0);
}

// The color is the one of the verteces, times the current one, times the one of the texture. Both ends are drawn.
void _fgl_draw_line(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1) {
	fgl_vertex_t tempV[2] = { *inV0, *inV1 };
	if(!_fgl_clip_line(tempV))
		return;

	// There is one pixel per column, or per row if the line crosses more rows than columns.
	int32_t tempColumns = ((tempV[1].x >> 16) - (tempV[0].x >> 16));
	int32_t tempRows    = ((tempV[1].y >> 16) - (tempV[0].y >> 16));
	bool    tempUpright = (abs(tempRows) > abs(tempColumns));
	int32_t tempCount   = (tempUpright ? tempRows : tempColumns);

	// Always from left to right or from top to bottom: the same pixels are drawn if the ends are swapped.
	const fgl_vertex_t* tempV0 = &tempV[0];
	const fgl_vertex_t* tempV1 = &tempV[1];
	if(tempCount < 0) {
		tempCount = -tempCount;
		tempV0    = &tempV[1];
		tempV1    = &tempV[0];
	}

	uint32_t tempWidth  = _fgl_draw_buffer->width;
	uint32_t tempAlong  = (tempUpright ? tempWidth : 1);
	uint32_t tempAcross = (tempUpright ? 1 : tempWidth);
	uint32_t tempFirst  = (tempUpright ? ((tempV0->y >> 16) * tempWidth) : (uint32_t)(tempV0->x >> 16));

	// What is left by this division is added little by little, for the line to end where it should.
	int32_t tempPos   = (tempUpright ? tempV0->x : tempV0->y);
	int32_t tempStep  = ((tempUpright ? tempV1->x : tempV1->y) - tempPos);
	int32_t tempRest  = 0;
	int32_t tempError = 0;
	if(tempCount) {
		tempRest = (tempStep % tempCount);
		tempStep = (tempStep / tempCount);
		if(tempRest < 0) {
			tempRest += tempCount;
			tempStep--;
		}
	}

	fgl_color_t tempColor0 = fgl_color_multiply(tempV0->c, _fgl_color);
	fgl_color_t tempColor1 = fgl_color_multiply(tempV1->c, _fgl_color);
	_fgl_line_attrib_t tempZ, tempTexU, tempTexV, tempRed, tempGreen, tempBlue;
	_fgl_line_attrib(&tempZ, _fgl_depth(tempV0->z), _fgl_depth(tempV1->z), tempCount);
	_fgl_line_attrib(&tempTexU, (tempV0->u << 16), (tempV1->u << 16), tempCount);
	_fgl_line_attrib(&tempTexV, (tempV0->v << 16), (tempV1->v << 16), tempCount);
	_fgl_line_attrib(&tempRed, _fgl_component(fgl_color_red(tempColor0)), _fgl_component(fgl_color_red(tempColor1)), tempCount);
	_fgl_line_attrib(&tempGreen, _fgl_component(fgl_color_green(tempColor0)), _fgl_component(fgl_color_green(tempColor1)), tempCount);
	_fgl_line_attrib(&tempBlue, _fgl_component(fgl_color_blue(tempColor0)), _fgl_component(fgl_color_blue(tempColor1)), tempCount);

	bool    tempDepthUsed   = _fgl_depth_used();
	bool    tempTextureUsed = _fgl_texture_used();
	int32_t i;
	for(i = 0; i <= tempCount; i++) {
		uint32_t tempPixel = (tempFirst + ((tempPos >> 16) * tempAcross));
		if(!tempDepthUsed || ((tempZ.value >> 15) <= _fgl_depth_buffer[tempPixel])) {
			fgl_color_t tempColor = fgl_color_rgb((tempRed.value >> 16), (tempGreen.value >> 16), (tempBlue.value >> 16));
			if(tempTextureUsed) {
				// The end of the line may be at the end of the texture.
				int32_t tempU = (tempTexU.value >> 16);
				int32_t tempT = (tempTexV.value >> 16);
				if(tempU >= _fgl_texture->width)
					tempU = (_fgl_texture->width - 1);
				if(tempT >= _fgl_texture->height)
					tempT = (_fgl_texture->height - 1);
				tempColor = fgl_color_multiply(fgl_texture_texel(_fgl_texture, tempU, tempT), tempColor);
			}
			_fgl_draw_buffer->data[tempPixel] = tempColor;
			if(tempDepthUsed)
				_fgl_depth_buffer[tempPixel] = (tempZ.value >> 15);
		}

		tempFirst += tempAlong;
		tempPos   += tempStep;
		tempError += tempRest;
		if(tempError >= tempCount) {
			tempError -= tempCount;
			tempPos++;
		}
		tempZ.value     += tempZ.step;
		tempTexU.value  += tempTexU.step;
		tempTexV.value  += tempTexV.step;
		tempRed.value   += tempRed.step;
		tempGreen.value += tempGreen.step;
		tempBlue.value  += tempBlue.step;
	}
}
