#include <fgl/fgl_transform.h>
#include <stdio.h>

#include <fgl/fgl_matrix.h>



fgl_vertex_t fgl_transform_vertex(fgl_vertex_t inVertex, fgl_fix16_t* inMatrix) {
	fgl_vertex_t tempOut = inVertex;

	tempOut.x  = fgl_fix16_mul(inVertex.x, inMatrix[0]);
	tempOut.x += fgl_fix16_mul(inVertex.y, inMatrix[1]);
	tempOut.x += fgl_fix16_mul(inVertex.z, inMatrix[2]);
	tempOut.x += inMatrix[3];

	tempOut.y  = fgl_fix16_mul(inVertex.x, inMatrix[4]);
	tempOut.y += fgl_fix16_mul(inVertex.y, inMatrix[5]);
	tempOut.y += fgl_fix16_mul(inVertex.z, inMatrix[6]);
	tempOut.y += inMatrix[7];

	tempOut.z  = fgl_fix16_mul(inVertex.x, inMatrix[8]);
	tempOut.z += fgl_fix16_mul(inVertex.y, inMatrix[9]);
	tempOut.z += fgl_fix16_mul(inVertex.z, inMatrix[10]);
	tempOut.z += inMatrix[11];

	// Perspective division.
	fgl_fix16_t tempW;
	tempW  = fgl_fix16_mul(inVertex.x, inMatrix[12]);
	tempW += fgl_fix16_mul(inVertex.y, inMatrix[13]);
	tempW += fgl_fix16_mul(inVertex.z, inMatrix[14]);
	tempW += inMatrix[15];
	tempW = fgl_fix16_sdiv(fgl_fix16_one, tempW); // TODO - Check for divide by zero.
	tempOut.x = fgl_fix16_mul(tempOut.x, tempW);
	tempOut.y = fgl_fix16_mul(tempOut.y, tempW);
	tempOut.z = fgl_fix16_mul(tempOut.z, tempW);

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
		0, 0, fgl_fix16_div(fgl_fix16_from_int(2), (inFar - inNear)), fgl_fix16_div((inFar + inNear), (inFar - inNear)),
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
	// TODO - Actually use inX, inY
	fgl_translate(fgl_fix16_one, fgl_fix16_one, fgl_fix16_one);
	fgl_scale((inWidth >> 1), (inHeight >> 1), (fgl_fix16_one >> 1));
}
