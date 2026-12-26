// Defines:
// _func_name_sprite    - Draws a sprite. (Optional)
// _func_name_raster    - Draws lines of a triangle. (Optional)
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

// Does something with everything that is interpolated but x. In the first one, without the depth.
#define _each_color(x) \
	_if_texture(x(u) x(v)) \
	_if_vertex_color(x(r) x(g) x(b))
#define _each(x) \
	_if_depth(x(z)) \
	_each_color(x)

// The color of a pixel.
#if defined(_vertex_color) && defined(_texture)
	#define _pixel(texel) _fgl_multiply((texel), ((temp_r >> 16) + 1), ((temp_g >> 16) + 1), ((temp_b >> 16) + 1))
#elif defined(_vertex_color)
	#define _pixel(texel) (((temp_r >> 5) & 0xF800) | ((temp_g >> 11) & 0x07E0) | (temp_b >> 16))
#elif defined(_polygon_color) && defined(_texture)
	#define _pixel(texel) _fgl_multiply((texel), tempRed1, tempGreen1, tempBlue1)
#elif defined(_polygon_color)
	#define _pixel(texel) tempColor
#else
	#define _pixel(texel) (texel)
#endif

#if defined(_polygon_color) && defined(_texture)
	#define _color_setup(color) \
		uint32_t tempRed1   = (fgl_color_red(color) + 1); \
		uint32_t tempGreen1 = (fgl_color_green(color) + 1); \
		uint32_t tempBlue1  = (fgl_color_blue(color) + 1);
#elif defined(_polygon_color)
	#define _color_setup(color) \
		uint32_t tempColor = ((color) | ((uint32_t)(color) << 16));
#else
	#define _color_setup(color)
#endif



#ifdef _func_name_raster
// Draws inCount lines, from the pixel of the left side to the one before the right side, and leaves ioLines ready for the next
// one. What is behind what is already drawn has its own loop.
static void _func_name_raster(_fgl_lines_t* ioLines, int32_t inCount) {
	enum { _x, _if_depth(_z,) _if_texture(_u, _v,) _if_vertex_color(_r, _g, _b,) };
	_color_setup(ioLines->color)
	#ifdef _texture
		const fgl_color_t* tempData  = ioLines->data;
		uint32_t           tempWidth = ioLines->width;
		#define _texel() (((temp_v >> 16) * tempWidth) + (temp_u >> 16))
	#endif

	for(; inCount > 0; inCount--) {
		int32_t      tempX0  = (ioLines->left[_x] >> 16);
		int32_t      tempX1  = (ioLines->right[_x] >> 16);
		int32_t      tempDx  = (tempX1 - tempX0);
		fgl_color_t* tempPtr = ioLines->row;
		ioLines->left[_x]  += ioLines->step_left[_x];
		ioLines->right[_x] += ioLines->step_right[_x];
		ioLines->row        = (fgl_color_t*)((uintptr_t)tempPtr + ioLines->pitch);

		// Where the line starts, then what the whole of it changes by.
		#define _take(a) \
			int32_t temp_##a  = ioLines->left[_##a]; \
			int32_t temp_d##a = ioLines->right[_##a]; \
			ioLines->left[_##a]  = (temp_##a + ioLines->step_left[_##a]); \
			ioLines->right[_##a] = (temp_d##a + ioLines->step_right[_##a]);
		_each(_take)
		#undef _take

		int32_t tempSkip = 0;
		if(tempX0 < 0) {
			tempSkip = -tempX0;
			tempX0   = 0;
		}
		if(tempX1 > ioLines->clip)
			tempX1 = ioLines->clip;
		if(tempX0 >= tempX1)
			continue;
		fgl_color_t* tempEnd = (tempPtr + tempX1);
		tempPtr += tempX0;

		#if !defined(_depth) && !defined(_texture) && !defined(_vertex_color)
			_fgl_line_fill(tempPtr, tempEnd, tempColor);
			(void)tempDx;
			(void)tempSkip;
		#else
			_if_depth(uint16_t* tempDepthPtr = (uint16_t*)((uintptr_t)tempPtr + ioLines->depth);)
			_if_depth(__dcache_line_fetch(tempDepthPtr);)

			// What a pixel changes by. A single one does not need it.
			if((tempDx >= 2) && (tempDx <= _inverse_max)) {
				int32_t  tempInverse = _fgl_inverse_small[tempDx];
				uint32_t tempShift   = _fgl_inverse_shift(tempDx);
				#define _delta(a) temp_d##a = _fgl_divide(temp_d##a, tempInverse, tempShift);
				_each(_delta)
				#undef _delta
			} else if(tempDx != 1) {
				#define _delta(a) temp_d##a /= tempDx;
				_each(_delta)
				#undef _delta
			}
			#define _skip(a) temp_##a += (temp_d##a * tempSkip);
			#define _step(a) temp_##a += temp_d##a;
			if(tempSkip) {
				_each(_skip)
			}

			#ifdef _depth
				const uint16_t* tempDepthEnd  = (tempDepthPtr + (tempEnd - tempPtr));
				uint32_t        tempDepth     = ((uint32_t)temp_z << 1); // Its high half.
				uint32_t        tempDepthStep = ((uint32_t)temp_dz << 1);
				for(;;) {
					if((tempDepth >> 16) > *tempDepthPtr) {
						const uint16_t* tempNext = _fgl_hidden(tempDepthPtr, tempDepthEnd, tempDepth, tempDepthStep);
						if(tempNext == tempDepthEnd)
							break;
						tempSkip      = (tempNext - tempDepthPtr);
						tempDepthPtr += tempSkip;
						tempPtr      += tempSkip;
						tempDepth    += (tempDepthStep * tempSkip);
						_each_color(_skip)
					}
					__dcache_line_fetch(tempPtr);
					_if_texture(uint32_t tempIndex = _texel();)
					do {
						_if_texture(uint32_t tempTexel = tempData[tempIndex];)
						*(tempDepthPtr++) = (tempDepth >> 16);
						tempPtr++;
						tempPtr[-1] = _pixel(tempTexel);
						if(tempPtr == tempEnd)
							goto _done;
						tempDepth += tempDepthStep;
						_each_color(_step)
						_if_texture(tempIndex = _texel();)
					} while((tempDepth >> 16) <= *tempDepthPtr);
				}
				_done:;
			#else
				__dcache_line_fetch(tempPtr);
				do {
					_if_texture(uint32_t tempTexel = tempData[_texel()];)
					tempPtr++;
					tempPtr[-1] = _pixel(tempTexel);
					_each_color(_step)
				} while(tempPtr != tempEnd);
			#endif
			#undef _skip
			#undef _step
		#endif
	}
	#undef _texel
}
#endif



#ifdef _func_name_sprite
// The depth is the same everywhere, and v on a whole line.
void _func_name_sprite(const fgl_vertex_t* inV0, const fgl_vertex_t* inV1) {
	int32_t tempY0 = (inV0->y >> 16);
	int32_t tempY1 = (inV1->y >> 16);
	int32_t tempDy = (tempY1 - tempY0);
	if(tempDy <= 0)
		return;

	#ifdef _texture
		int32_t tempDv = (((inV1->v - inV0->v) << 16) / tempDy);
		int32_t tempV  = (inV0->v << 16);
		if(tempY0 < 0)
			tempV -= (tempDv * tempY0);
	#endif
	if(inV0->x > inV1->x) {
		const fgl_vertex_t* tempSwap = inV0;
		inV0 = inV1;
		inV1 = tempSwap;
	}
	int32_t tempX0 = (inV0->x >> 16);
	int32_t tempX1 = (inV1->x >> 16);
	int32_t tempDx = (tempX1 - tempX0);
	if(tempDx == 0)
		return;
	#ifdef _texture
		int32_t tempDu = (((inV1->u - inV0->u) << 16) / tempDx);
		int32_t tempU0 = (inV0->u << 16);
		if(tempX0 < 0)
			tempU0 -= (tempDu * tempX0);
	#endif
	_if_depth(uint32_t tempDepth = (_fgl_depth(((int64_t)inV0->z + inV1->z) >> 1) >> 15);)
	_color_setup(_fgl_color)

	if(tempX0 < 0)
		tempX0 = 0;
	if(tempX1 > (_fgl_clip_width >> 16))
		tempX1 = (_fgl_clip_width >> 16);
	if(tempY0 < 0)
		tempY0 = 0;
	if(tempY1 > (_fgl_clip_height >> 16))
		tempY1 = (_fgl_clip_height >> 16);
	if(tempX0 >= tempX1)
		return;

	uint32_t     tempPitch = _fgl_draw_buffer->width;
	fgl_color_t* tempLine  = &_fgl_draw_buffer->data[(tempY0 * tempPitch) + tempX0];
	int32_t      tempCount = (tempX1 - tempX0);
	int32_t      tempLeft;
	_if_depth(uintptr_t tempDepthDiff = ((uintptr_t)_fgl_depth_buffer - (uintptr_t)_fgl_draw_buffer->data);)
	#ifdef _texture
		const fgl_color_t* tempTexture = _fgl_texture->data;
		uint32_t           tempWidth   = _fgl_texture->width;
	#endif
	for(tempLeft = (tempY1 - tempY0); tempLeft > 0; tempLeft--, tempLine += tempPitch) {
		fgl_color_t* tempPtr = tempLine;
		fgl_color_t* tempEnd = (tempPtr + tempCount);
		#ifdef _texture
			const fgl_color_t* tempData = &tempTexture[(tempV >> 16) * tempWidth];
			int32_t            tempU    = tempU0;
			tempV += tempDv;
		#endif
		#if !defined(_depth) && !defined(_texture)
			_fgl_line_fill(tempPtr, tempEnd, tempColor);
		#else
			#if defined(_texture) && !defined(_depth) && !defined(_polygon_color)
				if(tempDu == 0x00010000) {
					memcpy(tempPtr, &tempData[tempU >> 16], (tempCount * sizeof(fgl_color_t)));
					continue;
				}
			#endif
			_if_depth(uint16_t* tempDepthPtr = (uint16_t*)((uintptr_t)tempPtr + tempDepthDiff);)
			// 4 pixels are read, then written.
			#ifdef _depth
				#define _read(i, texel) \
					uint32_t tempOld##i = tempDepthPtr[i]; \
					_if_texture(uint32_t tempTexel##i = (texel);)
				#define _write(i) \
					{ \
						tempDepthPtr[i] = tempDepth; \
						tempPtr[i]      = _pixel(tempTexel##i); \
					}
				#define _write_all() \
					if((tempDepth > tempOld0) | (tempDepth > tempOld1) | (tempDepth > tempOld2) | (tempDepth > tempOld3)) { \
						if(tempDepth <= tempOld0) _write(0) \
						if(tempDepth <= tempOld1) _write(1) \
						if(tempDepth <= tempOld2) _write(2) \
						if(tempDepth <= tempOld3) _write(3) \
					} else { \
						_write(0) _write(1) _write(2) _write(3) \
					}
				#define _write_one() \
					if(tempDepth <= tempOld0) _write(0)
			#else
				#define _read(i, texel) _if_texture(uint32_t tempTexel##i = (texel);)
				#define _write(i)       tempPtr[i] = _pixel(tempTexel##i);
				#define _write_all()    _write(0) _write(1) _write(2) _write(3)
				#define _write_one()    _write(0)
			#endif
			#define _next(n) \
				tempPtr += (n); \
				_if_depth(tempDepthPtr += (n);)
			// Loads what comes 16 pixels later in advance, but not after the end of the line.
			#define _run(get, next) \
				while((tempEnd - tempPtr) > 16) { \
					_if_depth(__dcache_line_fetch(&tempDepthPtr[16]);) \
					get(0) get(1) get(2) get(3) \
					__dcache_line_fetch(&tempPtr[16]); \
					_write_all() \
					next(4) \
				} \
				while((tempEnd - tempPtr) >= 4) { \
					get(0) get(1) get(2) get(3) \
					_write_all() \
					next(4) \
				} \
				while(tempPtr != tempEnd) { \
					get(0) \
					_write_one() \
					next(1) \
				}
			#ifdef _texture
				#define _get_scaled(i) \
					_read(i, tempData[tempU >> 16]) \
					tempU += tempDu;
				#define _get_direct(i) _read(i, tempData[i])
				#define _next_direct(n) \
					_next(n) \
					tempData += (n);
				if(tempDu == 0x00010000) {
					tempData += (tempU >> 16);
					_run(_get_direct, _next_direct)
				} else {
					_run(_get_scaled, _next)
				}
				#undef _get_scaled
				#undef _get_direct
				#undef _next_direct
			#else
				#define _get_color(i) _read(i, 0)
				_run(_get_color, _next)
				#undef _get_color
			#endif
			#undef _read
			#undef _write
			#undef _write_all
			#undef _write_one
			#undef _next
			#undef _run
		#endif
	}
}
#endif



#undef _if_depth
#undef _if_texture
#undef _if_vertex_color
#undef _each
#undef _each_color
#undef _pixel
#undef _color_setup

#undef _func_name_sprite
#undef _func_name_raster
#undef _depth
#undef _polygon_color
#undef _vertex_color
#undef _texture
#undef _texture_perspective
