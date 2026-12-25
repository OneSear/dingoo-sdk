#include "fixmath.h"



uint32_t uint32_log2(uint32_t inVal) {
	if(inVal == 0)
		return 0;
	uint32_t tempOut = 0;
	if(inVal >= (1 << 16)) { inVal >>= 16; tempOut += 16; }
	if(inVal >= (1 <<  8)) { inVal >>=  8; tempOut +=  8; }
	if(inVal >= (1 <<  4)) { inVal >>=  4; tempOut +=  4; }
	if(inVal >= (1 <<  2)) { inVal >>=  2; tempOut +=  2; }
	if(inVal >= (1 <<  1)) {               tempOut +=  1; }
	return tempOut;
}




// Sine of 1024 angles spread over a whole turn, then the first one again.
static const int32_t _fix16_sin_table[1025] = {
	     0,    402,    804,   1206,   1608,   2010,   2412,   2814,   3216,   3617,   4019,   4420,   4821,   5222,   5623,   6023,
	  6424,   6824,   7224,   7623,   8022,   8421,   8820,   9218,   9616,  10014,  10411,  10808,  11204,  11600,  11996,  12391,
	 12785,  13180,  13573,  13966,  14359,  14751,  15143,  15534,  15924,  16314,  16703,  17091,  17479,  17867,  18253,  18639,
	 19024,  19409,  19792,  20175,  20557,  20939,  21320,  21699,  22078,  22457,  22834,  23210,  23586,  23961,  24335,  24708,
	 25080,  25451,  25821,  26190,  26558,  26925,  27291,  27656,  28020,  28383,  28745,  29106,  29466,  29824,  30182,  30538,
	 30893,  31248,  31600,  31952,  32303,  32652,  33000,  33347,  33692,  34037,  34380,  34721,  35062,  35401,  35738,  36075,
	 36410,  36744,  37076,  37407,  37736,  38064,  38391,  38716,  39040,  39362,  39683,  40002,  40320,  40636,  40951,  41264,
	 41576,  41886,  42194,  42501,  42806,  43110,  43412,  43713,  44011,  44308,  44604,  44898,  45190,  45480,  45769,  46056,
	 46341,  46624,  46906,  47186,  47464,  47741,  48015,  48288,  48559,  48828,  49095,  49361,  49624,  49886,  50146,  50404,
	 50660,  50914,  51166,  51417,  51665,  51911,  52156,  52398,  52639,  52878,  53114,  53349,  53581,  53812,  54040,  54267,
	 54491,  54714,  54934,  55152,  55368,  55582,  55794,  56004,  56212,  56418,  56621,  56823,  57022,  57219,  57414,  57607,
	 57798,  57986,  58172,  58356,  58538,  58718,  58896,  59071,  59244,  59415,  59583,  59750,  59914,  60075,  60235,  60392,
	 60547,  60700,  60851,  60999,  61145,  61288,  61429,  61568,  61705,  61839,  61971,  62101,  62228,  62353,  62476,  62596,
	 62714,  62830,  62943,  63054,  63162,  63268,  63372,  63473,  63572,  63668,  63763,  63854,  63944,  64031,  64115,  64197,
	 64277,  64354,  64429,  64501,  64571,  64639,  64704,  64766,  64827,  64884,  64940,  64993,  65043,  65091,  65137,  65180,
	 65220,  65259,  65294,  65328,  65358,  65387,  65413,  65436,  65457,  65476,  65492,  65505,  65516,  65525,  65531,  65535,
	 65536,  65535,  65531,  65525,  65516,  65505,  65492,  65476,  65457,  65436,  65413,  65387,  65358,  65328,  65294,  65259,
	 65220,  65180,  65137,  65091,  65043,  64993,  64940,  64884,  64827,  64766,  64704,  64639,  64571,  64501,  64429,  64354,
	 64277,  64197,  64115,  64031,  63944,  63854,  63763,  63668,  63572,  63473,  63372,  63268,  63162,  63054,  62943,  62830,
	 62714,  62596,  62476,  62353,  62228,  62101,  61971,  61839,  61705,  61568,  61429,  61288,  61145,  60999,  60851,  60700,
	 60547,  60392,  60235,  60075,  59914,  59750,  59583,  59415,  59244,  59071,  58896,  58718,  58538,  58356,  58172,  57986,
	 57798,  57607,  57414,  57219,  57022,  56823,  56621,  56418,  56212,  56004,  55794,  55582,  55368,  55152,  54934,  54714,
	 54491,  54267,  54040,  53812,  53581,  53349,  53114,  52878,  52639,  52398,  52156,  51911,  51665,  51417,  51166,  50914,
	 50660,  50404,  50146,  49886,  49624,  49361,  49095,  48828,  48559,  48288,  48015,  47741,  47464,  47186,  46906,  46624,
	 46341,  46056,  45769,  45480,  45190,  44898,  44604,  44308,  44011,  43713,  43412,  43110,  42806,  42501,  42194,  41886,
	 41576,  41264,  40951,  40636,  40320,  40002,  39683,  39362,  39040,  38716,  38391,  38064,  37736,  37407,  37076,  36744,
	 36410,  36075,  35738,  35401,  35062,  34721,  34380,  34037,  33692,  33347,  33000,  32652,  32303,  31952,  31600,  31248,
	 30893,  30538,  30182,  29824,  29466,  29106,  28745,  28383,  28020,  27656,  27291,  26925,  26558,  26190,  25821,  25451,
	 25080,  24708,  24335,  23961,  23586,  23210,  22834,  22457,  22078,  21699,  21320,  20939,  20557,  20175,  19792,  19409,
	 19024,  18639,  18253,  17867,  17479,  17091,  16703,  16314,  15924,  15534,  15143,  14751,  14359,  13966,  13573,  13180,
	 12785,  12391,  11996,  11600,  11204,  10808,  10411,  10014,   9616,   9218,   8820,   8421,   8022,   7623,   7224,   6824,
	  6424,   6023,   5623,   5222,   4821,   4420,   4019,   3617,   3216,   2814,   2412,   2010,   1608,   1206,    804,    402,
	     0,   -402,   -804,  -1206,  -1608,  -2010,  -2412,  -2814,  -3216,  -3617,  -4019,  -4420,  -4821,  -5222,  -5623,  -6023,
	 -6424,  -6824,  -7224,  -7623,  -8022,  -8421,  -8820,  -9218,  -9616, -10014, -10411, -10808, -11204, -11600, -11996, -12391,
	-12785, -13180, -13573, -13966, -14359, -14751, -15143, -15534, -15924, -16314, -16703, -17091, -17479, -17867, -18253, -18639,
	-19024, -19409, -19792, -20175, -20557, -20939, -21320, -21699, -22078, -22457, -22834, -23210, -23586, -23961, -24335, -24708,
	-25080, -25451, -25821, -26190, -26558, -26925, -27291, -27656, -28020, -28383, -28745, -29106, -29466, -29824, -30182, -30538,
	-30893, -31248, -31600, -31952, -32303, -32652, -33000, -33347, -33692, -34037, -34380, -34721, -35062, -35401, -35738, -36075,
	-36410, -36744, -37076, -37407, -37736, -38064, -38391, -38716, -39040, -39362, -39683, -40002, -40320, -40636, -40951, -41264,
	-41576, -41886, -42194, -42501, -42806, -43110, -43412, -43713, -44011, -44308, -44604, -44898, -45190, -45480, -45769, -46056,
	-46341, -46624, -46906, -47186, -47464, -47741, -48015, -48288, -48559, -48828, -49095, -49361, -49624, -49886, -50146, -50404,
	-50660, -50914, -51166, -51417, -51665, -51911, -52156, -52398, -52639, -52878, -53114, -53349, -53581, -53812, -54040, -54267,
	-54491, -54714, -54934, -55152, -55368, -55582, -55794, -56004, -56212, -56418, -56621, -56823, -57022, -57219, -57414, -57607,
	-57798, -57986, -58172, -58356, -58538, -58718, -58896, -59071, -59244, -59415, -59583, -59750, -59914, -60075, -60235, -60392,
	-60547, -60700, -60851, -60999, -61145, -61288, -61429, -61568, -61705, -61839, -61971, -62101, -62228, -62353, -62476, -62596,
	-62714, -62830, -62943, -63054, -63162, -63268, -63372, -63473, -63572, -63668, -63763, -63854, -63944, -64031, -64115, -64197,
	-64277, -64354, -64429, -64501, -64571, -64639, -64704, -64766, -64827, -64884, -64940, -64993, -65043, -65091, -65137, -65180,
	-65220, -65259, -65294, -65328, -65358, -65387, -65413, -65436, -65457, -65476, -65492, -65505, -65516, -65525, -65531, -65535,
	-65536, -65535, -65531, -65525, -65516, -65505, -65492, -65476, -65457, -65436, -65413, -65387, -65358, -65328, -65294, -65259,
	-65220, -65180, -65137, -65091, -65043, -64993, -64940, -64884, -64827, -64766, -64704, -64639, -64571, -64501, -64429, -64354,
	-64277, -64197, -64115, -64031, -63944, -63854, -63763, -63668, -63572, -63473, -63372, -63268, -63162, -63054, -62943, -62830,
	-62714, -62596, -62476, -62353, -62228, -62101, -61971, -61839, -61705, -61568, -61429, -61288, -61145, -60999, -60851, -60700,
	-60547, -60392, -60235, -60075, -59914, -59750, -59583, -59415, -59244, -59071, -58896, -58718, -58538, -58356, -58172, -57986,
	-57798, -57607, -57414, -57219, -57022, -56823, -56621, -56418, -56212, -56004, -55794, -55582, -55368, -55152, -54934, -54714,
	-54491, -54267, -54040, -53812, -53581, -53349, -53114, -52878, -52639, -52398, -52156, -51911, -51665, -51417, -51166, -50914,
	-50660, -50404, -50146, -49886, -49624, -49361, -49095, -48828, -48559, -48288, -48015, -47741, -47464, -47186, -46906, -46624,
	-46341, -46056, -45769, -45480, -45190, -44898, -44604, -44308, -44011, -43713, -43412, -43110, -42806, -42501, -42194, -41886,
	-41576, -41264, -40951, -40636, -40320, -40002, -39683, -39362, -39040, -38716, -38391, -38064, -37736, -37407, -37076, -36744,
	-36410, -36075, -35738, -35401, -35062, -34721, -34380, -34037, -33692, -33347, -33000, -32652, -32303, -31952, -31600, -31248,
	-30893, -30538, -30182, -29824, -29466, -29106, -28745, -28383, -28020, -27656, -27291, -26925, -26558, -26190, -25821, -25451,
	-25080, -24708, -24335, -23961, -23586, -23210, -22834, -22457, -22078, -21699, -21320, -20939, -20557, -20175, -19792, -19409,
	-19024, -18639, -18253, -17867, -17479, -17091, -16703, -16314, -15924, -15534, -15143, -14751, -14359, -13966, -13573, -13180,
	-12785, -12391, -11996, -11600, -11204, -10808, -10411, -10014,  -9616,  -9218,  -8820,  -8421,  -8022,  -7623,  -7224,  -6824,
	 -6424,  -6023,  -5623,  -5222,  -4821,  -4420,  -4019,  -3617,  -3216,  -2814,  -2412,  -2010,  -1608,  -1206,   -804,   -402,
	     0
	};



const fix16_t fix16_pi  = 205887;
const fix16_t fix16_e   = 178145;
const fix16_t fix16_one = 0x00010000;



double fix16_to_dbl(const fix16_t inVal) {
	return ((double)inVal / 65536.0);
}

fix16_t fix16_from_dbl(const double inVal) {
	return (fix16_t)(inVal * 65536.0);
}

float fix16_to_float(const fix16_t inVal) {
	return ((float)inVal / 65536.0f);
}

fix16_t fix16_from_float(const float inVal) {
	return (fix16_t)(inVal * 65536.0f);
}

int32_t fix16_to_int(const fix16_t inVal) {
	return ((inVal + 0x00008000) >> 16);
}

fix16_t fix16_from_int(const int32_t inVal) {
	return (inVal << 16);
}



fix16_t fix16_sadd(fix16_t inArg0, fix16_t inArg1) {
	fix16_t tempResult = (inArg0 + inArg1);
	if((tempResult > 0) && (inArg0 < 0) && (inArg1 < 0))
		return 0x80000000;
	if((tempResult < 0) && (inArg0 > 0) && (inArg1 > 0))
		return 0x7FFFFFFF;
	return tempResult;
}

fix16_t fix16_mul(fix16_t inArg0, fix16_t inArg1) {
	int64_t tempResult = ((int64_t)inArg0 * (int64_t)inArg1) + 0x00008000;
	tempResult >>= 16;
	return tempResult;
}

fix16_t fix16_smul(fix16_t inArg0, fix16_t inArg1) {
	int64_t tempResult = ((int64_t)inArg0 * (int64_t)inArg1) + 0x00008000;
	tempResult >>= 16;
	if(tempResult < fix16_MIN)
		return fix16_MIN;
	if(tempResult > fix16_MAX)
		return fix16_MAX;
	return tempResult;
}

// Divides a 64 bit number by a 32 bit one, in two steps of 16 bits: quicker than the 64 bit division of the compiler.
// The quotient has to fit in 32 bits, so inHigh has to be less than inDiv. From divlu() in Hacker's Delight, by H. S. Warren.
static uint32_t _fix16_udiv64(uint32_t inHigh, uint32_t inLow, uint32_t inDiv) {
	if(inHigh == 0)
		return (inLow / inDiv);

	uint32_t tempShift = __builtin_clz(inDiv);
	if(tempShift != 0) {
		inDiv <<= tempShift;
		inHigh  = ((inHigh << tempShift) | (inLow >> (32 - tempShift)));
		inLow <<= tempShift;
	}
	uint32_t tempDivHigh = (inDiv >> 16);
	uint32_t tempDivLow  = (inDiv & 0xFFFF);

	// Each step makes a quotient that is at most 2 too large.
	uint32_t tempOut   = (inHigh / tempDivHigh);
	uint32_t tempRest  = (inHigh - (tempOut * tempDivHigh));
	uint32_t tempDigit = (inLow >> 16);
	while((tempOut >= 0x10000) || ((tempOut * tempDivLow) > ((tempRest << 16) | tempDigit))) {
		tempOut--;
		tempRest += tempDivHigh;
		if(tempRest >= 0x10000)
			break;
	}
	inHigh = ((inHigh << 16) + tempDigit - (tempOut * inDiv));

	uint32_t tempOutLow = (inHigh / tempDivHigh);
	tempRest  = (inHigh - (tempOutLow * tempDivHigh));
	tempDigit = (inLow & 0xFFFF);
	while((tempOutLow >= 0x10000) || ((tempOutLow * tempDivLow) > ((tempRest << 16) | tempDigit))) {
		tempOutLow--;
		tempRest += tempDivHigh;
		if(tempRest >= 0x10000)
			break;
	}
	return ((tempOut << 16) + tempOutLow);
}

fix16_t fix16_div(fix16_t inArg0, fix16_t inArg1) {
	int64_t  tempNum  = (((int64_t)inArg0 << 16) + (inArg1 >> 1));
	uint64_t tempAbs  = (tempNum < 0 ? -(uint64_t)tempNum : (uint64_t)tempNum);
	uint32_t tempDiv  = (inArg1 < 0 ? -(uint32_t)inArg1 : (uint32_t)inArg1);
	uint32_t tempHigh = (tempAbs >> 32);
	if(tempHigh >= tempDiv)
		tempHigh %= tempDiv; // The result is too large: only its low bits are kept.
	uint32_t tempOut  = _fix16_udiv64(tempHigh, tempAbs, tempDiv);
	return (((tempNum < 0) != (inArg1 < 0)) ? -tempOut : tempOut);
}

fix16_t fix16_sdiv(fix16_t inArg0, fix16_t inArg1) {
	if(inArg1 == 0) {
		if(inArg0 < 0)
			return fix16_MIN;
		return fix16_MAX;
	}
	int64_t  tempNum      = (((int64_t)inArg0 << 16) + (inArg1 >> 1));
	uint64_t tempAbs      = (tempNum < 0 ? -(uint64_t)tempNum : (uint64_t)tempNum);
	uint32_t tempDiv      = (inArg1 < 0 ? -(uint32_t)inArg1 : (uint32_t)inArg1);
	uint32_t tempHigh     = (tempAbs >> 32);
	bool     tempNegative = ((tempNum < 0) != (inArg1 < 0));
	uint32_t tempOut      = (tempHigh >= tempDiv ? 0xFFFFFFFF : _fix16_udiv64(tempHigh, tempAbs, tempDiv));
	if(tempNegative)
		return (tempOut >= 0x80000000 ? fix16_MIN : -(fix16_t)tempOut);
	return (tempOut >= 0x80000000 ? fix16_MAX : (fix16_t)tempOut);
}



// The angle is a fraction of a turn, on 32 bits.
static fix16_t _fix16_sin_turn(uint32_t inTurn) {
	const int32_t* tempTable = &_fix16_sin_table[inTurn >> 22];
	int32_t        tempFract = ((inTurn >> 6) & 0xFFFF);
	return (tempTable[0] + ((((tempTable[1] - tempTable[0]) * tempFract) + 0x8000) >> 16));
}

// Turns radians into a fraction of a turn: 683565276 is 2^32 / (2 * pi).
#define _fix16_turn(inAngle) ((uint32_t)(((int64_t)(inAngle) * 683565276) >> 16))

fix16_t fix16_sin(fix16_t inAngle) {
	return _fix16_sin_turn(_fix16_turn(inAngle));
}

fix16_t fix16_cos(fix16_t inAngle) {
	return _fix16_sin_turn(_fix16_turn(inAngle) + 0x40000000);
}

fix16_t fix16_tan(fix16_t inAngle) {
	return fix16_sdiv(fix16_sin(inAngle), fix16_cos(inAngle)); // The cosine may be 0.
}

/* The four functions below come from libfixmath (https://github.com/PetteriAimonen/libfixmath, commit 27afec4),
   see LICENSE.libfixmath. The error on the angle is at most 0.0103 radians (0.6 degrees). */

fix16_t fix16_asin(fix16_t inValue) {
	if((inValue > fix16_one) || (inValue < -fix16_one))
		return 0;

	// The formula below would divide by zero.
	if(inValue == fix16_one)
		return (fix16_pi >> 1);
	if(inValue == -fix16_one)
		return -(fix16_pi >> 1);

	fix16_t tempOut;
	tempOut = (fix16_one - fix16_mul(inValue, inValue));
	tempOut = fix16_div(inValue, fix16_sqrt(tempOut));
	return fix16_atan(tempOut);
}

fix16_t fix16_acos(fix16_t inValue) {
	return ((fix16_pi >> 1) - fix16_asin(inValue));
}

fix16_t fix16_atan(fix16_t inValue) {
	return fix16_atan2(inValue, fix16_one);
}

fix16_t fix16_atan2(fix16_t inY, fix16_t inX) {
	if((inX == 0) && (inY == 0))
		return 0;

	fix16_t tempX = inX;
	fix16_t tempY = inY;
	uint32_t tempAbsX = ((inX < 0) ? -(uint32_t)inX : (uint32_t)inX);
	uint32_t tempAbsY = ((inY < 0) ? -(uint32_t)inY : (uint32_t)inY);

	// Scale large coordinates to keep sums representable.
	if((tempAbsX > (uint32_t)fix16_MAX) || (tempAbsY > (uint32_t)fix16_MAX - tempAbsX)) {
		if(tempAbsX / 2 + tempAbsY / 2 > (uint32_t)fix16_MAX) {
			tempX /= 4;
			tempY /= 4;
		} else {
			tempX /= 2;
			tempY /= 2;
		}
	}
	if(tempY < 0)
		tempY = -tempY;

	fix16_t tempOut, tempRatio;
	if(inX >= 0) {
		tempRatio = fix16_div((tempX - tempY), (tempX + tempY));
		tempOut = 0x0000C910; // pi / 4 (libfixmath rounds it down, which gives -1/65536 instead of 0 if inY is 0)
	} else {
		tempRatio = fix16_div((tempX + tempY), (tempY - tempX));
		tempOut = 0x00025B2F; // 3 * pi / 4
	}
	tempOut -= fix16_mul(0x0000FB50, tempRatio);
	tempOut += fix16_mul(0x00003240, fix16_mul(fix16_mul(tempRatio, tempRatio), tempRatio));

	return ((inY < 0) ? -tempOut : tempOut);
}



fix16_t fix16_sqrt(fix16_t inValue) {
	if(inValue <= 0)
		return 0;

	// The first pass finds the high 16 bits of the result, then the second one finds the others: 32 bits are enough.
	uint32_t tempNum = inValue;
	uint32_t tempOut = 0;
	uint32_t tempBit = (1u << ((31 - __builtin_clz(tempNum)) & ~1));
	uint32_t i;
	for(i = 0; i < 2; i++) {
		for(; tempBit != 0; tempBit >>= 2) {
			uint32_t tempSum = (tempOut + tempBit);
			tempOut >>= 1;
			if(tempNum >= tempSum) {
				tempNum -= tempSum;
				tempOut += tempBit;
			}
		}
		if(i == 0) {
			if(tempNum <= 0xFFFF) {
				tempNum <<= 16;
				tempOut <<= 16;
			} else {
				// What is left would not fit in 32 bits. The next bit of the result is known to be 1, so set it now:
				// (x + 1/2)^2 = x^2 + x + 1/4.
				tempNum -= tempOut;
				tempNum  = ((tempNum << 16) - 0x4000);
				tempOut  = ((tempOut << 16) + 0x8000);
			}
			tempBit = (1 << 14);
		}
	}
	return tempOut;
}

fix16_t fix16_lerp16(fix16_t inArg0, fix16_t inArg1, uint16_t inFract) {
	int64_t tempOut;
	tempOut   = ((int64_t)inArg0 * (fix16_one - inFract));
	tempOut  += ((int64_t)inArg1 * inFract);
	tempOut >>= 16;
	return (fix16_t)tempOut;
}






fract32_t fract32_create(uint32_t inNumerator, uint32_t inDenominator) {
	if(inDenominator <= inNumerator)
		return 0xFFFFFFFF;
	uint32_t tempMod = (inNumerator % inDenominator);
	uint32_t tempDiv = (0xFFFFFFFF / (inDenominator - 1));
	return (tempMod * tempDiv);
}

fract32_t fract32_invert(fract32_t inFract) {
	return (0xFFFFFFFF - inFract);
}

uint32_t fract32_usmul(uint32_t inVal, fract32_t inFract) {
	return (uint32_t)(((uint64_t)inVal * (uint64_t)inFract) >> 32);
}

int32_t fract32_smul(int32_t inVal, fract32_t inFract) {
	if(inVal < 0)
		return -fract32_usmul(-inVal, inFract);
	return fract32_usmul(inVal, inFract);
}
