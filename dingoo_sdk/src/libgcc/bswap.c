/*
 * unsigned __bswapsi2(unsigned a), unsigned long long __bswapdi2(unsigned long long a): the bytes in the opposite order.
 * The compilers that have __builtin_bswap32() and __builtin_bswap64() call them, the processor having no instruction for it.
 */

static __inline__ unsigned int swap(unsigned int a)
{
	return (a >> 24) | ((a >> 8) & 0xff00) | ((a & 0xff00) << 8) | (a << 24);
}

unsigned int __bswapsi2(unsigned int a)
{
	return swap(a);
}

unsigned long long __bswapdi2(unsigned long long a)
{
	return ((unsigned long long)swap((unsigned int)a) << 32) | swap((unsigned int)(a >> 32));
}
