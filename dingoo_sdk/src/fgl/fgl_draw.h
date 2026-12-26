#ifndef __fgl_draw_h__
#define __fgl_draw_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

#include  <fgl/fgl_vertex.h>

#define FGL_POINTS         1
#define FGL_LINES          2
#define FGL_LINE_STRIP     3
#define FGL_LINE_LOOP      4
#define FGL_TRIANGLES      5
#define FGL_TRIANGLE_STRIP 6
#define FGL_TRIANGLE_FAN   7
#define FGL_SPRITES        8

// Triangles have the color of their verteces, sprites the current one (see fgl_color_set()), points and lines both multiplied.
// Triangles and sprites with a texture multiply it by this color. What is before the origin or past the end of the texture
// must not be used.
extern void fgl_draw_array(uint8_t inType, const fgl_vertex_t* inVerts, uintptr_t inVertCount);

#ifdef __cplusplus
}
#endif

#endif
