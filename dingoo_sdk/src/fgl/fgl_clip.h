#ifndef __fgl_clip_h__
#define __fgl_clip_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>
#include <stdbool.h>

#include <fgl/fgl_vertex.h>

// These work on transformed verteces, and return how many are to be drawn: 0 if nothing can be seen.
extern int  fgl_clip_point(const fgl_vertex_t* inV, fgl_vertex_t* outV);
extern int  fgl_clip_line(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1, fgl_vertex_t* outV);
extern int  fgl_clip_triangle(const fgl_vertex_t* inV, fgl_vertex_t* outV); // Only puts the verteces in height order.
extern int  fgl_clip_sprite(const fgl_vertex_t* inV, fgl_vertex_t* outV);

extern void fgl_clip_line_x(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1, fgl_vertex_t* outV);
extern void fgl_clip_line_y(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1, fgl_vertex_t* outV);
extern void fgl_clip_line_z(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1, fgl_vertex_t* outV);

#ifdef __cplusplus
}
#endif

#endif
