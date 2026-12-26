#ifndef ___fgl_h__
#define ___fgl_h__

// What the files of the library share: not for applications.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <fgl/fgl_color.h>
#include <fgl/fgl_fixmath.h>
#include <fgl/fgl_texture.h>
#include <fgl/fgl_vertex.h>

extern bool _fgl_texture_enable;
extern bool _fgl_depth_test_enable;
extern bool _fgl_transform_enable;
extern bool _fgl_clip_enable;
extern bool _fgl_cull_face_enable;

extern fgl_texture* _fgl_draw_buffer;
extern uint16_t*    _fgl_depth_buffer;

// The draw buffer goes from 0 to these, excluded. So does the depth.
extern fgl_fix16_t _fgl_clip_width;
extern fgl_fix16_t _fgl_clip_height;
extern fgl_fix16_t _fgl_clip_depth;

// From the coordinates of the application to the draw buffer, once it is up to date.
extern fgl_fix16_t _fgl_matrix_transform[16];
extern void        _fgl_matrix_transform_update();

// Same result as fgl_transform_vertex().
extern void _fgl_transform_vertex(fgl_vertex_t* outVertex, const fgl_vertex_t* inVertex, const fgl_fix16_t* inMatrix);

// Cuts the ends of a line that are out of the draw buffer. Returns false if there is nothing to draw.
extern bool _fgl_clip_line(fgl_vertex_t* ioV);

// Puts the verteces of a triangle in height order. Returns false if there is nothing to draw.
extern bool _fgl_clip_triangle(const fgl_vertex_t** ioV);

// Draw something whose verteces are transformed. Nothing is ever drawn out of the draw buffer.
extern void _fgl_draw_line(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1);
extern void _fgl_draw_triangle(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1, const fgl_vertex_t* inV2);

// White is what is drawn without any texture.
#define _fgl_texture_used() (_fgl_texture_enable && (_fgl_texture != &_fgl_texture_default))
#define _fgl_depth_used()   (_fgl_depth_test_enable && (_fgl_depth_buffer != NULL))

// Both halves of a product. The old compilers go through 64 bits if this is written in C.
#if defined(__mips__) && ((__GNUC__ < 4) || ((__GNUC__ == 4) && (__GNUC_MINOR__ < 4)))
	#define _fgl_mul_parts(outHigh, outLow, inArg0, inArg1) \
		__asm__("mult %2, %3" : "=l"(outLow), "=h"(outHigh) : "r"(inArg0), "r"(inArg1))
#else
	#define _fgl_mul_parts(outHigh, outLow, inArg0, inArg1) \
		do { \
			int64_t tempProduct = ((int64_t)(inArg0) * (inArg1)); \
			(outHigh) = (int32_t)(tempProduct >> 32); \
			(outLow)  = (uint32_t)tempProduct; \
		} while(0)
#endif

static inline int32_t _fgl_mul_high(int32_t inArg0, int32_t inArg1) {
	int32_t  tempHigh;
	uint32_t tempLow;
	_fgl_mul_parts(tempHigh, tempLow, inArg0, inArg1);
	(void)tempLow;
	return tempHigh;
}

// Same results as fgl_fix16_mul(), fgl_fix16_lerp16() and fgl_color_multiply(), without a call.
static inline fgl_fix16_t _fgl_mul(fgl_fix16_t inArg0, fgl_fix16_t inArg1) {
	int32_t  tempHigh;
	uint32_t tempLow;
	_fgl_mul_parts(tempHigh, tempLow, inArg0, inArg1);
	return (fgl_fix16_t)(((uint32_t)tempHigh << 16) + (((tempLow >> 15) + 1) >> 1));
}

static inline fgl_fix16_t _fgl_lerp(fgl_fix16_t inArg0, fgl_fix16_t inArg1, int32_t inFract) {
	return (fgl_fix16_t)((((int64_t)inArg0 * (0x00010000 - inFract)) + ((int64_t)inArg1 * inFract)) >> 16);
}

// The components of the second color come one by one, each plus one.
static inline fgl_color_t _fgl_multiply(uint32_t inColor, uint32_t inRed1, uint32_t inGreen1, uint32_t inBlue1) {
	return ((((inColor >> 11) * inRed1) << 6) & 0xF800) | (((((inColor >> 5) & 0x3F) * inGreen1) >> 1) & 0x07E0) | (((inColor & 0x1F) * inBlue1) >> 5);
}

// The depth and the components of a color as they are interpolated: with 15 or 16 bits after the point. They start from a half,
// to be rounded to the nearest, and not to go below 0 with what the divisions lose. Out of range, the depth is the nearest or
// the farthest one.
static inline int32_t _fgl_depth(fgl_fix16_t inZ) {
	return (((inZ < 0 ? 0 : (inZ > 0xFFFF ? 0xFFFF : inZ)) << 15) + 0x4000);
}

static inline int32_t _fgl_component(uint32_t inComponent) {
	return ((inComponent << 16) + 0x8000);
}

#endif
