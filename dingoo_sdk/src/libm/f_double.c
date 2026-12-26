/* The float functions that have no version with integers: they call the double ones */
#include "math.h"

/* An application that already has its own keeps it. */
#define WEAK __attribute__((weak))

WEAK float coshf(float x)
{
	return (float)cosh(x);
}

WEAK float sinhf(float x)
{
	return (float)sinh(x);
}

WEAK float tanhf(float x)
{
	return (float)tanh(x);
}
