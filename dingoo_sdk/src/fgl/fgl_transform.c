#include <fgl/fgl_transform.h>
#include <stdio.h>

#include <fgl/fgl_matrix.h>
#include "_fgl.h"



// The same as fgl_fix16_sdiv(fgl_fix16_one, inValue), with a single division when the value is positive.
static inline fgl_fix16_t _fgl_invert(fgl_fix16_t inValue) {
	if(inValue <= 0)
		return fgl_fix16_sdiv(fgl_fix16_one, inValue);
	uint32_t tempValue = inValue;
	uint32_t tempOut   = (0xFFFFFFFF / tempValue);
	uint32_t tempRest  = ((0xFFFFFFFF - (tempOut * tempValue)) + 1 + (tempValue >> 1));
	if(tempRest >= tempValue)
		tempOut++;
	return (inValue <= 2 ? fgl_fix16_MAX : (fgl_fix16_t)tempOut);
}

// A line of the matrix by a vertex: the same as three _fgl_mul() and three additions. The high halves of the products are only
// shifted once.
static inline fgl_fix16_t _fgl_row(const fgl_fix16_t* inRow, fgl_fix16_t inX, fgl_fix16_t inY, fgl_fix16_t inZ) {
	int32_t  tempHigh0, tempHigh1, tempHigh2;
	uint32_t tempLow0, tempLow1, tempLow2;
	_fgl_mul_parts(tempHigh0, tempLow0, inX, inRow[0]);
	_fgl_mul_parts(tempHigh1, tempLow1, inY, inRow[1]);
	_fgl_mul_parts(tempHigh2, tempLow2, inZ, inRow[2]);
	return (((uint32_t)(tempHigh0 + tempHigh1 + tempHigh2) << 16)
		+ (((tempLow0 >> 15) + 1) >> 1) + (((tempLow1 >> 15) + 1) >> 1) + (((tempLow2 >> 15) + 1) >> 1) + inRow[3]);
}

void _fgl_transform_vertex(fgl_vertex_t* outVertex, const fgl_vertex_t* inVertex, const fgl_fix16_t* inMatrix) {
	fgl_fix16_t tempX = inVertex->x;
	fgl_fix16_t tempY = inVertex->y;
	fgl_fix16_t tempZ = inVertex->z;
	fgl_fix16_t tempU = inVertex->u;
	fgl_fix16_t tempV = inVertex->v;
	fgl_color_t tempC = inVertex->c;
	fgl_fix16_t tempOutX = _fgl_row(&inMatrix[0], tempX, tempY, tempZ);
	fgl_fix16_t tempOutY = _fgl_row(&inMatrix[4], tempX, tempY, tempZ);
	fgl_fix16_t tempOutZ = _fgl_row(&inMatrix[8], tempX, tempY, tempZ);

	// Perspective division. TODO - Verteces behind the camera.
	fgl_fix16_t tempW = _fgl_invert(_fgl_row(&inMatrix[12], tempX, tempY, tempZ));
	outVertex->u = tempU;
	outVertex->v = tempV;
	outVertex->c = tempC;
	outVertex->x = _fgl_mul(tempOutX, tempW);
	outVertex->y = _fgl_mul(tempOutY, tempW);
	outVertex->z = _fgl_mul(tempOutZ, tempW);
}

fgl_vertex_t fgl_transform_vertex(fgl_vertex_t inVertex, fgl_fix16_t* inMatrix) {
	fgl_vertex_t tempOut;
	_fgl_transform_vertex(&tempOut, &inVertex, inMatrix);
	return tempOut;
}



void fgl_translate(fgl_fix16_t inX, fgl_fix16_t inY, fgl_fix16_t inZ) {
	fgl_fix16_t tempMatrix[16] = {
		fgl_fix16_one, 0, 0, inX,
		0, fgl_fix16_one, 0, inY,
		0, 0, fgl_fix16_one, inZ,
		0, 0, 0, fgl_fix16_one
	};
	fgl_matrix_mult(tempMatrix);
}

void fgl_scale(fgl_fix16_t inX, fgl_fix16_t inY, fgl_fix16_t inZ) {
	fgl_fix16_t tempMatrix[16] = {
		inX, 0, 0, 0,
		0, inY, 0, 0,
		0, 0, inZ, 0,
		0, 0, 0, fgl_fix16_one
	};
	fgl_matrix_mult(tempMatrix);
}


void fgl_rotate_x(fgl_fix16_t inAngle) {
	fgl_fix16_t tempSin = fgl_fix16_sin(inAngle);
	fgl_fix16_t tempCos = fgl_fix16_cos(inAngle);
	fgl_fix16_t tempMatrix[16] = {
		fgl_fix16_one, 0, 0, 0,
		0, tempCos, -tempSin, 0,
		0, tempSin, tempCos, 0,
		0, 0, 0, fgl_fix16_one
	};
	fgl_matrix_mult(tempMatrix);
}

void fgl_rotate_y(fgl_fix16_t inAngle) {
	fgl_fix16_t tempSin = fgl_fix16_sin(inAngle);
	fgl_fix16_t tempCos = fgl_fix16_cos(inAngle);
	fgl_fix16_t tempMatrix[16] = {
		tempCos, 0, -tempSin, 0,
		0, fgl_fix16_one, 0, 0,
		tempSin, 0, tempCos, 0,
		0, 0, 0, fgl_fix16_one
	};
	fgl_matrix_mult(tempMatrix);
}

void fgl_rotate_z(fgl_fix16_t inAngle) {
	fgl_fix16_t tempSin = fgl_fix16_sin(inAngle);
	fgl_fix16_t tempCos = fgl_fix16_cos(inAngle);
	fgl_fix16_t tempMatrix[16] = {
		tempCos, -tempSin, 0, 0,
		tempSin, tempCos, 0, 0,
		0, 0, fgl_fix16_one, 0,
		0, 0, 0, fgl_fix16_one
	};
	fgl_matrix_mult(tempMatrix);
}

// TODO fgl_rotate



void fgl_ortho(fgl_fix16_t inLeft, fgl_fix16_t inRight, fgl_fix16_t inTop, fgl_fix16_t inBottom, fgl_fix16_t inNear, fgl_fix16_t inFar) {
	fgl_fix16_t tempMatrix[16] = {
		fgl_fix16_div(fgl_fix16_from_int(2), (inRight - inLeft)), 0, 0, -fgl_fix16_div((inRight + inLeft), (inRight - inLeft)),
		0, fgl_fix16_div(fgl_fix16_from_int(2), (inBottom - inTop)), 0, -fgl_fix16_div((inBottom + inTop), (inBottom - inTop)),
		0, 0, fgl_fix16_div(fgl_fix16_from_int(2), (inFar - inNear)), -fgl_fix16_div((inFar + inNear), (inFar - inNear)),
		0, 0, 0, fgl_fix16_one
	};
	fgl_matrix_mult(tempMatrix);
}

void fgl_ortho_2d(fgl_fix16_t inLeft, fgl_fix16_t inRight, fgl_fix16_t inTop, fgl_fix16_t inBottom) {
		fgl_ortho(inLeft, inRight, inTop, inBottom, -fgl_fix16_one, fgl_fix16_one);
}

void fgl_frustum(fgl_fix16_t inLeft, fgl_fix16_t inRight, fgl_fix16_t inTop, fgl_fix16_t inBottom, fgl_fix16_t inNear, fgl_fix16_t inFar) {
	if((inNear <= 0) || (inFar <= 0)) {
		printf("FGL_ERROR: Near/Far plane must be above 0.\n");
		return;
	}
	fgl_fix16_t tempMatrix[16] = {
		fgl_fix16_div((inNear << 1), (inRight - inLeft)), 0, fgl_fix16_div((inRight + inLeft), (inRight - inLeft)), 0,
		0, fgl_fix16_div((inNear << 1), (inBottom - inTop)), fgl_fix16_div((inBottom + inTop), (inBottom - inTop)), 0,
		0, 0, fgl_fix16_div((inFar + inNear), (inFar - inNear)), -fgl_fix16_div((fgl_fix16_mul(inFar, inNear) << 1), (inFar - inNear)),
		0, 0, fgl_fix16_one, 0
	};
	fgl_matrix_mult(tempMatrix);
}

void fgl_perspective(fgl_fix16_t inFovY, fgl_fix16_t inAspect, fgl_fix16_t inNear, fgl_fix16_t inFar) {
	fgl_fix16_t tempTop    = fgl_fix16_mul(fgl_fix16_tan(inFovY >> 1), inNear);
	fgl_fix16_t tempBottom = -tempTop;
	fgl_fix16_t tempLeft   = fgl_fix16_mul(inAspect, tempTop);
	fgl_fix16_t tempRight  = -tempLeft;
	fgl_frustum(tempLeft, tempRight, tempTop, tempBottom, inNear, inFar);

	// TODO - Update below code to be correct for my top-left origin screen.
	/*fgl_fix16_t tempF = fgl_fix16_div(fgl_fix16_cos(inFovY >> 1), fgl_fix16_sin(inFovY >> 1));
	fgl_fix16_t tempMatrix[16] = {
		fgl_fix16_div(tempF, inAspect), 0, 0, 0,
		0, tempF, 0, 0,
		0, 0, fgl_fix16_div((inNear + inFar), (inNear - inFar)), fgl_fix16_div((fgl_fix16_mul(inNear, inFar) << 1), (inNear - inFar)),
		0, 0, -fgl_fix16_one, 0
	};
	fgl_matrix_mult(tempMatrix);*/
}



void fgl_viewport(fgl_fix16_t inX, fgl_fix16_t inY, fgl_fix16_t inWidth, fgl_fix16_t inHeight) {
	fgl_translate(fgl_fix16_one, fgl_fix16_one, fgl_fix16_one);
	fgl_scale((inWidth >> 1), (inHeight >> 1), (fgl_fix16_one >> 1));
	// Half a pixel more: what draws drops what comes after the point, while a vertex has to go to the nearest pixel.
	fgl_translate((inX + (fgl_fix16_one >> 1)), (inY + (fgl_fix16_one >> 1)), 0);
}
