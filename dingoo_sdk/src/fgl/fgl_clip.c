#include <fgl/fgl_clip.h>

#include "_fgl.h"

fgl_fix16_t _fgl_clip_width  = 0;
fgl_fix16_t _fgl_clip_height = 0;
fgl_fix16_t _fgl_clip_depth  = (1 << 16);

// TODO - Cut the triangles which go through the near plane.



static inline fgl_fix16_t _fgl_axis(const fgl_vertex_t* inV, uint32_t inAxis) {
	return (inAxis == 0 ? inV->x : (inAxis == 1 ? inV->y : inV->z));
}

static inline int32_t _fgl_clip_part(int32_t inFrom, int32_t inTo, int64_t inPart) {
	return (inFrom + (int32_t)((((int64_t)inTo - inFrom) * inPart) >> 30));
}

// Moves a vertex along the line that goes to another one, up to where a coordinate has the given value.
static void _fgl_clip_move(fgl_vertex_t* ioV, const fgl_vertex_t* inTo, uint32_t inAxis, fgl_fix16_t inValue) {
	int64_t tempFrom = _fgl_axis(ioV, inAxis);
	int64_t tempPart = (((inValue - tempFrom) << 30) / (_fgl_axis(inTo, inAxis) - tempFrom)); // 1 << 30 is the whole line.
	ioV->x = _fgl_clip_part(ioV->x, inTo->x, tempPart);
	ioV->y = _fgl_clip_part(ioV->y, inTo->y, tempPart);
	ioV->z = _fgl_clip_part(ioV->z, inTo->z, tempPart);
	ioV->u = _fgl_clip_part(ioV->u, inTo->u, tempPart);
	ioV->v = _fgl_clip_part(ioV->v, inTo->v, tempPart);
	ioV->c = fgl_color_rgb(
		_fgl_clip_part(fgl_color_red(ioV->c), fgl_color_red(inTo->c), tempPart),
		_fgl_clip_part(fgl_color_green(ioV->c), fgl_color_green(inTo->c), tempPart),
		_fgl_clip_part(fgl_color_blue(ioV->c), fgl_color_blue(inTo->c), tempPart));
	if(inAxis == 0)
		ioV->x = inValue;
	else if(inAxis == 1)
		ioV->y = inValue;
	else
		ioV->z = inValue;
}

// Cuts what is before 0 or after the limit. Returns false if this is the whole line.
static bool _fgl_clip_line_axis(fgl_vertex_t* ioV, uint32_t inAxis, fgl_fix16_t inLimit) {
	uint32_t i;
	for(i = 0; i < 2; i++) {
		fgl_fix16_t tempThis  = _fgl_axis(&ioV[i], inAxis);
		fgl_fix16_t tempOther = _fgl_axis(&ioV[i ^ 1], inAxis);
		if(tempThis < 0) {
			if(tempOther < 0)
				return false;
			_fgl_clip_move(&ioV[i], &ioV[i ^ 1], inAxis, 0);
		} else if(tempThis >= inLimit) {
			if(tempOther >= inLimit)
				return false;
			_fgl_clip_move(&ioV[i], &ioV[i ^ 1], inAxis, (inLimit - 1));
		}
	}
	return true;
}

bool _fgl_clip_line(fgl_vertex_t* ioV) {
	return (_fgl_clip_line_axis(ioV, 0, _fgl_clip_width) && _fgl_clip_line_axis(ioV, 1, _fgl_clip_height)
		&& (!_fgl_clip_enable || _fgl_clip_line_axis(ioV, 2, _fgl_clip_depth)));
}

bool _fgl_clip_triangle(const fgl_vertex_t** ioV) {
	const fgl_vertex_t* tempV0 = ioV[0];
	const fgl_vertex_t* tempV1 = ioV[1];
	const fgl_vertex_t* tempV2 = ioV[2];

	// Off-screen clipping.
	if((tempV0->x < 0) && (tempV1->x < 0) && (tempV2->x < 0))
		return false;
	if((tempV0->x >= _fgl_clip_width) && (tempV1->x >= _fgl_clip_width) && (tempV2->x >= _fgl_clip_width))
		return false;
	if((tempV0->y < 0) && (tempV1->y < 0) && (tempV2->y < 0))
		return false;
	if((tempV0->y >= _fgl_clip_height) && (tempV1->y >= _fgl_clip_height) && (tempV2->y >= _fgl_clip_height))
		return false;
	if(_fgl_clip_enable) {
		if((tempV0->z < 0) && (tempV1->z < 0) && (tempV2->z < 0))
			return false;
		if((tempV0->z >= _fgl_clip_depth) && (tempV1->z >= _fgl_clip_depth) && (tempV2->z >= _fgl_clip_depth))
			return false;
	}

	// Degenerate clipping, and backface culling.
	int64_t tempWind;
	tempWind  = ((int64_t)(tempV0->x - tempV2->x) * (tempV1->y - tempV2->y));
	tempWind -= ((int64_t)(tempV0->y - tempV2->y) * (tempV1->x - tempV2->x));
	if((tempWind == 0) || (_fgl_cull_face_enable && (tempWind > 0)))
		return false;

	// Vertex re-ordering.
	if(tempV1->y < tempV0->y) {
		const fgl_vertex_t* tempV = tempV0;
		tempV0 = tempV1;
		tempV1 = tempV;
	}
	if(tempV2->y < tempV0->y) {
		ioV[0] = tempV2;
		ioV[1] = tempV0;
		ioV[2] = tempV1;
	} else {
		ioV[0] = tempV0;
		ioV[1] = (tempV2->y < tempV1->y ? tempV2 : tempV1);
		ioV[2] = (tempV2->y < tempV1->y ? tempV1 : tempV2);
	}
	return true;
}



int fgl_clip_point(const fgl_vertex_t* inV, fgl_vertex_t* outV) {
	if((inV->x < 0) || (inV->x >= _fgl_clip_width))
		return 0;
	if((inV->y < 0) || (inV->y >= _fgl_clip_height))
		return 0;
	if((inV->z < 0) || (inV->z >= _fgl_clip_depth))
		return 0;
	*outV = *inV;
	return 1;
}

int fgl_clip_line(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1, fgl_vertex_t* outV) {
	fgl_vertex_t tempV[2] = { *inV0, *inV1 };
	if(!_fgl_clip_line_axis(tempV, 0, _fgl_clip_width) || !_fgl_clip_line_axis(tempV, 1, _fgl_clip_height) || !_fgl_clip_line_axis(tempV, 2, _fgl_clip_depth))
		return 0;
	outV[0] = tempV[0];
	outV[1] = tempV[1];
	return 2;
}

int fgl_clip_triangle(const fgl_vertex_t* inV, fgl_vertex_t* outV) {
	const fgl_vertex_t* tempV[3] = { &inV[0], &inV[1], &inV[2] };
	if(!_fgl_clip_triangle(tempV))
		return 0;
	fgl_vertex_t tempOut[3] = { *tempV[0], *tempV[1], *tempV[2] }; // outV may be inV.
	outV[0] = tempOut[0];
	outV[1] = tempOut[1];
	outV[2] = tempOut[2];
	return 3;
}

// Cuts what is before 0 or after the limit, in one direction. The limit itself is where a sprite may end.
static bool _fgl_clip_sprite_axis(fgl_fix16_t** ioX, fgl_fix16_t** ioU, fgl_fix16_t inLimit) {
	uint32_t i;
	for(i = 0; i < 2; i++) {
		int64_t tempFrom = *ioX[i];
		int64_t tempTo   = *ioX[i ^ 1];
		if((tempFrom >= 0) && (tempFrom <= inLimit))
			continue;
		if((tempFrom < 0) ? (tempTo <= 0) : (tempTo >= inLimit))
			return false;
		fgl_fix16_t tempValue = (tempFrom < 0 ? 0 : inLimit);
		*ioU[i] = _fgl_clip_part(*ioU[i], *ioU[i ^ 1], (((tempValue - tempFrom) << 30) / (tempTo - tempFrom)));
		*ioX[i] = tempValue;
	}
	return true;
}

int fgl_clip_sprite(const fgl_vertex_t* inV, fgl_vertex_t* outV) {
	uint32_t     tempFirst = (inV[0].y > inV[1].y);
	fgl_vertex_t tempV[2]  = { inV[tempFirst], inV[tempFirst ^ 1] };

	// Degenerate clipping, and backface culling.
	if((tempV[0].x == tempV[1].x) || (tempV[0].y == tempV[1].y))
		return 0;
	if(_fgl_cull_face_enable && (tempV[0].x > tempV[1].x))
		return 0;

	// Z-Clipping
	tempV[0].z = (((int64_t)tempV[0].z + tempV[1].z) >> 1);
	tempV[1].z = tempV[0].z;
	if((tempV[0].z < 0) || (tempV[0].z >= _fgl_clip_depth))
		return 0;

	// The texture coordinates are whole numbers: fgl_draw_array() does not use this function, to be more precise.
	fgl_fix16_t* tempX[2] = { &tempV[0].x, &tempV[1].x };
	fgl_fix16_t* tempU[2] = { &tempV[0].u, &tempV[1].u };
	fgl_fix16_t* tempY[2] = { &tempV[0].y, &tempV[1].y };
	fgl_fix16_t* tempT[2] = { &tempV[0].v, &tempV[1].v };
	if(!_fgl_clip_sprite_axis(tempX, tempU, _fgl_clip_width) || !_fgl_clip_sprite_axis(tempY, tempT, _fgl_clip_height))
		return 0;

	outV[0] = tempV[0];
	outV[1] = tempV[1];
	return 2;
}



static void _fgl_clip_line_one(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1, fgl_vertex_t* outV, uint32_t inAxis, fgl_fix16_t inLimit) {
	fgl_vertex_t tempV[2] = { *inV0, *inV1 };
	_fgl_clip_line_axis(tempV, inAxis, inLimit);
	outV[0] = tempV[0];
	outV[1] = tempV[1];
}

void fgl_clip_line_x(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1, fgl_vertex_t* outV) {
	_fgl_clip_line_one(inV0, inV1, outV, 0, _fgl_clip_width);
}

void fgl_clip_line_y(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1, fgl_vertex_t* outV) {
	_fgl_clip_line_one(inV0, inV1, outV, 1, _fgl_clip_height);
}

void fgl_clip_line_z(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1, fgl_vertex_t* outV) {
	_fgl_clip_line_one(inV0, inV1, outV, 2, _fgl_clip_depth);
}
