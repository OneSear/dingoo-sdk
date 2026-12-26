/* float log10f(float x) */
#include "f_explog.h"

float log10f(float x)
{
	return _logf_times(x, 0x6f2dec55); /* 1 / ln(10) */
}
