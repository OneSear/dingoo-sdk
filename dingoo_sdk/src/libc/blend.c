#include <dingoo/fastblit.h>

#ifdef MPU_JZ4740

void _blend_rgb565(uint16_t* ioDest, const uint16_t* inSrc, int32_t inCount, uint32_t inLevel, int32_t inDestNext, int32_t inSrcNext) {
	if(!mxu_usable()) {
		__blend_16bit(ioDest, inSrc, inCount, inLevel, 0x07E0F81F, 0x07C0F83F, 1, inDestNext, inSrcNext);
		return;
	}

	uint32_t a, c;
	if((uintptr_t)ioDest & 2) {
		a = *(inSrc++);
		c = *ioDest;
		__blend_16bit_one(c, a, inLevel, 0x07E0F81F);
		*(ioDest++) = c;
		inCount--;
	}
	int32_t tempCount = (inCount & ~3);
	_mxu_blend_rgb565(ioDest, inSrc, tempCount, inLevel, (inDestNext << 1), (inSrcNext << 1));
	for(; tempCount != inCount; tempCount++) {
		a = inSrc[tempCount];
		c = ioDest[tempCount];
		__blend_16bit_one(c, a, inLevel, 0x07E0F81F);
		ioDest[tempCount] = c;
	}
}

#endif
