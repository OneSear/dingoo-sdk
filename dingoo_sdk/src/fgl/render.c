#include "render.h"

// Two pixels at once, may be part of any object.
typedef uint32_t __attribute__((may_alias)) _fgl_pair_t;

// What is interpolated, with 16 bits after the point (15 for z): at a vertex, or what it changes by from a line to the next.
typedef struct {
	int32_t x, z, u, v, r, g, b;
} _fgl_attrib_t;

typedef struct {
	_fgl_attrib_t      side[2]; // Left, then right.
	const fgl_color_t* data;
	uint32_t           width;
	uintptr_t          depth;   // From a pixel to its depth, in bytes.
	int32_t            clip;
	fgl_color_t        color;
} _fgl_line_t;

#define _func_name        render_triangle_cs
#define _func_name_sprite render_sprite_cs
#define _func_name_raster raster_cs
#define _polygon_color
#include "_render.h"

#define _func_name        render_triangle_ci
#define _func_name_raster raster_ci
#define _vertex_color
#include "_render.h"

#define _func_name        render_triangle_tn
#define _func_name_sprite render_sprite_tn
#define _func_name_raster raster_tn
#define _texture
#include "_render.h"

#define _func_name        render_triangle_cs_tn
#define _func_name_sprite render_sprite_cs_tn
#define _func_name_raster raster_cs_tn
#define _polygon_color
#define _texture
#include "_render.h"

#define _func_name        render_triangle_ci_tn
#define _func_name_raster raster_ci_tn
#define _vertex_color
#define _texture
#include "_render.h"



#define _func_name        render_triangle_dw_dt_cs
#define _func_name_sprite render_sprite_dw_dt_cs
#define _func_name_raster raster_dw_dt_cs
#define _depth
#define _polygon_color
#include "_render.h"

#define _func_name        render_triangle_dw_dt_ci
#define _func_name_raster raster_dw_dt_ci
#define _depth
#define _vertex_color
#include "_render.h"

#define _func_name        render_triangle_dw_dt_tn
#define _func_name_sprite render_sprite_dw_dt_tn
#define _func_name_raster raster_dw_dt_tn
#define _depth
#define _texture
#include "_render.h"

#define _func_name        render_triangle_dw_dt_cs_tn
#define _func_name_sprite render_sprite_dw_dt_cs_tn
#define _func_name_raster raster_dw_dt_cs_tn
#define _depth
#define _polygon_color
#define _texture
#include "_render.h"

#define _func_name        render_triangle_dw_dt_ci_tn
#define _func_name_raster raster_dw_dt_ci_tn
#define _depth
#define _vertex_color
#define _texture
#include "_render.h"
