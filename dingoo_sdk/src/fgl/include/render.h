#ifndef __render_h__
#define __render_h__

#include "_fgl.h"

// What is out of the draw buffer is not drawn. The verteces have to be in height order.

// cs - Color Solid: the one of the first vertex for a triangle, the current one for a sprite
// ci - Color Interpolate
// tn - Texture Nearest
// dw - Depth Write
// dt - Depth Test

typedef void (*_fgl_render_sprite_t)(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1);

// What a triangle is filled with. The ones from FGL_RENDER_TEXTURE need a texture.
enum {
	FGL_RENDER_COLOR_SOLID,
	FGL_RENDER_COLOR_INTERPOLATE,
	FGL_RENDER_TEXTURE,
	FGL_RENDER_TEXTURE_SOLID,
	FGL_RENDER_TEXTURE_INTERPOLATE
};

extern void _fgl_render_triangle(const fgl_vertex_t* const* inV, uint32_t inDepth, uint32_t inKind);

extern void render_sprite_cs(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1);
extern void render_sprite_tn(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1);
extern void render_sprite_cs_tn(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1);

extern void render_sprite_dw_dt_cs(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1);
extern void render_sprite_dw_dt_tn(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1);
extern void render_sprite_dw_dt_cs_tn(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1);

#endif
