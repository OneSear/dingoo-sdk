/* Copyright (C) 2004-2006 Manuel Novoa III <mjn3@uclibc.org>
 *
 * Licensed under the LGPL v2.1, see the file COPYING.LIB in this tarball.
 */

/* This code is derived from a public domain shell sort routine by
 * Ray Gardner and found in Bob Stout's snippets collection.  The
 * original code is included below in an #if 0/#endif block.
 *
 * I modified it to avoid the possibility of overflow in the wgap
 * calculation, as well as to reduce the generated code size with
 * bcc and gcc. */

#include <stdlib.h>
#include <stdint.h>

typedef uint32_t __attribute__((may_alias)) _qsort_word_t;

static __attribute__((noinline)) void _qsort_swap(char *a, char *b, size_t width)
{
	char tmp;

	do {
		tmp = *a;
		*a++ = *b;
		*b++ = tmp;
	} while (--width);
}

void qsort(void  *base,
           size_t nel,
           size_t width,
           int (*comp)(const void *, const void *))
{
	size_t wgap, k;
	char *i, *a, *b, *first, *end;
	int words;

	if ((nel > 1) && (width > 0)) {
		//assert(nel <= ((size_t)(-1)) / width); /* check for overflow */
		wgap = 0;
		do {
			wgap = 3 * wgap + 1;
		} while (wgap < (nel-1)/3);
		/* From the above, we know that either wgap == 1 < nel or */
		/* ((wgap-1)/3 < (int) ((nel-1)/3) <= (nel-1)/3 ==> wgap <  nel. */
		wgap *= width;			/* So this can not overflow if wnel doesn't. */
		end = (char *)base + nel * width;
		/* Pointers, integers and most of the structures are swapped by words. */
		words = ((((uintptr_t)base | width) & 3) == 0);
		do {
			i = first = (char *)base + wgap;
			do {
				b = i;
				do {
					a = b - wgap;
					if ((*comp)(a, b) <= 0) {
						break;
					}
					if (words) {
						_qsort_word_t *wa = (_qsort_word_t *)a;
						_qsort_word_t *wb = (_qsort_word_t *)b;
						uint32_t tmpa = *wa;
						uint32_t tmpb = *wb;
						k = width - 4;
						*wa = tmpb;
						*wb = tmpa;
						for ( ; k; k -= 4) {
							tmpa = *++wa;
							tmpb = *++wb;
							*wa = tmpb;
							*wb = tmpa;
						}
					} else {
						_qsort_swap(a, b, width);
					}
					b = a;
					/* The compiler must not make other pointers from this one: it would run out of registers. */
					__asm__ ("" : "+r"(b));
				} while (b >= first);
				i += width;
			} while (i < end);
			wgap = (wgap - width)/3;
		} while (wgap);
	}
}
