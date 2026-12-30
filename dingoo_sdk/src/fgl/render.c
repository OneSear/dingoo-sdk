#include "render.h"

#include <string.h>
#include <dingoo/cache.h>

// Two pixels at once, may be part of any object.
typedef uint32_t __attribute__((may_alias)) _fgl_pair_t;

// What is interpolated has 16 bits after the point (15 for the depth), and comes in this order, without what is not used:
// x, depth, u, v, red, green, blue.
#define _attrib_max 7

// Lines to draw, one below the other. Known by render_mips.S.
typedef struct {
	union {
		struct {
			int32_t left[_attrib_max];      // Where a line starts.
			int32_t right[_attrib_max];     // Where it ends for x. For the others, what is to be added to left for that.
			int32_t step_left[_attrib_max]; // What left changes by from a line to the next.
			int32_t step_right[_attrib_max];
		};
		int32_t sides[4 * _attrib_max];     // The same ones. A pointer to left could not be used to reach the three others.
	};
	fgl_color_t*       row;
	uint32_t           pitch;                   // In bytes.
	uintptr_t          depth;                   // From a pixel to its depth, in bytes.
	int32_t            clip;
	const fgl_color_t* data;
	uint32_t           width;
	fgl_color_t        color;
} _fgl_lines_t;



// Division without dividing, when several numbers have the same divisor: 2^n / divisor + 1, with the n that gives 32 bits,
// minus 2^32. _fgl_inverse_shift() is n - 32. Only 1 has another value.
#define _inverse_max 320
#define _inverse(d, n)     ((int32_t)(uint32_t)((((uint64_t)1 << (n)) / (d)) + 1))
#define _inverse_2(d, n)   _inverse(d, n), _inverse((d) + 1, n)
#define _inverse_4(d, n)   _inverse_2(d, n), _inverse_2((d) + 2, n)
#define _inverse_8(d, n)   _inverse_4(d, n), _inverse_4((d) + 4, n)
#define _inverse_16(d, n)  _inverse_8(d, n), _inverse_8((d) + 8, n)
#define _inverse_32(d, n)  _inverse_16(d, n), _inverse_16((d) + 16, n)
#define _inverse_64(d, n)  _inverse_32(d, n), _inverse_32((d) + 32, n)
#define _inverse_128(d, n) _inverse_64(d, n), _inverse_64((d) + 64, n)
const int32_t _fgl_inverse_small[_inverse_max + 1] = {
	0, 1, _inverse(2, 32), _inverse_2(3, 33), _inverse_4(5, 34), _inverse_8(9, 35), _inverse_16(17, 36), _inverse_32(33, 37),
	_inverse_64(65, 38), _inverse_128(129, 39), _inverse_64(257, 40)
};

static inline uint32_t _fgl_inverse_shift(uint32_t inDiv) {
	return (__builtin_clz((inDiv - 1) | 1) ^ 31);
}

// Up to 65535.
static __attribute__((noinline)) int32_t _fgl_inverse_large(uint32_t inDiv) {
	uint32_t tempNum  = (0x00010000 << _fgl_inverse_shift(inDiv));
	uint32_t tempHigh = (tempNum / inDiv);
	return (int32_t)((tempHigh << 16) + (((tempNum - (tempHigh * inDiv)) << 16) / inDiv) + 1);
}

static inline int32_t _fgl_inverse(uint32_t inDiv) {
	return (inDiv <= _inverse_max ? _fgl_inverse_small[inDiv] : _fgl_inverse_large(inDiv));
}

// Same result as inNum / divisor, whatever inNum is.
static inline int32_t _fgl_divide(int32_t inNum, int32_t inInverse, uint32_t inShift) {
	return (((_fgl_mul_high(inNum, inInverse) + inNum) >> inShift) + ((uint32_t)inNum >> 31));
}



static inline void _fgl_line_fill(fgl_color_t* outPtr, fgl_color_t* inEnd, uint32_t inPair) {
	if((uintptr_t)outPtr & 2)
		*(outPtr++) = inPair;
	int32_t tempLeft = (inEnd - outPtr);
	for(; tempLeft >= 8; tempLeft -= 8, outPtr += 8) {
		((_fgl_pair_t*)outPtr)[0] = inPair;
		((_fgl_pair_t*)outPtr)[1] = inPair;
		((_fgl_pair_t*)outPtr)[2] = inPair;
		((_fgl_pair_t*)outPtr)[3] = inPair;
	}
	for(; tempLeft >= 2; tempLeft -= 2, outPtr += 2)
		((_fgl_pair_t*)outPtr)[0] = inPair;
	if(tempLeft > 0)
		*outPtr = inPair;
}

// The first pixel after inPtr, which is behind what is already drawn, that is not, or else inEnd. The depth is the high half of
// inDepth, and changes by inStep from a pixel to the next.
#ifdef MPU_JZ4740
	extern const uint16_t* _fgl_hidden(const uint16_t* inPtr, const uint16_t* inEnd, uint32_t inDepth, uint32_t inStep);
#else
	static const uint16_t* _fgl_hidden(const uint16_t* inPtr, const uint16_t* inEnd, uint32_t inDepth, uint32_t inStep) {
		do {
			inPtr++;
			inDepth += inStep;
		} while((inPtr != inEnd) && ((inDepth >> 16) > *inPtr));
		return inPtr;
	}
#endif



#define _func_name_sprite render_sprite_cs
#define _func_name_raster _fgl_raster_cs
#define _polygon_color
#include "_render.h"

#define _func_name_raster _fgl_raster_ci
#define _vertex_color
#include "_render.h"

#define _func_name_sprite render_sprite_tn
#define _func_name_raster _fgl_raster_tn
#define _texture
#include "_render.h"

#define _func_name_sprite render_sprite_cs_tn
#define _func_name_raster _fgl_raster_cs_tn
#define _polygon_color
#define _texture
#include "_render.h"

#define _func_name_raster _fgl_raster_ci_tn
#define _vertex_color
#define _texture
#include "_render.h"



#define _func_name_sprite render_sprite_dw_dt_cs
#define _func_name_raster _fgl_raster_dw_dt_cs
#define _depth
#define _polygon_color
#include "_render.h"

#define _func_name_raster _fgl_raster_dw_dt_ci
#define _depth
#define _vertex_color
#include "_render.h"

#define _func_name_sprite render_sprite_dw_dt_tn
#ifdef MPU_JZ4740
	extern void _fgl_raster_dw_dt_tn(_fgl_lines_t* ioLines, int32_t inCount);
#else
	#define _func_name_raster _fgl_raster_dw_dt_tn
#endif
#define _depth
#define _texture
#include "_render.h"

#define _func_name_sprite render_sprite_dw_dt_cs_tn
#define _func_name_raster _fgl_raster_dw_dt_cs_tn
#define _depth
#define _polygon_color
#define _texture
#include "_render.h"

#define _func_name_raster _fgl_raster_dw_dt_ci_tn
#define _depth
#define _vertex_color
#define _texture
#include "_render.h"



typedef void (*_fgl_raster_t)(_fgl_lines_t* ioLines, int32_t inCount);

static const _fgl_raster_t _fgl_raster[2][5] = {
	{ _fgl_raster_cs, _fgl_raster_ci, _fgl_raster_tn, _fgl_raster_cs_tn, _fgl_raster_ci_tn },
	{ _fgl_raster_dw_dt_cs, _fgl_raster_dw_dt_ci, _fgl_raster_dw_dt_tn, _fgl_raster_dw_dt_cs_tn, _fgl_raster_dw_dt_ci_tn }
};

// Goes over the lines from inFrom that are above the image, but not after inTo. Returns where it stops.
static int32_t _fgl_skip(_fgl_lines_t* ioLines, uint32_t inAttribs, int32_t inFrom, int32_t inTo) {
	int32_t  tempCount = ((inTo < 0 ? inTo : 0) - inFrom);
	uint32_t i;
	for(i = 0; i < inAttribs; i++) {
		ioLines->left[i]  += (ioLines->step_left[i] * tempCount);
		ioLines->right[i] += (ioLines->step_right[i] * tempCount);
	}
	return (inFrom + tempCount);
}

// The sides of a triangle, for something that is interpolated: the long one goes from the first vertex to the last one, the
// short one has two parts.
typedef struct {
	int32_t* left;       // In the sides of _fgl_lines_t: _attrib_max further, right, then step_left and step_right.
	int32_t* step;       // What left changes by along the second part of the short side. _attrib_max further, the same for right.
	int32_t  inverse[3]; // Whole triangle, first part, second part.
	uint32_t shift[3];
	bool     flat;       // The short side starts from the second vertex: there is no first part.
	bool     long_left;
} _fgl_sides_t;

static inline void _fgl_side(int32_t* outLeft, int32_t* outRight, int32_t inLong, int32_t inShort, bool inLongLeft) {
	int32_t tempWidth = (inShort - inLong);
	*outLeft  = (inLongLeft ? inLong : inShort);
	*outRight = (inLongLeft ? tempWidth : -tempWidth);
}

static inline void _fgl_sides_set(_fgl_sides_t* ioSides, int32_t inValue0, int32_t inValue1, int32_t tempStep0, int32_t tempStep1, int32_t tempStep2) {
	int32_t* tempLeft = ioSides->left;
	int32_t* tempStep = ioSides->step;
	bool     tempLong = ioSides->long_left;
	ioSides->left = (tempLeft + 1);
	ioSides->step = (tempStep + 1);
	_fgl_side(&tempLeft[0], &tempLeft[_attrib_max], inValue0, (ioSides->flat ? inValue1 : inValue0), tempLong);
	_fgl_side(&tempLeft[_attrib_max * 2], &tempLeft[_attrib_max * 3], tempStep0, tempStep1, tempLong);
	_fgl_side(&tempStep[0], &tempStep[_attrib_max], tempStep0, tempStep2, tempLong);
}

static inline void _fgl_sides(_fgl_sides_t* ioSides, int32_t inValue0, int32_t inValue1, int32_t inValue2) {
	int32_t tempStep0 = _fgl_divide((inValue2 - inValue0), ioSides->inverse[0], ioSides->shift[0]);
	int32_t tempStep1 = _fgl_divide((inValue1 - inValue0), ioSides->inverse[1], ioSides->shift[1]);
	int32_t tempStep2 = _fgl_divide((inValue2 - inValue1), ioSides->inverse[2], ioSides->shift[2]);
	_fgl_sides_set(ioSides, inValue0, inValue1, tempStep0, tempStep1, tempStep2);
}

void _fgl_render_triangle(const fgl_vertex_t* const* inV, uint32_t inDepth, uint32_t inKind) {
	const fgl_vertex_t* tempV0 = inV[0];
	const fgl_vertex_t* tempV1 = inV[1];
	const fgl_vertex_t* tempV2 = inV[2];
	int32_t             tempY0 = (tempV0->y >> 16);
	int32_t             tempY1 = (tempV1->y >> 16);
	int32_t             tempY2 = (tempV2->y >> 16);
	int32_t             tempHeight = (_fgl_clip_height >> 16);
	if((tempY0 == tempY2) || (tempY2 <= 0) || (tempY0 >= tempHeight))
		return;

	_fgl_lines_t tempLines;
	int32_t      tempStep[2 * _attrib_max];
	_fgl_sides_t tempSides;
	tempSides.left       = tempLines.sides;
	tempSides.step       = tempStep;
	tempSides.inverse[0] = _fgl_inverse(tempY2 - tempY0);
	tempSides.inverse[1] = _fgl_inverse(tempY1 - tempY0);
	tempSides.inverse[2] = _fgl_inverse(tempY2 - tempY1);
	tempSides.shift[0]   = _fgl_inverse_shift(tempY2 - tempY0);
	tempSides.shift[1]   = _fgl_inverse_shift(tempY1 - tempY0);
	tempSides.shift[2]   = _fgl_inverse_shift(tempY2 - tempY1);
	tempSides.flat       = (tempY0 == tempY1);

	int32_t tempX0    = tempV0->x;
	int32_t tempX1    = tempV1->x;
	int32_t tempX2    = tempV2->x;
	int32_t tempStep0 = _fgl_divide((tempX2 - tempX0), tempSides.inverse[0], tempSides.shift[0]);
	int32_t tempStep1 = _fgl_divide((tempX1 - tempX0), tempSides.inverse[1], tempSides.shift[1]);
	int32_t tempStep2 = _fgl_divide((tempX2 - tempX1), tempSides.inverse[2], tempSides.shift[2]);
	tempSides.long_left = (tempSides.flat ? (tempX1 > tempX0) : (tempStep1 > tempStep0));
	_fgl_sides_set(&tempSides, tempX0, tempX1, tempStep0, tempStep1, tempStep2);
	tempLines.right[0]      += tempLines.left[0];
	tempLines.step_right[0] += tempLines.step_left[0];
	tempStep[_attrib_max]   += tempStep[0];
	if(inDepth)
		_fgl_sides(&tempSides, _fgl_depth(tempV0->z), _fgl_depth(tempV1->z), _fgl_depth(tempV2->z));
	if(inKind >= FGL_RENDER_TEXTURE) {
		_fgl_sides(&tempSides, (tempV0->u << 16), (tempV1->u << 16), (tempV2->u << 16));
		_fgl_sides(&tempSides, (tempV0->v << 16), (tempV1->v << 16), (tempV2->v << 16));
	}
	if((inKind == FGL_RENDER_COLOR_INTERPOLATE) || (inKind == FGL_RENDER_TEXTURE_INTERPOLATE)) {
		#define _component(get) _fgl_component(get(tempV0->c)), _fgl_component(get(tempV1->c)), _fgl_component(get(tempV2->c))
		_fgl_sides(&tempSides, _component(fgl_color_red));
		_fgl_sides(&tempSides, _component(fgl_color_green));
		_fgl_sides(&tempSides, _component(fgl_color_blue));
		#undef _component
	}

	const fgl_texture* tempBuffer = _fgl_draw_buffer;
	tempLines.pitch = (tempBuffer->width * sizeof(fgl_color_t));
	tempLines.row   = tempBuffer->data;
	if(tempY0 > 0)
		tempLines.row += (tempY0 * tempBuffer->width);
	tempLines.depth = ((uintptr_t)_fgl_depth_buffer - (uintptr_t)tempBuffer->data);
	tempLines.clip  = (_fgl_clip_width >> 16);
	tempLines.data  = _fgl_texture->data;
	tempLines.width = _fgl_texture->width;
	tempLines.color = tempV0->c;

	_fgl_raster_t tempRaster = _fgl_raster[inDepth][inKind];
	uint32_t      tempCount  = (tempSides.left - tempLines.sides);
	uint32_t      i;
	if(tempY1 > tempY0) {
		int32_t tempBelow = (tempY1 < tempHeight ? tempY1 : tempHeight);
		if(tempY0 < 0)
			tempY0 = _fgl_skip(&tempLines, tempCount, tempY0, tempY1);
		if(tempBelow > tempY0)
			tempRaster(&tempLines, (tempBelow - tempY0));
	}
	if((tempY2 > tempY1) && (tempY1 < tempHeight)) {
		for(i = 0; i < tempCount; i++) {
			tempLines.step_left[i]  = tempStep[i];
			tempLines.step_right[i] = tempStep[_attrib_max + i];
		}
		if(tempY1 < 0)
			tempY1 = _fgl_skip(&tempLines, tempCount, tempY1, tempY2);
		if(tempY2 > tempHeight)
			tempY2 = tempHeight;
		if(tempY2 > tempY1)
			tempRaster(&tempLines, (tempY2 - tempY1));
	}
}
