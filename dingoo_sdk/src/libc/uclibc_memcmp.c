/*
 * Copyright (C) 2002     Manuel Novoa III
 * Copyright (C) 2000-2005 Erik Andersen <andersen@uclibc.org>
 *
 * Licensed under the LGPL v2.1, see the file COPYING.LIB in this tarball.
 */

#ifndef __mips__ /* The one of mips32_string.S is quicker. */

#include "string.h"
#include <stdint.h>

typedef uint32_t __attribute__((may_alias)) word_t;

int memcmp(const void *s1, const void *s2, size_t n)
{
	register const unsigned char *r1 = (const unsigned char *) s1;
	register const unsigned char *r2 = (const unsigned char *) s2;
	int r = 0;

	/* Skip the equal words first, when both addresses allow it. */
	if ((((uintptr_t) r1 | (uintptr_t) r2) & 3) == 0) {
		while (n >= 4 && *(const word_t *) r1 == *(const word_t *) r2) {
			r1 += 4;
			r2 += 4;
			n -= 4;
		}
	}

	while (n-- && ((r = ((int)(*r1++)) - *r2++) == 0));

	return r;
}

#endif
