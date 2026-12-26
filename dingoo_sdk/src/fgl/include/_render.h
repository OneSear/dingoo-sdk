// Defines:
// _func_name           - Draws a triangle.
// _func_name_sprite    - Draws a sprite. (Optional)
// _func_name_raster    - Draws a line of a triangle or of a sprite.
// _depth               - Enables depth testing and writes.
// _polygon_color       - Enables polygon colors.
// _vertex_color        - Enables vertex colors.
// _texture             - Enables texture mapping.
// _texture_perspective - Enables texture perspective correction. (TODO)

#ifdef _depth
	#define _if_depth(...) __VA_ARGS__
#else
	#define _if_depth(...)
#endif

#ifdef _texture
	#define _if_texture(...) __VA_ARGS__
#else
	#define _if_texture(...)
#endif

#ifdef _vertex_color
	#define _if_vertex_color(...) __VA_ARGS__
#else
	#define _if_vertex_color(...)
#endif

// Does something with everything that is interpolated but x.
#define _each(x) \
	_if_depth(x(z)) \
	_if_texture(x(u) x(v)) \
	_if_vertex_color(x(r) x(g) x(b))



// From the pixel of inX0 to the one before inX1. Kept as a function: its loops then fit in the registers that do not have to
// be saved.
static __attribute__((noinline)) void _func_name_raster(fgl_color_t* inRow, const _fgl_line_t* inLine) {
	int32_t tempX0   = (inLine->side[0].x >> 16);
	int32_t tempX1   = (inLine->side[1].x >> 16);
	int32_t tempDx   = (tempX1 - tempX0);
	int32_t tempSkip = 0;
	if(tempX0 < 0) {
		tempSkip = -tempX0;
		tempX0   = 0;
	}
	if(tempX1 > inLine->clip)
		tempX1 = inLine->clip;
	if(tempX0 >= tempX1)
		return;
	fgl_color_t* tempPtr = &inRow[tempX0];
	fgl_color_t* tempEnd = &inRow[tempX1];

	#if (!defined(_depth) && !defined(_texture) && !defined(_vertex_color))
		uint32_t tempColor = (inLine->color | (inLine->color << 16));
		if((uintptr_t)tempPtr & 2)
			*(tempPtr++) = tempColor;
		int32_t tempCount = (tempEnd - tempPtr);
		for(; tempCount >= 8; tempCount -= 8, tempPtr += 8) {
			((_fgl_pair_t*)tempPtr)[0] = tempColor;
			((_fgl_pair_t*)tempPtr)[1] = tempColor;
			((_fgl_pair_t*)tempPtr)[2] = tempColor;
			((_fgl_pair_t*)tempPtr)[3] = tempColor;
		}
		for(; tempCount >= 2; tempCount -= 2, tempPtr += 2)
			((_fgl_pair_t*)tempPtr)[0] = tempColor;
		if(tempCount)
			*tempPtr = tempColor;
		(void)tempDx;
		(void)tempSkip;
	#else
		#define _start(a) int32_t temp_##a = inLine->side[0].a, temp_d##a = 0;
		_each(_start)
		#undef _start

		// A single pixel does not need any step.
		if(tempDx != 1) {
			#define _delta(a) temp_d##a = (inLine->side[1].a - temp_##a) / tempDx;
			_each(_delta)
			#undef _delta
		}

		// Steps are done first, while the depth is being read, then hidden pixels cost nothing more.
		tempSkip--;
		#define _skip(a) temp_##a += (temp_d##a * tempSkip);
		_each(_skip)
		#undef _skip
		#define _step(a) temp_##a += temp_d##a;

		_if_depth(uint16_t* tempDepthPtr = (uint16_t*)((uintptr_t)tempPtr + inLine->depth);)
		_if_texture(const fgl_color_t* tempData = inLine->data;)
		#if defined(_vertex_color)
			#define _color        (((temp_r >> 5) & 0xF800) | ((temp_g >> 11) & 0x07E0) | (temp_b >> 16))
			#define _shade(texel) _fgl_multiply((texel), ((temp_r >> 16) + 1), ((temp_g >> 16) + 1), ((temp_b >> 16) + 1))
		#elif defined(_texture) && defined(_polygon_color)
			uint32_t tempRed1   = (fgl_color_red(inLine->color) + 1);
			uint32_t tempGreen1 = (fgl_color_green(inLine->color) + 1);
			uint32_t tempBlue1  = (fgl_color_blue(inLine->color) + 1);
			#define _shade(texel) _fgl_multiply((texel), tempRed1, tempGreen1, tempBlue1)
		#elif defined(_texture)
			#define _shade(texel) (texel)
		#else
			fgl_color_t tempColor = inLine->color;
			#define _color        tempColor
		#endif

		#ifdef _texture
		// The same line of the texture all along: sprites.
		if(temp_dv == 0) {
			tempData += ((temp_v >> 16) * inLine->width);
			do {
				_if_depth(int32_t tempOldDepth = *tempDepthPtr;)
				_each(_step)
				_if_depth(int32_t tempDepth = (temp_z >> 15);)
				tempPtr++;
				_if_depth(if(tempDepth <= tempOldDepth)) {
					uint32_t tempTexel = tempData[temp_u >> 16];
					_if_depth(*tempDepthPtr = tempDepth;)
					tempPtr[-1] = _shade(tempTexel);
				}
				_if_depth(tempDepthPtr++;)
			} while(tempPtr != tempEnd);
			return;
		}
		uint32_t tempWidth = inLine->width;
		#endif
		do {
			_if_depth(int32_t tempOldDepth = *tempDepthPtr;)
			_each(_step)
			_if_depth(int32_t tempDepth = (temp_z >> 15);)
			tempPtr++;
			_if_depth(if(tempDepth <= tempOldDepth)) {
				#ifdef _texture
					uint32_t tempTexel = tempData[((temp_v >> 16) * tempWidth) + (temp_u >> 16)];
					_if_depth(*tempDepthPtr = tempDepth;)
					tempPtr[-1] = _shade(tempTexel);
				#else
					_if_depth(*tempDepthPtr = tempDepth;)
					tempPtr[-1] = _color;
				#endif
			}
			_if_depth(tempDepthPtr++;)
		} while(tempPtr != tempEnd);
		#undef _step
		#undef _color
		#undef _shade
	#endif
}



void _func_name(const fgl_vertex_t* const* inV) {
	int32_t tempY[3]   = { (inV[0]->y >> 16), (inV[1]->y >> 16), (inV[2]->y >> 16) };
	int32_t tempHeight = (_fgl_clip_height >> 16);
	if((tempY[0] == tempY[2]) || (tempY[2] <= 0) || (tempY[0] >= tempHeight))
		return;

	uint32_t i;
	_fgl_attrib_t tempV[3];
	for(i = 0; i < 3; i++) {
		tempV[i].x = inV[i]->x;
		_if_depth(tempV[i].z = _fgl_depth(inV[i]->z);)
		_if_texture(tempV[i].u = (inV[i]->u << 16);)
		_if_texture(tempV[i].v = (inV[i]->v << 16);)
		_if_vertex_color(tempV[i].r = _fgl_component(fgl_color_red(inV[i]->c));)
		_if_vertex_color(tempV[i].g = _fgl_component(fgl_color_green(inV[i]->c));)
		_if_vertex_color(tempV[i].b = _fgl_component(fgl_color_blue(inV[i]->c));)
	}

	uint32_t     tempWidth = _fgl_draw_buffer->width;
	fgl_color_t* tempRow   = _fgl_draw_buffer->data;
	_fgl_line_t  tempLine;
	tempLine.clip = (_fgl_clip_width >> 16);
	_if_depth(tempLine.depth = ((uintptr_t)_fgl_depth_buffer - (uintptr_t)tempRow);)
	_if_texture(tempLine.data  = _fgl_texture->data;)
	_if_texture(tempLine.width = _fgl_texture->width;)
	#ifdef _polygon_color
		tempLine.color = inV[0]->c;
	#endif

	#define _slope(a) tempStep->a = ((tempTo->a - tempFrom->a) / tempDy);
	#define _slopes(outStep, inFrom, inTo) do { \
			_fgl_attrib_t*       tempStep = &(outStep); \
			const _fgl_attrib_t* tempFrom = &tempV[inFrom]; \
			const _fgl_attrib_t* tempTo   = &tempV[inTo]; \
			int32_t              tempDy   = (tempY[inTo] - tempY[inFrom]); \
			_slope(x) \
			_each(_slope) \
		} while(0)

	// The long edge, from the first vertex to the last one, is on one side. The two short ones are on the other side.
	_fgl_attrib_t tempLong, tempShort;
	uint32_t      tempLongSide; // 0 is the left one.
	_slopes(tempLong, 0, 2);
	#define _start(a) tempLine.side[0].a = tempLine.side[1].a = tempV[0].a;
	_start(x)
	_each(_start)
	#undef _start
	if(tempY[0] != tempY[1]) {
		_slopes(tempShort, 0, 1);
		tempLongSide = (tempShort.x <= tempLong.x);
	} else {
		tempLongSide = (tempV[1].x <= tempV[0].x);
		#define _start(a) tempLine.side[tempLongSide ^ 1].a = tempV[1].a;
		_start(x)
		_each(_start)
		#undef _start
	}

	tempRow += (tempWidth * (tempY[0] < 0 ? 0 : tempY[0]));
	for(i = 0; i < 2; i++) {
		int32_t tempLines = (tempY[i + 1] - tempY[i]);
		if((tempLines == 0) || (tempY[i] >= tempHeight))
			continue;
		if(i)
			_slopes(tempShort, 1, 2);
		const _fgl_attrib_t* tempStep0 = (tempLongSide ? &tempShort : &tempLong);
		const _fgl_attrib_t* tempStep1 = (tempLongSide ? &tempLong : &tempShort);
		if(tempY[i] < 0) {
			int32_t tempSkip = (tempLines < -tempY[i] ? tempLines : -tempY[i]);
			#define _skip(a) tempLine.side[0].a += (tempStep0->a * tempSkip); tempLine.side[1].a += (tempStep1->a * tempSkip);
			_skip(x)
			_each(_skip)
			#undef _skip
			tempLines -= tempSkip;
		}
		if(tempY[i + 1] > tempHeight)
			tempLines -= (tempY[i + 1] - tempHeight);
		for(; tempLines > 0; tempLines--, tempRow += tempWidth) {
			_func_name_raster(tempRow, &tempLine);
			#define _step(a) tempLine.side[0].a += tempStep0->a; tempLine.side[1].a += tempStep1->a;
			_step(x)
			_each(_step)
			#undef _step
		}
	}
	#undef _slopes
	#undef _slope
}



#ifdef _func_name_sprite
void _func_name_sprite(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1) {
	int32_t tempY     = (inV0->y >> 16);
	int32_t tempLines = ((inV1->y >> 16) - tempY);
	if(tempLines <= 0)
		return;

	uint32_t     tempWidth = _fgl_draw_buffer->width;
	uint32_t     tempSide  = (inV0->x > inV1->x); // The one of the first vertex: 0 is the left one.
	_fgl_line_t  tempLine;
	tempLine.clip                 = (_fgl_clip_width >> 16);
	tempLine.side[tempSide].x     = inV0->x;
	tempLine.side[tempSide ^ 1].x = inV1->x;
	#ifdef _polygon_color
		tempLine.color = _fgl_color;
	#endif
	#ifdef _depth
		tempLine.depth     = ((uintptr_t)_fgl_depth_buffer - (uintptr_t)_fgl_draw_buffer->data);
		tempLine.side[0].z = _fgl_depth(((int64_t)inV0->z + inV1->z) >> 1);
		tempLine.side[1].z = tempLine.side[0].z;
	#endif
	#ifdef _texture
		tempLine.data                 = _fgl_texture->data;
		tempLine.width                = _fgl_texture->width;
		tempLine.side[tempSide].u     = (inV0->u << 16);
		tempLine.side[tempSide ^ 1].u = (inV1->u << 16);
		tempLine.side[0].v            = (inV0->v << 16);
		int32_t tempDv = (((inV1->v - inV0->v) << 16) / tempLines);
	#endif

	int32_t tempBelow = ((tempY + tempLines) - (_fgl_clip_height >> 16));
	if(tempBelow > 0)
		tempLines -= tempBelow;
	if(tempY < 0) {
		tempLines += tempY;
		_if_texture(tempLine.side[0].v -= (tempDv * tempY);)
		tempY = 0;
	}

	fgl_color_t* tempRow = &_fgl_draw_buffer->data[tempY * tempWidth];
	for(; tempLines > 0; tempLines--, tempRow += tempWidth) {
		_if_texture(tempLine.side[1].v = tempLine.side[0].v;)
		_func_name_raster(tempRow, &tempLine);
		_if_texture(tempLine.side[0].v += tempDv;)
	}
}
#endif



#undef _if_depth
#undef _if_texture
#undef _if_vertex_color
#undef _each

#undef _func_name
#undef _func_name_sprite
#undef _func_name_raster
#undef _depth
#undef _polygon_color
#undef _vertex_color
#undef _texture
#undef _texture_perspective
