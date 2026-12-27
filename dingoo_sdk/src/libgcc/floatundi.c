/*
 * double __floatundidf(unsigned long long a), float __floatundisf(unsigned long long a): an unsigned 64-bit integer as a
 * floating point number, the nearest one, or the one with an even last bit when two are as near. The newer compilers call
 * them. GCC 4.1 converts the integer as a signed one, then adds 2^64 if the result is negative.
 */

double __floatundidf(unsigned long long a)
{
	unsigned int high = (unsigned int)(a >> 32), low = (unsigned int)a, zeros, half, more;
	union {
		double d;
		unsigned long long u;
	} r;

	if (high == 0)
		return (double)low;	/* __floatunsidf(): 32 bits fit */

	/* a * 2^zeros has its first bit set: 53 bits make the number, the next one is one half, the others are the rest */
	zeros = __builtin_clz(high);
	high = (high << zeros) | (low >> 1 >> (31 - zeros));
	low <<= zeros;
	half = (low >> 10) & 1;
	more = ((low & 0x3ff) != 0) | ((low >> 11) & 1);	/* more than one half, or an odd number */
	low = ((low >> 11) | (high << 21)) + (half & more);
	high = (high >> 11) + (low < (half & more));
	/* The first bit of the number adds 1 to the exponent, and a carry adds 1 again */
	r.u = ((unsigned long long)(((1085 - zeros) << 20) + high) << 32) | low;
	return r.d;
}

float __floatundisf(unsigned long long a)
{
	unsigned int high = (unsigned int)(a >> 32), low = (unsigned int)a, zeros, half, more;
	union {
		float f;
		unsigned int u;
	} r;

	if (high == 0)
		return (float)low;	/* __floatunsisf() */

	/* The same with 24 bits */
	zeros = __builtin_clz(high);
	high = (high << zeros) | (low >> 1 >> (31 - zeros));
	low <<= zeros;
	half = (high >> 7) & 1;
	more = (((high & 0x7f) | low) != 0) | ((high >> 8) & 1);
	r.u = ((189 - zeros) << 23) + (high >> 8) + (half & more);
	return r.f;
}
