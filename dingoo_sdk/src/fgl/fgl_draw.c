#include <fgl/fgl_draw.h>

#include "render.h"
#include <fgl/fgl_clip.h>

static const _fgl_render_triangle_t _fgl_render_triangle[2][5] = {
	{ render_triangle_cs, render_triangle_ci, render_triangle_tn, render_triangle_cs_tn, render_triangle_ci_tn },
	{ render_triangle_dw_dt_cs, render_triangle_dw_dt_ci, render_triangle_dw_dt_tn, render_triangle_dw_dt_cs_tn, render_triangle_dw_dt_ci_tn }
};

static const _fgl_render_sprite_t _fgl_render_sprite[2][3] = {
	{ render_sprite_cs, render_sprite_tn, render_sprite_cs_tn },
	{ render_sprite_dw_dt_cs, render_sprite_dw_dt_tn, render_sprite_dw_dt_cs_tn }
};



void _fgl_draw_triangle(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1, const fgl_vertex_t* inV2) {
	const fgl_vertex_t* tempV[3] = { inV0, inV1, inV2 };
	if(!_fgl_clip_triangle(tempV))
		return;

	uint32_t tempKind;
	if((inV0->c != inV1->c) || (inV0->c != inV2->c))
		tempKind = (_fgl_texture_used() ? 4 : 1);
	else if(_fgl_texture_used())
		tempKind = (inV0->c == FGL_COLOR_WHITE ? 2 : 3);
	else
		tempKind = 0;
	_fgl_render_triangle[_fgl_depth_used()][tempKind](tempV);
}

static void _fgl_draw_sprite(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1) {
	if(inV0->y > inV1->y) {
		const fgl_vertex_t* tempV = inV0;
		inV0 = inV1;
		inV1 = tempV;
	}
	if(_fgl_cull_face_enable && (inV0->x > inV1->x))
		return;
	if(_fgl_clip_enable) {
		fgl_fix16_t tempZ = (((int64_t)inV0->z + inV1->z) >> 1);
		if((tempZ < 0) || (tempZ >= _fgl_clip_depth))
			return;
	}

	uint32_t tempKind = (!_fgl_texture_used() ? 0 : (_fgl_color == FGL_COLOR_WHITE ? 1 : 2));
	_fgl_render_sprite[_fgl_depth_used()][tempKind](inV0, inV1);
}



// Gives a vertex of the array as it has to be drawn: outVertex is where it may be put.
static inline const fgl_vertex_t* _fgl_vertex(fgl_vertex_t* outVertex, const fgl_vertex_t* inVertex) {
	if(!_fgl_transform_enable)
		return inVertex;
	_fgl_transform_vertex(outVertex, inVertex, _fgl_matrix_transform);
	return outVertex;
}

void fgl_draw_array(uint8_t inType, const fgl_vertex_t* inVerts, uintptr_t inVertCount) {
	if((inVerts == NULL) || (_fgl_draw_buffer == NULL))
		return;
	if(_fgl_transform_enable)
		_fgl_matrix_transform_update();

	// Verteces are transformed and drawn one after the other: no memory has to be allocated.
	fgl_vertex_t        tempVerts[3];
	const fgl_vertex_t* tempV[3];
	uintptr_t           i;
	switch(inType) {
		case FGL_POINTS:
			for(i = 0; i < inVertCount; i++) {
				tempV[0] = _fgl_vertex(&tempVerts[0], &inVerts[i]);
				_fgl_draw_line(tempV[0], tempV[0]);
			}
			break;

		case FGL_LINES:
		case FGL_SPRITES:
			for(i = 1; i < inVertCount; i += 2) {
				tempV[0] = _fgl_vertex(&tempVerts[0], &inVerts[i - 1]);
				tempV[1] = _fgl_vertex(&tempVerts[1], &inVerts[i]);
				if(inType == FGL_LINES)
					_fgl_draw_line(tempV[0], tempV[1]);
				else
					_fgl_draw_sprite(tempV[0], tempV[1]);
			}
			break;

		case FGL_LINE_STRIP:
		case FGL_LINE_LOOP:
			if(inVertCount < 2)
				return;
			tempV[0] = _fgl_vertex(&tempVerts[0], &inVerts[0]);
			for(i = 1; i < inVertCount; i++) {
				tempV[i & 1] = _fgl_vertex(&tempVerts[i & 1], &inVerts[i]);
				_fgl_draw_line(tempV[(i - 1) & 1], tempV[i & 1]);
			}
			if(inType == FGL_LINE_LOOP) {
				i--;
				tempV[2] = _fgl_vertex(&tempVerts[2], &inVerts[0]);
				_fgl_draw_line(tempV[i & 1], tempV[2]);
			}
			break;

		case FGL_TRIANGLES:
			for(i = 2; i < inVertCount; i += 3) {
				tempV[0] = _fgl_vertex(&tempVerts[0], &inVerts[i - 2]);
				tempV[1] = _fgl_vertex(&tempVerts[1], &inVerts[i - 1]);
				tempV[2] = _fgl_vertex(&tempVerts[2], &inVerts[i]);
				_fgl_draw_triangle(tempV[0], tempV[1], tempV[2]);
			}
			break;

		case FGL_TRIANGLE_STRIP:
		case FGL_TRIANGLE_FAN:
			if(inVertCount < 3)
				return;
			tempV[0] = _fgl_vertex(&tempVerts[0], &inVerts[0]);
			tempV[1] = _fgl_vertex(&tempVerts[1], &inVerts[1]);
			if(inType == FGL_TRIANGLE_FAN) {
				for(i = 2; i < inVertCount; i++) {
					uintptr_t tempNew = (1 + ((i - 1) & 1)); // 2 then 1, and so on: the first vertex stays.
					tempV[tempNew] = _fgl_vertex(&tempVerts[tempNew], &inVerts[i]);
					_fgl_draw_triangle(tempV[0], tempV[tempNew ^ 3], tempV[tempNew]);
				}
			} else {
				const fgl_vertex_t *tempV0, *tempV1 = tempV[0], *tempV2 = tempV[1];
				uintptr_t           tempNew = 2;
				for(i = 2; i < inVertCount; i++) {
					tempV0 = tempV1;
					tempV1 = tempV2;
					tempV2 = _fgl_vertex(&tempVerts[tempNew], &inVerts[i]);
					tempNew = (tempNew == 2 ? 0 : (tempNew + 1));
					// One triangle out of two would be seen from behind.
					if(i & 1)
						_fgl_draw_triangle(tempV2, tempV1, tempV0);
					else
						_fgl_draw_triangle(tempV0, tempV1, tempV2);
				}
			}
			break;
	}
}
