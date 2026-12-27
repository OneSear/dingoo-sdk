/*
** strtoll(), strtoull()
**
** As strtol() and strtoul() for 64 bits. The number is built in two halves of 32 bits: GCC would call a function to multiply
** 64 bits, and another one to find out whether it becomes too large.
*/

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdlib.h>

static unsigned long long strtoxll(const char* text, char** end, unsigned int base, bool is_signed)
{
	const char* next = text;
	const char* first;
	unsigned int low = 0, high = 0;
	unsigned long long number;
	bool negative, overflow = false;

	while(isspace((unsigned char)*next))
		++next;
	negative = (*next == '-');
	if(negative || *next == '+')
		++next;
	if((base == 0 || base == 16) && *next == '0' && (next[1] == 'x' || next[1] == 'X') && isxdigit((unsigned char)next[2])) {
		base = 16;
		next += 2;
	} else if(base == 0)
		base = (*next == '0') ? 8 : 10;
	if(base < 2 || base > 36) {
		errno = EINVAL;
		base = 0; // no digit belongs to it
	}

	for(first = next;; ++next) {
		unsigned int digit = (unsigned char)*next - '0';
		if(digit > 9) {
			digit = ((unsigned char)*next | 0x20) - 'a';
			if(digit > 25)
				break;
			digit += 10;
		}
		if(digit >= base)
			break;
		number = (unsigned long long)low * base + digit;
		low = (unsigned int)number;
		number = (unsigned long long)high * base + (unsigned int)(number >> 32);
		high = (unsigned int)number;
		if((unsigned int)(number >> 32) != 0)
			overflow = true;
	}
	if(end != NULL)
		*end = (char*)(next == first ? text : next);

	number = ((unsigned long long)high << 32) | low;
	if(is_signed && number > (unsigned long long)LLONG_MAX + negative)
		overflow = true;
	if(overflow) {
		errno = ERANGE;
		return is_signed ? (unsigned long long)LLONG_MAX + negative : ULLONG_MAX;
	}
	return negative ? -number : number;
}

long long strtoll(const char* text, char** end, int base)
{
	return (long long)strtoxll(text, end, base, true);
}

unsigned long long strtoull(const char* text, char** end, int base)
{
	return strtoxll(text, end, base, false);
}
