/*
 * int __clrsbsi2(int a), int __clrsbdi2(long long a): the number of bits that repeat the sign after the first one, 31 or 63
 * for 0 and -1. The compilers that have __builtin_clrsb() call them.
 */

int __clrsbsi2(int a)
{
	unsigned int u = (unsigned int)(a ^ (a >> 31));	/* the bits equal to the sign become zeros */

	return u ? __builtin_clz(u) - 1 : 31;
}

int __clrsbdi2(long long a)
{
	unsigned int sign = (unsigned int)((int)(a >> 32) >> 31);
	unsigned int high = (unsigned int)(a >> 32) ^ sign, low = (unsigned int)a ^ sign;

	if (high)
		return __builtin_clz(high) - 1;
	return low ? __builtin_clz(low) + 31 : 63;
}
