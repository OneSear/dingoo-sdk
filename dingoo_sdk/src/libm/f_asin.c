/* float asinf(float x), float acosf(float x) */
#include "math.h"

float asinf(float x)
{
	return atan2f(x, sqrtf((1.0f - x) * (1.0f + x)));
}

float acosf(float x)
{
	return atan2f(sqrtf((1.0f - x) * (1.0f + x)), x);
}
