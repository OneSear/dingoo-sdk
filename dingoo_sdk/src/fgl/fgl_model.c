#include <fgl/fgl_model.h>

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "_fgl.h"
#include <fgl/fgl_draw.h>



typedef struct {
    uint32_t ident;              // magic number. must be equal to "IDP2"
    uint32_t version;            // md2 version. must be equal to 8

    uint32_t skinwidth;          // width of the texture
    uint32_t skinheight;         // height of the texture
    uint32_t framesize;          // size of one frame in bytes

    uint32_t num_skins;          // number of textures
    uint32_t num_xyz;            // number of vertices
    uint32_t num_st;             // number of texture coordinates
    uint32_t num_tris;           // number of triangles
    uint32_t num_glcmds;         // number of opengl commands
    uint32_t num_frames;         // total number of frames

    uint32_t offset_skins;       // offset to skin names (64 bytes each)
    uint32_t offset_st;          // offset to s-t texture coordinates
    uint32_t offset_tris;        // offset to triangles
    uint32_t offset_frames;      // offset to frame data
    uint32_t offset_glcmds;      // offset to opengl commands
    uint32_t offset_end;         // offset to end of file
} __attribute__((__packed__)) _md2_header_t;

typedef struct {
	float x, y, z;
} __attribute__((__packed__)) _md2_vector3_t;

typedef struct {
	uint8_t x, y, z, n;
} __attribute__((__packed__)) _md2_vertex_t;

typedef struct {
	uint16_t v[3];
	uint16_t t[3];
} __attribute__((__packed__)) _md2_triangle_t;

// More than the format allows: 2048 verteces, 4096 triangles and 512 frames.
#define MD2_MAX_XYZ    4096
#define MD2_MAX_ST     8192
#define MD2_MAX_TRIS   8192
#define MD2_MAX_FRAMES 1024



// A model which comes from a file is kept as it is there: a vertex takes 4 bytes per frame, instead of 24 for each corner of
// each triangle.
typedef struct {
	fgl_fix16_t   scale[3];
	fgl_fix16_t   translate[3];
	_md2_vertex_t vert[];
} _fgl_model_frame_t;

typedef struct {
	fgl_model        model;  // Has to be the first field: vert_data is NULL.
	uint32_t         xyz_count;
	uint32_t         tri_count;
	uint32_t         frame_size;
	uint8_t*         frames; // Each one is a _fgl_model_frame_t, frame_size bytes long.
	_md2_triangle_t* tris;
	uint16_t*        st;
} _fgl_model_md2_t;

#define _fgl_model_frame(inModel, inFrame) ((_fgl_model_frame_t*)&(inModel)->frames[(inFrame) * (inModel)->frame_size])

static bool _fgl_model_read(FILE* inFile, uint32_t inOffset, void* outData, uint32_t inSize) {
	return ((fseek(inFile, inOffset, SEEK_SET) == 0) && (fread(outData, 1, inSize, inFile) == inSize));
}

static _fgl_model_md2_t* _fgl_model_load_md2(FILE* inFile) {
	_md2_header_t tempHeader;
	if(fread(&tempHeader, 1, sizeof(_md2_header_t), inFile) != sizeof(_md2_header_t))
		return NULL;
	if((memcmp(&tempHeader.ident, "IDP2", 4) != 0) || (tempHeader.version != 8))
		return NULL;
	if((tempHeader.num_xyz > MD2_MAX_XYZ) || (tempHeader.num_st > MD2_MAX_ST) || (tempHeader.num_tris > MD2_MAX_TRIS)
		|| (tempHeader.num_frames == 0) || (tempHeader.num_frames > MD2_MAX_FRAMES))
		return NULL;

	uint32_t tempVertSize   = (tempHeader.num_xyz * sizeof(_md2_vertex_t));
	uint32_t tempFrameSize  = (sizeof(_fgl_model_frame_t) + tempVertSize);
	uint32_t tempFramesSize = (tempHeader.num_frames * tempFrameSize);
	uint32_t tempTrisSize   = (tempHeader.num_tris * sizeof(_md2_triangle_t));
	uint32_t tempStSize     = (tempHeader.num_st * 4);

	_fgl_model_md2_t* tempModel = (_fgl_model_md2_t*)malloc(sizeof(_fgl_model_md2_t) + tempFramesSize + tempTrisSize + tempStSize);
	if(tempModel == NULL)
		return NULL;
	tempModel->model.frame_count = tempHeader.num_frames;
	tempModel->model.vert_count  = (tempHeader.num_tris * 3);
	tempModel->model.vert_data   = NULL;
	tempModel->xyz_count  = tempHeader.num_xyz;
	tempModel->tri_count  = tempHeader.num_tris;
	tempModel->frame_size = tempFrameSize;
	tempModel->frames     = (uint8_t*)&tempModel[1];
	tempModel->tris       = (_md2_triangle_t*)&tempModel->frames[tempFramesSize];
	tempModel->st         = (uint16_t*)((uintptr_t)tempModel->tris + tempTrisSize);

	bool tempOk = (_fgl_model_read(inFile, tempHeader.offset_st, tempModel->st, tempStSize)
		&& _fgl_model_read(inFile, tempHeader.offset_tris, tempModel->tris, tempTrisSize));

	uint32_t i, j;
	for(i = 0; tempOk && (i < tempModel->tri_count); i++) {
		for(j = 0; j < 3; j++) {
			if((tempModel->tris[i].v[j] >= tempHeader.num_xyz) || (tempModel->tris[i].t[j] >= tempHeader.num_st))
				tempOk = false;
		}
	}

	for(i = 0; tempOk && (i < tempHeader.num_frames); i++) {
		struct {
			_md2_vector3_t scale, translate;
			char           name[16];
		} __attribute__((__packed__)) tempStart;
		_fgl_model_frame_t* tempFrame = _fgl_model_frame(tempModel, i);
		tempOk = (_fgl_model_read(inFile, (tempHeader.offset_frames + (i * (sizeof(tempStart) + tempVertSize))), &tempStart, sizeof(tempStart))
			&& (fread(tempFrame->vert, 1, tempVertSize, inFile) == tempVertSize));
		if(tempOk) {
			tempFrame->scale[0]     = fgl_fix16_from_float(tempStart.scale.x);
			tempFrame->scale[1]     = fgl_fix16_from_float(tempStart.scale.y);
			tempFrame->scale[2]     = fgl_fix16_from_float(tempStart.scale.z);
			tempFrame->translate[0] = fgl_fix16_from_float(tempStart.translate.x);
			tempFrame->translate[1] = fgl_fix16_from_float(tempStart.translate.y);
			tempFrame->translate[2] = fgl_fix16_from_float(tempStart.translate.z);
		}
	}

	if(!tempOk) {
		free(tempModel);
		return NULL;
	}
	return tempModel;
}

fgl_model* fgl_model_load_md2(const char* inPath) {
	if(inPath == NULL)
		return NULL;

	FILE* tempFile = fopen(inPath, "rb");
	if(tempFile == NULL)
		return NULL;

	_fgl_model_md2_t* tempModel = _fgl_model_load_md2(tempFile);
	fclose(tempFile);
	return (fgl_model*)tempModel;
}

void fgl_model_delete(fgl_model* inModel) {
	free(inModel);
}



static void _fgl_model_draw_md2(const _fgl_model_md2_t* inModel, uint32_t inFrame0, uint32_t inFrame1, uint32_t inFract) {
	// Each vertex is transformed once, though it belongs to 6 triangles on average.
	typedef struct { fgl_fix16_t x, y, z; } _point_t;
	_point_t* tempPoints = (_point_t*)malloc(inModel->xyz_count * sizeof(_point_t));
	if(tempPoints == NULL) {
		printf("FGL_ERROR: Unable to draw model, out of memory.\n"); // TODO - Proper error.
		return;
	}

	uint32_t                  i, j;
	fgl_vertex_t              tempVerts[3];
	const _fgl_model_frame_t* tempFrame0 = _fgl_model_frame(inModel, inFrame0);
	const _fgl_model_frame_t* tempFrame1 = _fgl_model_frame(inModel, inFrame1);
	memset(tempVerts, 0x00, sizeof(tempVerts));
	for(i = 0; i < inModel->xyz_count; i++) {
		const _md2_vertex_t* tempV0 = &tempFrame0->vert[i];
		const _md2_vertex_t* tempV1 = &tempFrame1->vert[i];
		#define _place(a, n) tempVerts[0].a = _fgl_lerp( \
			((tempV0->a * tempFrame0->scale[n]) + tempFrame0->translate[n]), \
			((tempV1->a * tempFrame1->scale[n]) + tempFrame1->translate[n]), inFract)
		_place(x, 0);
		_place(y, 1);
		_place(z, 2);
		#undef _place
		if(_fgl_transform_enable)
			_fgl_transform_vertex(&tempVerts[0], &tempVerts[0], _fgl_matrix_transform);
		tempPoints[i].x = tempVerts[0].x;
		tempPoints[i].y = tempVerts[0].y;
		tempPoints[i].z = tempVerts[0].z;
	}

	const _md2_triangle_t* tempTri = inModel->tris;
	for(i = 0; i < inModel->tri_count; i++, tempTri++) {
		for(j = 0; j < 3; j++) {
			const _point_t* tempPoint = &tempPoints[tempTri->v[j]];
			const uint16_t* tempSt    = &inModel->st[tempTri->t[j] << 1];
			tempVerts[j].x = tempPoint->x;
			tempVerts[j].y = tempPoint->y;
			tempVerts[j].z = tempPoint->z;
			tempVerts[j].u = tempSt[0];
			tempVerts[j].v = tempSt[1];
			tempVerts[j].c = FGL_COLOR_WHITE;
		}
		_fgl_draw_triangle(&tempVerts[0], &tempVerts[1], &tempVerts[2]);
	}
	free(tempPoints);
}

// A model made by the application.
static void _fgl_model_draw_data(const fgl_model* inModel, uint32_t inFrame0, uint32_t inFrame1, uint32_t inFract) {
	const fgl_vertex_t* tempV0 = &inModel->vert_data[inFrame0 * inModel->vert_count];
	const fgl_vertex_t* tempV1 = &inModel->vert_data[inFrame1 * inModel->vert_count];
	fgl_vertex_t        tempVerts[24]; // Drawn 8 triangles at a time, not to take much of the stack.
	uint32_t            i, j;
	for(i = 0, j = 0; i < inModel->vert_count; i++, tempV0++, tempV1++) {
		tempVerts[j].x = _fgl_lerp(tempV0->x, tempV1->x, inFract);
		tempVerts[j].y = _fgl_lerp(tempV0->y, tempV1->y, inFract);
		tempVerts[j].z = _fgl_lerp(tempV0->z, tempV1->z, inFract);
		tempVerts[j].u = _fgl_lerp(tempV0->u, tempV1->u, inFract);
		tempVerts[j].v = _fgl_lerp(tempV0->v, tempV1->v, inFract);
		tempVerts[j].c = FGL_COLOR_WHITE;
		if(++j == 24) {
			fgl_draw_array(FGL_TRIANGLES, tempVerts, j);
			j = 0;
		}
	}
	fgl_draw_array(FGL_TRIANGLES, tempVerts, j);
}

void fgl_model_draw(fgl_model* inModel, fgl_fix16_t inFrame) {
	if((inModel == NULL) || (inModel->frame_count == 0) || (_fgl_draw_buffer == NULL))
		return;

	// The model goes from a frame to the next, and from the last one to the first one.
	int32_t tempCount  = inModel->frame_count;
	int32_t tempFrame0 = ((inFrame >> 16) % tempCount);
	if(tempFrame0 < 0)
		tempFrame0 += tempCount;
	uint32_t tempFract  = (inFrame & 0xFFFF);
	int32_t  tempFrame1 = (tempFract ? (tempFrame0 + 1) : tempFrame0);
	if(tempFrame1 == tempCount)
		tempFrame1 = 0;

	if(inModel->vert_data != NULL)
		_fgl_model_draw_data(inModel, tempFrame0, tempFrame1, tempFract);
	else {
		if(_fgl_transform_enable)
			_fgl_matrix_transform_update();
		_fgl_model_draw_md2((const _fgl_model_md2_t*)inModel, tempFrame0, tempFrame1, tempFract);
	}
}
