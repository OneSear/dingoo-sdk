/* inffast.h -- header to use inffast.c
 * Copyright (C) 1995-2003, 2010 Mark Adler
 * For conditions of distribution and use, see copyright notice in zlib.h
 */

/* WARNING: this file should *not* be used by applications. It is
   part of the implementation of the compression library and is
   subject to change. Applications should only use zlib.h.
 */

/* inffast_mips.S has the loop of inflate_fast() */
#if defined(__mips__) && !defined(NO_ASMINF) && !defined(INFLATE_STRICT) && \
    !defined(INFLATE_ALLOW_INVALID_DISTANCE_TOOFAR_ARRR)
#  define ASMINF
#endif

/* Smallest strm->avail_in for inflate_fast() */
#ifdef ASMINF
#  define INFLATE_FAST_IN 15
#else
#  define INFLATE_FAST_IN 6
#endif

void ZLIB_INTERNAL inflate_fast OF((z_streamp strm, unsigned start));
