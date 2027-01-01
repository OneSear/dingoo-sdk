/*
 * libmad - MPEG audio decoder library
 * Copyright (C) 2000-2004 Underbit Technologies, Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 *
 * $Id: layer3.c,v 1.43 2004/01/23 09:41:32 rob Exp $
 */

# ifdef HAVE_CONFIG_H
#  include "config.h"
# endif

# include "global.h"

# if defined(MPU_JZ4740)
#  include <dingoo/cache.h>
# else
#  define __dcache_line_fetch(ptr)  ((void) (ptr))
# endif

# include <stdlib.h>
# include <string.h>

# ifdef HAVE_ASSERT_H
#  include <assert.h>
# endif

# ifdef HAVE_LIMITS_H
#  include <limits.h>
# else
#  define CHAR_BIT  8
# endif

# include "fixed.h"
# include "bit.h"
# include "stream.h"
# include "frame.h"
# include "huffman.h"
# include "layer3.h"

/* --- Layer III ----------------------------------------------------------- */

enum {
  count1table_select = 0x01,
  scalefac_scale     = 0x02,
  preflag	     = 0x04,
  mixed_block_flag   = 0x08
};

enum {
  I_STEREO  = 0x1,
  MS_STEREO = 0x2
};

struct sideinfo {
  unsigned int main_data_begin;
  unsigned int private_bits;

  unsigned char scfsi[2];

  struct granule {
    struct channel {
      /* from side info */
      unsigned short part2_3_length;
      unsigned short big_values;
      unsigned short global_gain;
      unsigned short scalefac_compress;

      unsigned char flags;
      unsigned char block_type;
      unsigned char table_select[3];
      unsigned char subblock_gain[3];
      unsigned char region0_count;
      unsigned char region1_count;

      /* from main_data */
      unsigned char scalefac[39];	/* scalefac_l and/or scalefac_s */

      unsigned short lines;	/* the lines from this one to 576 are zero */
    } ch[2];
  } gr[2];
};

/*
 * scalefactor bit lengths
 * derived from section 2.4.2.7 of ISO/IEC 11172-3
 */
static
struct {
  unsigned char slen1;
  unsigned char slen2;
} const sflen_table[16] = {
  { 0, 0 }, { 0, 1 }, { 0, 2 }, { 0, 3 },
  { 3, 0 }, { 1, 1 }, { 1, 2 }, { 1, 3 },
  { 2, 1 }, { 2, 2 }, { 2, 3 }, { 3, 1 },
  { 3, 2 }, { 3, 3 }, { 4, 2 }, { 4, 3 }
};

/*
 * number of LSF scalefactor band values
 * derived from section 2.4.3.2 of ISO/IEC 13818-3
 */
static
unsigned char const nsfb_table[6][3][4] = {
  { {  6,  5,  5, 5 },
    {  9,  9,  9, 9 },
    {  6,  9,  9, 9 } },

  { {  6,  5,  7, 3 },
    {  9,  9, 12, 6 },
    {  6,  9, 12, 6 } },

  { { 11, 10,  0, 0 },
    { 18, 18,  0, 0 },
    { 15, 18,  0, 0 } },

  { {  7,  7,  7, 0 },
    { 12, 12, 12, 0 },
    {  6, 15, 12, 0 } },

  { {  6,  6,  6, 3 },
    { 12,  9,  9, 6 },
    {  6, 12,  9, 6 } },

  { {  8,  8,  5, 0 },
    { 15, 12,  9, 0 },
    {  6, 18,  9, 0 } }
};

/*
 * MPEG-1 scalefactor band widths
 * derived from Table B.8 of ISO/IEC 11172-3
 */
static
unsigned char const sfb_48000_long[] = {
   4,  4,  4,  4,  4,  4,  6,  6,  6,   8,  10,
  12, 16, 18, 22, 28, 34, 40, 46, 54,  54, 192
};

static
unsigned char const sfb_44100_long[] = {
   4,  4,  4,  4,  4,  4,  6,  6,  8,   8,  10,
  12, 16, 20, 24, 28, 34, 42, 50, 54,  76, 158
};

static
unsigned char const sfb_32000_long[] = {
   4,  4,  4,  4,  4,  4,  6,  6,  8,  10,  12,
  16, 20, 24, 30, 38, 46, 56, 68, 84, 102,  26
};

static
unsigned char const sfb_48000_short[] = {
   4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  6,
   6,  6,  6,  6,  6, 10, 10, 10, 12, 12, 12, 14, 14,
  14, 16, 16, 16, 20, 20, 20, 26, 26, 26, 66, 66, 66
};

static
unsigned char const sfb_44100_short[] = {
   4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  6,
   6,  6,  8,  8,  8, 10, 10, 10, 12, 12, 12, 14, 14,
  14, 18, 18, 18, 22, 22, 22, 30, 30, 30, 56, 56, 56
};

static
unsigned char const sfb_32000_short[] = {
   4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  6,
   6,  6,  8,  8,  8, 12, 12, 12, 16, 16, 16, 20, 20,
  20, 26, 26, 26, 34, 34, 34, 42, 42, 42, 12, 12, 12
};

static
unsigned char const sfb_48000_mixed[] = {
  /* long */   4,  4,  4,  4,  4,  4,  6,  6,
  /* short */  4,  4,  4,  6,  6,  6,  6,  6,  6, 10,
              10, 10, 12, 12, 12, 14, 14, 14, 16, 16,
              16, 20, 20, 20, 26, 26, 26, 66, 66, 66
};

static
unsigned char const sfb_44100_mixed[] = {
  /* long */   4,  4,  4,  4,  4,  4,  6,  6,
  /* short */  4,  4,  4,  6,  6,  6,  8,  8,  8, 10,
              10, 10, 12, 12, 12, 14, 14, 14, 18, 18,
              18, 22, 22, 22, 30, 30, 30, 56, 56, 56
};

static
unsigned char const sfb_32000_mixed[] = {
  /* long */   4,  4,  4,  4,  4,  4,  6,  6,
  /* short */  4,  4,  4,  6,  6,  6,  8,  8,  8, 12,
              12, 12, 16, 16, 16, 20, 20, 20, 26, 26,
              26, 34, 34, 34, 42, 42, 42, 12, 12, 12
};

/*
 * MPEG-2 scalefactor band widths
 * derived from Table B.2 of ISO/IEC 13818-3
 */
static
unsigned char const sfb_24000_long[] = {
   6,  6,  6,  6,  6,  6,  8, 10, 12,  14,  16,
  18, 22, 26, 32, 38, 46, 54, 62, 70,  76,  36
};

static
unsigned char const sfb_22050_long[] = {
   6,  6,  6,  6,  6,  6,  8, 10, 12,  14,  16,
  20, 24, 28, 32, 38, 46, 52, 60, 68,  58,  54
};

# define sfb_16000_long  sfb_22050_long

static
unsigned char const sfb_24000_short[] = {
   4,  4,  4,  4,  4,  4,  4,  4,  4,  6,  6,  6,  8,
   8,  8, 10, 10, 10, 12, 12, 12, 14, 14, 14, 18, 18,
  18, 24, 24, 24, 32, 32, 32, 44, 44, 44, 12, 12, 12
};

static
unsigned char const sfb_22050_short[] = {
   4,  4,  4,  4,  4,  4,  4,  4,  4,  6,  6,  6,  6,
   6,  6,  8,  8,  8, 10, 10, 10, 14, 14, 14, 18, 18,
  18, 26, 26, 26, 32, 32, 32, 42, 42, 42, 18, 18, 18
};

static
unsigned char const sfb_16000_short[] = {
   4,  4,  4,  4,  4,  4,  4,  4,  4,  6,  6,  6,  8,
   8,  8, 10, 10, 10, 12, 12, 12, 14, 14, 14, 18, 18,
  18, 24, 24, 24, 30, 30, 30, 40, 40, 40, 18, 18, 18
};

static
unsigned char const sfb_24000_mixed[] = {
  /* long */   6,  6,  6,  6,  6,  6,
  /* short */  6,  6,  6,  8,  8,  8, 10, 10, 10, 12,
              12, 12, 14, 14, 14, 18, 18, 18, 24, 24,
              24, 32, 32, 32, 44, 44, 44, 12, 12, 12
};

static
unsigned char const sfb_22050_mixed[] = {
  /* long */   6,  6,  6,  6,  6,  6,
  /* short */  6,  6,  6,  6,  6,  6,  8,  8,  8, 10,
              10, 10, 14, 14, 14, 18, 18, 18, 26, 26,
              26, 32, 32, 32, 42, 42, 42, 18, 18, 18
};

static
unsigned char const sfb_16000_mixed[] = {
  /* long */   6,  6,  6,  6,  6,  6,
  /* short */  6,  6,  6,  8,  8,  8, 10, 10, 10, 12,
              12, 12, 14, 14, 14, 18, 18, 18, 24, 24,
              24, 30, 30, 30, 40, 40, 40, 18, 18, 18
};

/*
 * MPEG 2.5 scalefactor band widths
 * derived from public sources
 */
# define sfb_12000_long  sfb_16000_long
# define sfb_11025_long  sfb_12000_long

static
unsigned char const sfb_8000_long[] = {
  12, 12, 12, 12, 12, 12, 16, 20, 24,  28,  32,
  40, 48, 56, 64, 76, 90,  2,  2,  2,   2,   2
};

# define sfb_12000_short  sfb_16000_short
# define sfb_11025_short  sfb_12000_short

static
unsigned char const sfb_8000_short[] = {
   8,  8,  8,  8,  8,  8,  8,  8,  8, 12, 12, 12, 16,
  16, 16, 20, 20, 20, 24, 24, 24, 28, 28, 28, 36, 36,
  36,  2,  2,  2,  2,  2,  2,  2,  2,  2, 26, 26, 26
};

# define sfb_12000_mixed  sfb_16000_mixed
# define sfb_11025_mixed  sfb_12000_mixed

/* the 8000 Hz short block scalefactor bands do not break after
   the first 36 frequency lines, so this is probably wrong */
static
unsigned char const sfb_8000_mixed[] = {
  /* long */  12, 12, 12,
  /* short */  4,  4,  4,  8,  8,  8, 12, 12, 12, 16, 16, 16,
              20, 20, 20, 24, 24, 24, 28, 28, 28, 36, 36, 36,
               2,  2,  2,  2,  2,  2,  2,  2,  2, 26, 26, 26
};

static
struct {
  unsigned char const *l;
  unsigned char const *s;
  unsigned char const *m;
} const sfbwidth_table[9] = {
  { sfb_48000_long, sfb_48000_short, sfb_48000_mixed },
  { sfb_44100_long, sfb_44100_short, sfb_44100_mixed },
  { sfb_32000_long, sfb_32000_short, sfb_32000_mixed },
  { sfb_24000_long, sfb_24000_short, sfb_24000_mixed },
  { sfb_22050_long, sfb_22050_short, sfb_22050_mixed },
  { sfb_16000_long, sfb_16000_short, sfb_16000_mixed },
  { sfb_12000_long, sfb_12000_short, sfb_12000_mixed },
  { sfb_11025_long, sfb_11025_short, sfb_11025_mixed },
  {  sfb_8000_long,  sfb_8000_short,  sfb_8000_mixed }
};

/*
 * scalefactor band preemphasis (used only when preflag is set)
 * derived from Table B.6 of ISO/IEC 11172-3
 */
static
unsigned char const pretab[22] = {
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 3, 3, 3, 2, 0
};

/*
 * table for requantization
 *
 * rq_table[x].mantissa * 2^(rq_table[x].exponent) = x^(4/3)
 */
static
struct fixedfloat {
  unsigned long mantissa  : 27;
  unsigned short exponent :  5;
} const rq_table[256] = {
# include "rq_table.dat"
};

/*
 * fractional powers of two
 * used for requantization and joint stereo decoding
 *
 * root_table[3 + x] = 2^(x/4)
 */
static
mad_fixed_t const root_table[7] = {
  MAD_F(0x09837f05) /* 2^(-3/4) == 0.59460355750136 */,
  MAD_F(0x0b504f33) /* 2^(-2/4) == 0.70710678118655 */,
  MAD_F(0x0d744fcd) /* 2^(-1/4) == 0.84089641525371 */,
  MAD_F(0x10000000) /* 2^( 0/4) == 1.00000000000000 */,
  MAD_F(0x1306fe0a) /* 2^(+1/4) == 1.18920711500272 */,
  MAD_F(0x16a09e66) /* 2^(+2/4) == 1.41421356237310 */,
  MAD_F(0x1ae89f99) /* 2^(+3/4) == 1.68179283050743 */
};

/*
 * coefficients for aliasing reduction
 * derived from Table B.9 of ISO/IEC 11172-3
 *
 *  c[]  = { -0.6, -0.535, -0.33, -0.185, -0.095, -0.041, -0.0142, -0.0037 }
 * cs[i] =    1 / sqrt(1 + c[i]^2)
 * ca[i] = c[i] / sqrt(1 + c[i]^2)
 */
static
mad_fixed_t const cs[8] = {
  +MAD_F(0x0db84a81) /* +0.857492926 */, +MAD_F(0x0e1b9d7f) /* +0.881741997 */,
  +MAD_F(0x0f31adcf) /* +0.949628649 */, +MAD_F(0x0fbba815) /* +0.983314592 */,
  +MAD_F(0x0feda417) /* +0.995517816 */, +MAD_F(0x0ffc8fc8) /* +0.999160558 */,
  +MAD_F(0x0fff964c) /* +0.999899195 */, +MAD_F(0x0ffff8d3) /* +0.999993155 */
};

static
mad_fixed_t const ca[8] = {
  -MAD_F(0x083b5fe7) /* -0.514495755 */, -MAD_F(0x078c36d2) /* -0.471731969 */,
  -MAD_F(0x05039814) /* -0.313377454 */, -MAD_F(0x02e91dd1) /* -0.181913200 */,
  -MAD_F(0x0183603a) /* -0.094574193 */, -MAD_F(0x00a7cb87) /* -0.040965583 */,
  -MAD_F(0x003a2847) /* -0.014198569 */, -MAD_F(0x000f27b4) /* -0.003699975 */
};

/*
 * IMDCT coefficients for short blocks
 * derived from section 2.4.3.4.10.2 of ISO/IEC 11172-3
 *
 * imdct_s[i/even][k] = cos((PI / 24) * (2 *       (i / 2) + 7) * (2 * k + 1))
 * imdct_s[i /odd][k] = cos((PI / 24) * (2 * (6 + (i-1)/2) + 7) * (2 * k + 1))
 */
static
mad_fixed_t const imdct_s[6][6] = {
# include "imdct_s.dat"
};

# if !defined(ASO_IMDCT)
/*
 * windowing coefficients for long blocks
 * derived from section 2.4.3.4.10.3 of ISO/IEC 11172-3
 *
 * window_l[i] = sin((PI / 36) * (i + 1/2))
 */
static
mad_fixed_t const window_l[36] = {
  MAD_F(0x00b2aa3e) /* 0.043619387 */, MAD_F(0x0216a2a2) /* 0.130526192 */,
  MAD_F(0x03768962) /* 0.216439614 */, MAD_F(0x04cfb0e2) /* 0.300705800 */,
  MAD_F(0x061f78aa) /* 0.382683432 */, MAD_F(0x07635284) /* 0.461748613 */,
  MAD_F(0x0898c779) /* 0.537299608 */, MAD_F(0x09bd7ca0) /* 0.608761429 */,
  MAD_F(0x0acf37ad) /* 0.675590208 */, MAD_F(0x0bcbe352) /* 0.737277337 */,
  MAD_F(0x0cb19346) /* 0.793353340 */, MAD_F(0x0d7e8807) /* 0.843391446 */,

  MAD_F(0x0e313245) /* 0.887010833 */, MAD_F(0x0ec835e8) /* 0.923879533 */,
  MAD_F(0x0f426cb5) /* 0.953716951 */, MAD_F(0x0f9ee890) /* 0.976296007 */,
  MAD_F(0x0fdcf549) /* 0.991444861 */, MAD_F(0x0ffc19fd) /* 0.999048222 */,
  MAD_F(0x0ffc19fd) /* 0.999048222 */, MAD_F(0x0fdcf549) /* 0.991444861 */,
  MAD_F(0x0f9ee890) /* 0.976296007 */, MAD_F(0x0f426cb5) /* 0.953716951 */,
  MAD_F(0x0ec835e8) /* 0.923879533 */, MAD_F(0x0e313245) /* 0.887010833 */,

  MAD_F(0x0d7e8807) /* 0.843391446 */, MAD_F(0x0cb19346) /* 0.793353340 */,
  MAD_F(0x0bcbe352) /* 0.737277337 */, MAD_F(0x0acf37ad) /* 0.675590208 */,
  MAD_F(0x09bd7ca0) /* 0.608761429 */, MAD_F(0x0898c779) /* 0.537299608 */,
  MAD_F(0x07635284) /* 0.461748613 */, MAD_F(0x061f78aa) /* 0.382683432 */,
  MAD_F(0x04cfb0e2) /* 0.300705800 */, MAD_F(0x03768962) /* 0.216439614 */,
  MAD_F(0x0216a2a2) /* 0.130526192 */, MAD_F(0x00b2aa3e) /* 0.043619387 */,
};
# endif  /* ASO_IMDCT */

/*
 * windowing coefficients for short blocks
 * derived from section 2.4.3.4.10.3 of ISO/IEC 11172-3
 *
 * window_s[i] = sin((PI / 12) * (i + 1/2))
 */
static
mad_fixed_t const window_s[12] = {
  MAD_F(0x0216a2a2) /* 0.130526192 */, MAD_F(0x061f78aa) /* 0.382683432 */,
  MAD_F(0x09bd7ca0) /* 0.608761429 */, MAD_F(0x0cb19346) /* 0.793353340 */,
  MAD_F(0x0ec835e8) /* 0.923879533 */, MAD_F(0x0fdcf549) /* 0.991444861 */,
  MAD_F(0x0fdcf549) /* 0.991444861 */, MAD_F(0x0ec835e8) /* 0.923879533 */,
  MAD_F(0x0cb19346) /* 0.793353340 */, MAD_F(0x09bd7ca0) /* 0.608761429 */,
  MAD_F(0x061f78aa) /* 0.382683432 */, MAD_F(0x0216a2a2) /* 0.130526192 */,
};

/*
 * coefficients for intensity stereo processing
 * derived from section 2.4.3.4.9.3 of ISO/IEC 11172-3
 *
 * is_ratio[i] = tan(i * (PI / 12))
 * is_table[i] = is_ratio[i] / (1 + is_ratio[i])
 */
static
mad_fixed_t const is_table[7] = {
  MAD_F(0x00000000) /* 0.000000000 */,
  MAD_F(0x0361962f) /* 0.211324865 */,
  MAD_F(0x05db3d74) /* 0.366025404 */,
  MAD_F(0x08000000) /* 0.500000000 */,
  MAD_F(0x0a24c28c) /* 0.633974596 */,
  MAD_F(0x0c9e69d1) /* 0.788675135 */,
  MAD_F(0x10000000) /* 1.000000000 */
};

/*
 * coefficients for LSF intensity stereo processing
 * derived from section 2.4.3.2 of ISO/IEC 13818-3
 *
 * is_lsf_table[0][i] = (1 / sqrt(sqrt(2)))^(i + 1)
 * is_lsf_table[1][i] = (1 /      sqrt(2)) ^(i + 1)
 */
static
mad_fixed_t const is_lsf_table[2][15] = {
  {
    MAD_F(0x0d744fcd) /* 0.840896415 */,
    MAD_F(0x0b504f33) /* 0.707106781 */,
    MAD_F(0x09837f05) /* 0.594603558 */,
    MAD_F(0x08000000) /* 0.500000000 */,
    MAD_F(0x06ba27e6) /* 0.420448208 */,
    MAD_F(0x05a8279a) /* 0.353553391 */,
    MAD_F(0x04c1bf83) /* 0.297301779 */,
    MAD_F(0x04000000) /* 0.250000000 */,
    MAD_F(0x035d13f3) /* 0.210224104 */,
    MAD_F(0x02d413cd) /* 0.176776695 */,
    MAD_F(0x0260dfc1) /* 0.148650889 */,
    MAD_F(0x02000000) /* 0.125000000 */,
    MAD_F(0x01ae89fa) /* 0.105112052 */,
    MAD_F(0x016a09e6) /* 0.088388348 */,
    MAD_F(0x01306fe1) /* 0.074325445 */
  }, {
    MAD_F(0x0b504f33) /* 0.707106781 */,
    MAD_F(0x08000000) /* 0.500000000 */,
    MAD_F(0x05a8279a) /* 0.353553391 */,
    MAD_F(0x04000000) /* 0.250000000 */,
    MAD_F(0x02d413cd) /* 0.176776695 */,
    MAD_F(0x02000000) /* 0.125000000 */,
    MAD_F(0x016a09e6) /* 0.088388348 */,
    MAD_F(0x01000000) /* 0.062500000 */,
    MAD_F(0x00b504f3) /* 0.044194174 */,
    MAD_F(0x00800000) /* 0.031250000 */,
    MAD_F(0x005a827a) /* 0.022097087 */,
    MAD_F(0x00400000) /* 0.015625000 */,
    MAD_F(0x002d413d) /* 0.011048543 */,
    MAD_F(0x00200000) /* 0.007812500 */,
    MAD_F(0x0016a09e) /* 0.005524272 */
  }
};

/*
 * NAME:	III_sideinfo()
 * DESCRIPTION:	decode frame side information from a bitstream
 */
static
enum mad_error III_sideinfo(struct mad_bitptr *ptr, unsigned int nch,
			    int lsf, struct sideinfo *si,
			    unsigned int *data_bitlen,
			    unsigned int *priv_bitlen)
{
  unsigned int ngr, gr, ch, i;
  enum mad_error result = MAD_ERROR_NONE;

  *data_bitlen = 0;
  *priv_bitlen = lsf ? ((nch == 1) ? 1 : 2) : ((nch == 1) ? 5 : 3);

  si->main_data_begin = mad_bit_read(ptr, lsf ? 8 : 9);
  si->private_bits    = mad_bit_read(ptr, *priv_bitlen);

  ngr = 1;
  if (!lsf) {
    ngr = 2;

    for (ch = 0; ch < nch; ++ch)
      si->scfsi[ch] = mad_bit_read(ptr, 4);
  }

  for (gr = 0; gr < ngr; ++gr) {
    struct granule *granule = &si->gr[gr];

    for (ch = 0; ch < nch; ++ch) {
      struct channel *channel = &granule->ch[ch];

      channel->part2_3_length    = mad_bit_read(ptr, 12);
      channel->big_values        = mad_bit_read(ptr, 9);
      channel->global_gain       = mad_bit_read(ptr, 8);
      channel->scalefac_compress = mad_bit_read(ptr, lsf ? 9 : 4);

      *data_bitlen += channel->part2_3_length;

      if (channel->big_values > 288 && result == 0)
	result = MAD_ERROR_BADBIGVALUES;

      channel->flags = 0;

      /* window_switching_flag */
      if (mad_bit_read(ptr, 1)) {
	channel->block_type = mad_bit_read(ptr, 2);

	if (channel->block_type == 0 && result == 0)
	  result = MAD_ERROR_BADBLOCKTYPE;

	if (!lsf && channel->block_type == 2 && si->scfsi[ch] && result == 0)
	  result = MAD_ERROR_BADSCFSI;

	channel->region0_count = 7;
	channel->region1_count = 36;

	if (mad_bit_read(ptr, 1))
	  channel->flags |= mixed_block_flag;
	else if (channel->block_type == 2)
	  channel->region0_count = 8;

	for (i = 0; i < 2; ++i)
	  channel->table_select[i] = mad_bit_read(ptr, 5);

# if defined(DEBUG)
	channel->table_select[2] = 4;  /* not used */
# endif

	for (i = 0; i < 3; ++i)
	  channel->subblock_gain[i] = mad_bit_read(ptr, 3);
      }
      else {
	channel->block_type = 0;

	for (i = 0; i < 3; ++i)
	  channel->table_select[i] = mad_bit_read(ptr, 5);

	channel->region0_count = mad_bit_read(ptr, 4);
	channel->region1_count = mad_bit_read(ptr, 3);
      }

      /* [preflag,] scalefac_scale, count1table_select */
      channel->flags |= mad_bit_read(ptr, lsf ? 2 : 3);
    }
  }

  return result;
}

/*
 * NAME:	III_scalefactors_lsf()
 * DESCRIPTION:	decode channel scalefactors for LSF from a bitstream
 */
static
unsigned int III_scalefactors_lsf(struct mad_bitptr *ptr,
				  struct channel *channel,
				  struct channel *gr1ch, int mode_extension)
{
  struct mad_bitptr start;
  unsigned int scalefac_compress, index, slen[4], part, n, i;
  unsigned char const *nsfb;

  start = *ptr;

  scalefac_compress = channel->scalefac_compress;
  index = (channel->block_type == 2) ?
    ((channel->flags & mixed_block_flag) ? 2 : 1) : 0;

  if (!((mode_extension & I_STEREO) && gr1ch)) {
    if (scalefac_compress < 400) {
      slen[0] = (scalefac_compress >> 4) / 5;
      slen[1] = (scalefac_compress >> 4) % 5;
      slen[2] = (scalefac_compress % 16) >> 2;
      slen[3] =  scalefac_compress %  4;

      nsfb = nsfb_table[0][index];
    }
    else if (scalefac_compress < 500) {
      scalefac_compress -= 400;

      slen[0] = (scalefac_compress >> 2) / 5;
      slen[1] = (scalefac_compress >> 2) % 5;
      slen[2] =  scalefac_compress %  4;
      slen[3] = 0;

      nsfb = nsfb_table[1][index];
    }
    else {
      scalefac_compress -= 500;

      slen[0] = scalefac_compress / 3;
      slen[1] = scalefac_compress % 3;
      slen[2] = 0;
      slen[3] = 0;

      channel->flags |= preflag;

      nsfb = nsfb_table[2][index];
    }

    n = 0;
    for (part = 0; part < 4; ++part) {
      for (i = 0; i < nsfb[part]; ++i)
	channel->scalefac[n++] = mad_bit_read(ptr, slen[part]);
    }

    while (n < 39)
      channel->scalefac[n++] = 0;
  }
  else {  /* (mode_extension & I_STEREO) && gr1ch (i.e. ch == 1) */
    scalefac_compress >>= 1;

    if (scalefac_compress < 180) {
      slen[0] =  scalefac_compress / 36;
      slen[1] = (scalefac_compress % 36) / 6;
      slen[2] = (scalefac_compress % 36) % 6;
      slen[3] = 0;

      nsfb = nsfb_table[3][index];
    }
    else if (scalefac_compress < 244) {
      scalefac_compress -= 180;

      slen[0] = (scalefac_compress % 64) >> 4;
      slen[1] = (scalefac_compress % 16) >> 2;
      slen[2] =  scalefac_compress %  4;
      slen[3] = 0;

      nsfb = nsfb_table[4][index];
    }
    else {
      scalefac_compress -= 244;

      slen[0] = scalefac_compress / 3;
      slen[1] = scalefac_compress % 3;
      slen[2] = 0;
      slen[3] = 0;

      nsfb = nsfb_table[5][index];
    }

    n = 0;
    for (part = 0; part < 4; ++part) {
      unsigned int max, is_pos;

      max = (1 << slen[part]) - 1;

      for (i = 0; i < nsfb[part]; ++i) {
	is_pos = mad_bit_read(ptr, slen[part]);

	channel->scalefac[n] = is_pos;
	gr1ch->scalefac[n++] = (is_pos == max);
      }
    }

    while (n < 39) {
      channel->scalefac[n] = 0;
      gr1ch->scalefac[n++] = 0;  /* apparently not illegal */
    }
  }

  return mad_bit_length(&start, ptr);
}

/*
 * NAME:	III_scalefactors()
 * DESCRIPTION:	decode channel scalefactors of one granule from a bitstream
 */
static
unsigned int III_scalefactors(struct mad_bitptr *ptr, struct channel *channel,
			      struct channel const *gr0ch, unsigned int scfsi)
{
  struct mad_bitptr start;
  unsigned int slen1, slen2, sfbi;

  start = *ptr;

  slen1 = sflen_table[channel->scalefac_compress].slen1;
  slen2 = sflen_table[channel->scalefac_compress].slen2;

  if (channel->block_type == 2) {
    unsigned int nsfb;

    sfbi = 0;

    nsfb = (channel->flags & mixed_block_flag) ? 8 + 3 * 3 : 6 * 3;
    while (nsfb--)
      channel->scalefac[sfbi++] = mad_bit_read(ptr, slen1);

    nsfb = 6 * 3;
    while (nsfb--)
      channel->scalefac[sfbi++] = mad_bit_read(ptr, slen2);

    nsfb = 1 * 3;
    while (nsfb--)
      channel->scalefac[sfbi++] = 0;
  }
  else {  /* channel->block_type != 2 */
    if (scfsi & 0x8) {
      for (sfbi = 0; sfbi < 6; ++sfbi)
	channel->scalefac[sfbi] = gr0ch->scalefac[sfbi];
    }
    else {
      for (sfbi = 0; sfbi < 6; ++sfbi)
	channel->scalefac[sfbi] = mad_bit_read(ptr, slen1);
    }

    if (scfsi & 0x4) {
      for (sfbi = 6; sfbi < 11; ++sfbi)
	channel->scalefac[sfbi] = gr0ch->scalefac[sfbi];
    }
    else {
      for (sfbi = 6; sfbi < 11; ++sfbi)
	channel->scalefac[sfbi] = mad_bit_read(ptr, slen1);
    }

    if (scfsi & 0x2) {
      for (sfbi = 11; sfbi < 16; ++sfbi)
	channel->scalefac[sfbi] = gr0ch->scalefac[sfbi];
    }
    else {
      for (sfbi = 11; sfbi < 16; ++sfbi)
	channel->scalefac[sfbi] = mad_bit_read(ptr, slen2);
    }

    if (scfsi & 0x1) {
      for (sfbi = 16; sfbi < 21; ++sfbi)
	channel->scalefac[sfbi] = gr0ch->scalefac[sfbi];
    }
    else {
      for (sfbi = 16; sfbi < 21; ++sfbi)
	channel->scalefac[sfbi] = mad_bit_read(ptr, slen2);
    }

    channel->scalefac[21] = 0;
  }

  return mad_bit_length(&start, ptr);
}

/*
 * The Layer III formula for requantization and scaling is defined by
 * section 2.4.3.4.7.1 of ISO/IEC 11172-3, as follows:
 *
 *   long blocks:
 *   xr[i] = sign(is[i]) * abs(is[i])^(4/3) *
 *           2^((1/4) * (global_gain - 210)) *
 *           2^-(scalefac_multiplier *
 *               (scalefac_l[sfb] + preflag * pretab[sfb]))
 *
 *   short blocks:
 *   xr[i] = sign(is[i]) * abs(is[i])^(4/3) *
 *           2^((1/4) * (global_gain - 210 - 8 * subblock_gain[w])) *
 *           2^-(scalefac_multiplier * scalefac_s[sfb][w])
 *
 *   where:
 *   scalefac_multiplier = (scalefac_scale + 1) / 2
 *
 * The routines III_exponents() and III_requantize() facilitate this
 * calculation.
 */

/*
 * NAME:	III_exponents()
 * DESCRIPTION:	calculate scalefactor exponents
 */
static
void III_exponents(struct channel const *channel,
		   unsigned char const *sfbwidth, signed int exponents[39])
{
  signed int gain;
  unsigned int scalefac_multiplier, sfbi;

  gain = (signed int) channel->global_gain - 210;
  scalefac_multiplier = (channel->flags & scalefac_scale) ? 2 : 1;

  if (channel->block_type == 2) {
    unsigned int l;
    signed int gain0, gain1, gain2;

    sfbi = l = 0;

    if (channel->flags & mixed_block_flag) {
      unsigned int premask;

      premask = (channel->flags & preflag) ? ~0 : 0;

      /* long block subbands 0-1 */

      while (l < 36) {
	exponents[sfbi] = gain -
	  (signed int) ((channel->scalefac[sfbi] + (pretab[sfbi] & premask)) <<
			scalefac_multiplier);

	l += sfbwidth[sfbi++];
      }
    }

    /* this is probably wrong for 8000 Hz short/mixed blocks */

    gain0 = gain - 8 * (signed int) channel->subblock_gain[0];
    gain1 = gain - 8 * (signed int) channel->subblock_gain[1];
    gain2 = gain - 8 * (signed int) channel->subblock_gain[2];

    while (l < 576) {
      exponents[sfbi + 0] = gain0 -
	(signed int) (channel->scalefac[sfbi + 0] << scalefac_multiplier);
      exponents[sfbi + 1] = gain1 -
	(signed int) (channel->scalefac[sfbi + 1] << scalefac_multiplier);
      exponents[sfbi + 2] = gain2 -
	(signed int) (channel->scalefac[sfbi + 2] << scalefac_multiplier);

      l    += 3 * sfbwidth[sfbi];
      sfbi += 3;
    }
  }
  else {  /* channel->block_type != 2 */
    if (channel->flags & preflag) {
      for (sfbi = 0; sfbi < 22; ++sfbi) {
	exponents[sfbi] = gain -
	  (signed int) ((channel->scalefac[sfbi] + pretab[sfbi]) <<
			scalefac_multiplier);
      }
    }
    else {
      for (sfbi = 0; sfbi < 22; ++sfbi) {
	exponents[sfbi] = gain -
	  (signed int) (channel->scalefac[sfbi] << scalefac_multiplier);
      }
    }
  }
}

# define MULH(x, y)	((signed long) (((signed long long) (x) * (y)) >> 32))

/*
 * NAME:	III_power()
 * DESCRIPTION:	return value^(4/3) for 256 <= value <= 8206, the exponent in
 *		the upper 5 bits: exactly what rq_table would contain. Loud
 *		music at 320 kbit/s has a few of these values per frame
 */
static __attribute__((noinline, used))
unsigned long III_power(unsigned int value)
{
  /* w^(-1/3) / 2, times 2^8, in the middle of w = 8/64 to 9/64, 9/64 to... */
  static unsigned char const guess[56] = {
    251, 242, 234, 227, 221, 215, 210, 205, 201, 197, 194, 190, 187, 184,
    181, 179, 176, 174, 172, 170, 168, 166, 164, 162, 160, 159, 157, 156,
    154, 153, 152, 150, 149, 148, 147, 146, 144, 143, 142, 141, 140, 139,
    139, 138, 137, 136, 135, 134, 133, 133, 132, 131, 130, 130, 129, 128
  };
  unsigned int k, shift, w, hi;
  unsigned long r, root;
  signed long e;
  unsigned long long x;

  /* value = w * 8^k, 1/8 <= w < 1. Then Newton to the third order:
     r = w^(-1/3) / 2, times 2^31, and e = 1 - w * (2 * r)^3, times 2^26 */
  k = value < 512 ? 3 : value < 4096 ? 4 : 5;
  w = value << (32 - 3 * k);
  r = (unsigned long) guess[(w >> 26) - 8] << 23;

  x = (unsigned long long) r * r;
  x = (unsigned long long) (unsigned long) (x >> 32) * r;
  x = (unsigned long long) (unsigned long) (x >> 32) * w;
  e = (1L << 26) - (signed long) (x >> 32);

  e  = MULH(e << 6, 0x55555556L);		/* e / 3, times 2^32 */
  e += 2 * MULH(e, e);
  r += MULH(r, e);

  /* the same in whole numbers: 18 bits of r, then what is left, times 2^44 */
  r    = (r + (1L << 12)) >> 13;
  root = value * r;
  x    = (1ULL << 51 << 3 * k) - root * ((unsigned long long) r * r);
  shift = 7 + 3 * k;
  e = (unsigned long) (x >> 32) << (32 - shift) | (unsigned long) x >> shift;

  /* now with e / 3: 2*e + 5*e^2 + 13*e^3. The 4 makes up for the roundings, 512
     and 4096 need it */
  e  = MULH(e, 0x55555556L);
  hi = MULH(e, e);
  e  = 2 * e + (signed long) (5 * hi >> 12) + (13 * MULH(e, hi) >> 24) + 4;

  /* value^(4/3) = (value * r)^2 * (1 + e) */
  x     = (unsigned long long) root * root;
  shift = __builtin_clz((unsigned long) (x >> 32)) - 1;
  x   <<= shift;
  x    += ((signed long long) (signed long) (x >> 32) * e) >> 12;

  /* the table was rounded up from 3/4 */
  hi = (unsigned long) (x >> 32);
  w  = 32 - __builtin_clz(hi);

  return ((hi + (1UL << (w - 29))) >> (w - 27)) |
    (unsigned long) (w - 1 - 2 * k - shift) << 27;
}

# if defined(__mips__)
/*
 * The same for III_huffdecode(), whose loop needs every register: a call would
 * move many of its values to the stack, for all frames. The value and the result
 * are in $at, which the compiler does not use, and the other registers are kept.
 */
__asm__(
  "	.section .text.III_power_at,\"ax\",@progbits\n"
  "	.align	2\n"
  "	.set	push\n"
  "	.set	noreorder\n"
  "	.set	noat\n"
  "	.type	III_power_at, @function\n"
  "III_power_at:\n"
  "	addiu	$sp, $sp, -80\n"
  "	sw	$2, 16($sp)\n"
  "	sw	$3, 20($sp)\n"
  "	sw	$4, 24($sp)\n"
  "	sw	$5, 28($sp)\n"
  "	sw	$6, 32($sp)\n"
  "	sw	$7, 36($sp)\n"
  "	sw	$8, 40($sp)\n"
  "	sw	$9, 44($sp)\n"
  "	sw	$10, 48($sp)\n"
  "	sw	$11, 52($sp)\n"
  "	sw	$12, 56($sp)\n"
  "	sw	$13, 60($sp)\n"
  "	sw	$14, 64($sp)\n"
  "	sw	$15, 68($sp)\n"
  "	sw	$24, 72($sp)\n"
  "	sw	$25, 76($sp)\n"
  "	sw	$31, 12($sp)\n"
  "	jal	III_power\n"
  "	move	$4, $1\n"
  "	move	$1, $2\n"
  "	lw	$31, 12($sp)\n"
  "	lw	$25, 76($sp)\n"
  "	lw	$24, 72($sp)\n"
  "	lw	$15, 68($sp)\n"
  "	lw	$14, 64($sp)\n"
  "	lw	$13, 60($sp)\n"
  "	lw	$12, 56($sp)\n"
  "	lw	$11, 52($sp)\n"
  "	lw	$10, 48($sp)\n"
  "	lw	$9, 44($sp)\n"
  "	lw	$8, 40($sp)\n"
  "	lw	$7, 36($sp)\n"
  "	lw	$6, 32($sp)\n"
  "	lw	$5, 28($sp)\n"
  "	lw	$4, 24($sp)\n"
  "	lw	$3, 20($sp)\n"
  "	lw	$2, 16($sp)\n"
  "	jr	$31\n"
  "	addiu	$sp, $sp, 80\n"
  "	.size	III_power_at, .-III_power_at\n"
  "	.set	pop\n"
  "	.previous\n"
);
#  define III_POWER(power, value)  \
  __asm__ (".set	push\n\t"  \
	   ".set	noreorder\n\t"  \
	   ".set	noat\n\t"  \
	   "jal	III_power_at\n\t"  \
	   "move	$1, %1\n\t"  \
	   "move	%0, $1\n\t"  \
	   ".set	pop"  \
	   : "=r" (power)  \
	   : "r" (value)  \
	   : "$31", "hi", "lo")
# else
#  define III_POWER(power, value)  ((power) = III_power(value))
# endif

/*
 * NAME:	III_requantize()
 * DESCRIPTION:	requantize one (positive) value
 */
static inline
mad_fixed_t III_requantize(unsigned int value, signed int exp)
{
  mad_fixed_t requantized;
  signed int frac;

  frac = exp % 4;  /* assumes sign(frac) == sign(exp) */
  exp /= 4;

  if (value < 256) {
    struct fixedfloat const *power = &rq_table[value];

    requantized = power->mantissa;
    exp += power->exponent;
  }
  else {
    unsigned long power;

    III_POWER(power, value);
    requantized = power & 0x07ffffffUL;
    exp += power >> 27;
  }

  if (exp < 0) {
    if (-exp >= sizeof(mad_fixed_t) * CHAR_BIT) {
      /* underflow */
      requantized = 0;
    }
    else {
      requantized += 1L << (-exp - 1);
      requantized >>= -exp;
    }
  }
  else {
    if (exp >= 5) {
      /* overflow */
# if defined(DEBUG)
      fprintf(stderr, "requantize overflow (%f * 2^%d)\n",
	      mad_f_todouble(requantized), exp);
# endif
      requantized = MAD_F_MAX;
    }
    else
      requantized <<= exp;
  }

  return frac ? mad_f_mul(requantized, root_table[3 + frac]) : requantized;
}

/*
 * The cachesz upper bits of bitcache are the next ones to decode: at least 17
 * after REFILL().  cachesz is lastbits when the data are finished.
 */
# define REFILL()  \
    do {  \
      if (cachesz < 17) {  \
	bitcache |= (((unsigned int) byte[0] << 8) | byte[1]) <<  \
		    (16 - cachesz);  \
	byte     += 2;  \
	cachesz  += 16;  \
	lastbits += 16;  \
      }  \
    } while (0)
# define PEEK(bits)	(bitcache >> (32 - (bits)))
# define SKIP(bits)	(bitcache <<= (bits), cachesz -= (bits))

/*
 * NAME:	III_huffdecode()
 * DESCRIPTION:	decode Huffman code words of one channel of one granule
 */
static
enum mad_error III_huffdecode(struct mad_bitptr *ptr, mad_fixed_t xr[576],
			      struct channel *channel,
			      unsigned char const *sfbwidth,
			      unsigned int part2_length)
{
  signed int exponents[39], exp;
  signed int const *expptr;
  signed int cachesz, lastbits;
  unsigned char const *byte;
  register mad_fixed_t *xrptr;
  mad_fixed_t const *sfbound;
  register unsigned int bitcache;

  lastbits = (signed) part2_length - (signed) channel->part2_3_length;
  if (lastbits > 0)
    return MAD_ERROR_BADPART3LEN;

  III_exponents(channel, sfbwidth, exponents);

  byte      = ptr->byte;
  cachesz   = mad_bit_bitsleft(ptr);  /* 0..8 */
  mad_bit_skip(ptr, -lastbits);

  bitcache  = (unsigned int) *byte++ << 24 << (CHAR_BIT - cachesz);
  lastbits += cachesz;

  xrptr = &xr[0];

  /* big_values */
  {
    unsigned int region, rcount, i;
    struct hufftable const *entry;
    mad_fixed_t const *end, *stop;
    mad_fixed_t requantized[16];  /* negative if unknown, or too large */

# define FORGET()  \
    do {  \
      for (i = 0; i < 16; i += 4) {  \
	requantized[i + 0] = MAD_F_MIN;  \
	requantized[i + 1] = MAD_F_MIN;  \
	requantized[i + 2] = MAD_F_MIN;  \
	requantized[i + 3] = MAD_F_MIN;  \
      }  \
      requantized[0] = 0;  \
    } while (0)

    sfbound = xrptr + *sfbwidth++;
    rcount  = channel->region0_count + 1;

    entry = &mad_huff_pair_table[channel->table_select[region = 0]];
    if (entry->table == 0)
      return MAD_ERROR_BADHUFFTABLE;

    expptr = &exponents[0];
    exp    = *expptr++;

    FORGET();

    end = xrptr + 2 * channel->big_values;

    while (xrptr != end && cachesz > lastbits) {
      union huffpair const *table;
      unsigned int linbits, startbits;

      if (xrptr == sfbound) {
	sfbound += *sfbwidth++;

	/* change table if region boundary */

	if (--rcount == 0) {
	  if (region == 0)
	    rcount = channel->region1_count + 1;
	  else
	    rcount = 0;  /* all remaining */

	  entry = &mad_huff_pair_table[channel->table_select[++region]];
	  if (entry->table == 0)
	    return MAD_ERROR_BADHUFFTABLE;

	  requantized[15] = MAD_F_MIN;	/* 15 may announce linbits */
	}

	if (exp != *expptr) {
	  exp = *expptr;
	  FORGET();
	}

	++expptr;
      }

      table     = entry->table;
      linbits   = entry->linbits;
      startbits = entry->startbits;

      stop = (sfbound < end) ? sfbound : end;

      if (startbits == 0) {  /* no bits, only zeros */
	do {
	  xrptr[0] = 0;
	  xrptr[1] = 0;

	  xrptr += 2;
	}
	while (xrptr != stop);

	continue;
      }

      do {
	union huffpair pair;
	unsigned int value, skip;
	register mad_fixed_t x, y, sign;

	REFILL();

	/* hcod (1..19) */

	pair = table[PEEK(startbits)];

	if (!pair.final) {
	  SKIP(startbits);

	  value = pair.ptr.bits;
	  pair  = table[pair.ptr.offset + PEEK(value)];

	  while (!pair.final) {
	    SKIP(value);
	    REFILL();

	    value = pair.ptr.bits;
	    pair  = table[pair.ptr.offset + PEEK(value)];
	  }
	}

	SKIP(pair.value.hlen);

	if (pair.value.x == 0 && pair.value.y == 0) {
	  xrptr[0] = 0;
	  xrptr[1] = 0;

	  xrptr += 2;
	  continue;
	}

	/* x and y, each with linbits if it is 15 and a sign if it is not 0 */

# define DECODE(x)  \
	value = pair.value.x;  \
	x     = requantized[value];  \
	sign  = (mad_fixed_t) bitcache >> 31;  \
	skip  = value != 0;  \
	if (x < 0) {  \
	  i = value;  \
	  if (value == 15 && linbits) {  \
	    REFILL();  \
	    value += PEEK(linbits);  \
	    SKIP(linbits);  \
	    sign = (mad_fixed_t) bitcache >> 31;  \
	    i = 0;  \
	  }  \
	  x = III_requantize(value, exp);  \
	  if (i)  \
	    requantized[i] = x;  \
	}  \
	SKIP(skip);  \
	x = (x ^ sign) - sign

	DECODE(x);
	xrptr[0] = x;
	DECODE(y);
	xrptr[1] = y;

# undef DECODE

	xrptr += 2;
      }
      while (xrptr != stop && cachesz > lastbits);
    }

# undef FORGET
  }

  if (cachesz < lastbits)
    return MAD_ERROR_BADHUFFDATA;  /* big_values overrun */

  /* count1 */
  {
    union huffquad const *table;
    register mad_fixed_t requantized, sign;

    table = mad_huff_quad_table[channel->flags & count1table_select];

    requantized = III_requantize(1, exp);

    while (cachesz > lastbits && xrptr <= &xr[572]) {
      union huffquad quad;

      REFILL();

      /* hcod (1..6) */

      quad = table[PEEK(4)];

      /* quad tables guaranteed to have at most one extra lookup */
      if (!quad.final) {
	SKIP(4);

	quad = table[quad.ptr.offset + PEEK(quad.ptr.bits)];
      }

      SKIP(quad.value.hlen);

      if (quad.value.v == 0 && quad.value.w == 0 &&
	  quad.value.x == 0 && quad.value.y == 0) {
	xrptr[0] = 0;
	xrptr[1] = 0;
	xrptr[2] = 0;
	xrptr[3] = 0;

	xrptr += 4;
	continue;
      }

      /* v, w, x, y (0..1), each with a sign if it is not 0 */

# define BAND()  \
      if (xrptr >= sfbound) {  \
	do {  \
	  sfbound += *sfbwidth++;  \
	  exp      = *expptr++;  \
	}  \
	while (xrptr >= sfbound);  \
  \
	requantized = III_requantize(1, exp);  \
      }

# define DECODE(line, v)  \
      sign = (mad_fixed_t) bitcache >> 31;  \
      xrptr[line] = ((requantized ^ sign) - sign) & -quad.value.v;  \
      SKIP(quad.value.v)

      BAND();
      DECODE(0, v);
      DECODE(1, w);

      xrptr += 2;

      BAND();
      DECODE(0, x);
      DECODE(1, y);

      xrptr += 2;

# undef BAND
# undef DECODE
    }

    if (cachesz < lastbits) {
# if 0 && defined(DEBUG)
      fprintf(stderr, "huffman count1 overrun (%d bits)\n",
	      lastbits - cachesz);
# endif

      /* technically the bitstream is misformatted, but apparently
	 some encoders are just a bit sloppy with stuffing bits */

      xrptr -= 4;
    }
  }

  assert(lastbits <= MAD_BUFFER_GUARD * CHAR_BIT);

# if 0 && defined(DEBUG)
  if (lastbits > 0)
    fprintf(stderr, "read %d bits too many\n", lastbits);
  else if (cachesz > lastbits)
    fprintf(stderr, "%d stuffing bits\n", cachesz - lastbits);
# endif

  /* rzero */
  channel->lines = xrptr - &xr[0];
  memset(xrptr, 0, (576 - channel->lines) * sizeof(mad_fixed_t));

  return MAD_ERROR_NONE;
}

# undef REFILL
# undef PEEK
# undef SKIP

/*
 * NAME:	III_reorder()
 * DESCRIPTION:	reorder frequency lines of a short block into subband order;
 *		return the number of subbands that are not entirely zero
 */
static
unsigned int III_reorder(mad_fixed_t xr[576], struct channel const *channel,
			 unsigned char const sfbwidth[39])
{
  mad_fixed_t tmp[32][3][6], *out;
  unsigned int sb, sblimit, l, f, i, n;

  /* this is probably wrong for 8000 Hz mixed blocks */

  sb = 0;
  if (channel->flags & mixed_block_flag) {
    sb = 2;

    l = 0;
    while (l < 36)
      l += *sfbwidth++;
  }

  out = tmp[sb][0];
  n   = 6;

  for (l = 18 * sb; l < channel->lines; l += 3 * f) {
    f = *sfbwidth;  /* the same for the three windows */
    sfbwidth += 3;

    for (i = l; i < l + f; ++i) {
      out[ 0] = xr[i];
      out[ 6] = xr[i +     f];
      out[12] = xr[i + 2 * f];

      ++out;
      if (--n == 0) {
	n    = 6;
	out += 12;
      }
    }
  }

  while (n < 6) {
    out[0] = out[6] = out[12] = 0;

    ++out;
    if (--n == 0) {
      n    = 6;
      out += 12;
    }
  }

  sblimit = (out - tmp[0][0]) / 18;
  memcpy(&xr[18 * sb], &tmp[sb], (sblimit - sb) * sizeof(tmp[0]));

  return sblimit;
}

/*
 * NAME:	III_stereo()
 * DESCRIPTION:	perform joint stereo processing on a granule
 */
static
enum mad_error III_stereo(mad_fixed_t xr[2][576],
			  struct granule const *granule,
			  struct mad_header *header,
			  unsigned char const *sfbwidth, unsigned int lines)
{
  short modes[39];
  unsigned int sfbi, l, n, i;

  if (granule->ch[0].block_type !=
      granule->ch[1].block_type ||
      (granule->ch[0].flags & mixed_block_flag) !=
      (granule->ch[1].flags & mixed_block_flag))
    return MAD_ERROR_BADSTEREO;

  for (i = 0; i < 39; ++i)
    modes[i] = header->mode_extension;

  /* intensity stereo */

  if (header->mode_extension & I_STEREO) {
    struct channel const *right_ch = &granule->ch[1];
    mad_fixed_t const *right_xr = xr[1];
    unsigned int is_pos;

    header->flags |= MAD_FLAG_I_STEREO;

    /* first determine which scalefactor bands are to be processed */

    if (right_ch->block_type == 2) {
      unsigned int lower, start, max, bound[3], w;

      lower = start = max = bound[0] = bound[1] = bound[2] = 0;

      sfbi = l = 0;

      if (right_ch->flags & mixed_block_flag) {
	while (l < 36) {
	  n = sfbwidth[sfbi++];

	  for (i = 0; i < n; ++i) {
	    if (right_xr[i]) {
	      lower = sfbi;
	      break;
	    }
	  }

	  right_xr += n;
	  l += n;
	}

	start = sfbi;
      }

      w = 0;
      while (l < 576) {
	n = sfbwidth[sfbi++];

	for (i = 0; i < n; ++i) {
	  if (right_xr[i]) {
	    max = bound[w] = sfbi;
	    break;
	  }
	}

	right_xr += n;
	l += n;
	w = (w + 1) % 3;
      }

      if (max)
	lower = start;

      /* long blocks */

      for (i = 0; i < lower; ++i)
	modes[i] = header->mode_extension & ~I_STEREO;

      /* short blocks */

      w = 0;
      for (i = start; i < max; ++i) {
	if (i < bound[w])
	  modes[i] = header->mode_extension & ~I_STEREO;

	w = (w + 1) % 3;
      }
    }
    else {  /* right_ch->block_type != 2 */
      unsigned int bound;

      bound = 0;
      for (sfbi = l = 0; l < 576; l += n) {
	n = sfbwidth[sfbi++];

	for (i = 0; i < n; ++i) {
	  if (right_xr[i]) {
	    bound = sfbi;
	    break;
	  }
	}

	right_xr += n;
      }

      for (i = 0; i < bound; ++i)
	modes[i] = header->mode_extension & ~I_STEREO;
    }

    /* now do the actual processing */

    if (header->flags & MAD_FLAG_LSF_EXT) {
      unsigned char const *illegal_pos = granule[1].ch[1].scalefac;
      mad_fixed_t const *lsf_scale;

      /* intensity_scale */
      lsf_scale = is_lsf_table[right_ch->scalefac_compress & 0x1];

      for (sfbi = l = 0; l < 576; ++sfbi, l += n) {
	n = sfbwidth[sfbi];

	if (!(modes[sfbi] & I_STEREO))
	  continue;

	if (illegal_pos[sfbi]) {
	  modes[sfbi] &= ~I_STEREO;
	  continue;
	}

	is_pos = right_ch->scalefac[sfbi];

	for (i = 0; i < n; ++i) {
	  register mad_fixed_t left;

	  left = xr[0][l + i];

	  if (is_pos == 0)
	    xr[1][l + i] = left;
	  else {
	    register mad_fixed_t opposite;

	    opposite = mad_f_mul(left, lsf_scale[(is_pos - 1) / 2]);

	    if (is_pos & 1) {
	      xr[0][l + i] = opposite;
	      xr[1][l + i] = left;
	    }
	    else
	      xr[1][l + i] = opposite;
	  }
	}
      }
    }
    else {  /* !(header->flags & MAD_FLAG_LSF_EXT) */
      for (sfbi = l = 0; l < 576; ++sfbi, l += n) {
	n = sfbwidth[sfbi];

	if (!(modes[sfbi] & I_STEREO))
	  continue;

	is_pos = right_ch->scalefac[sfbi];

	if (is_pos >= 7) {  /* illegal intensity position */
	  modes[sfbi] &= ~I_STEREO;
	  continue;
	}

	for (i = 0; i < n; ++i) {
	  register mad_fixed_t left;

	  left = xr[0][l + i];

	  xr[0][l + i] = mad_f_mul(left, is_table[    is_pos]);
	  xr[1][l + i] = mad_f_mul(left, is_table[6 - is_pos]);
	}
      }
    }
  }

  /* middle/side stereo */

  if (header->mode_extension & MS_STEREO) {
    header->flags |= MAD_FLAG_MS_STEREO;

    for (sfbi = l = 0; l < lines; ++sfbi, l += n) {
      n = sfbwidth[sfbi];

      if (modes[sfbi] != MS_STEREO)
	continue;

      for (i = 0; i < n; ++i) {
	register mad_fixed_t m, s;

	m = xr[0][l + i];
	s = xr[1][l + i];

	/* l = (m + s) / sqrt(2), r = (m - s) / sqrt(2) */
	xr[0][l + i] = mad_f_mulc(m + s, MAD_F(0x0b504f33));
	xr[1][l + i] = mad_f_mulc(m - s, MAD_F(0x0b504f33));
      }
    }
  }

  return MAD_ERROR_NONE;
}

# if defined(MPU_JZ4740) && defined(HAVE_MADD_ASM) && defined(OPT_ACCURACY)
/*
 * NAME:	III_aliasreduce()
 * DESCRIPTION:	perform frequency line alias reduction; lines is at least 36
 */
static
void III_aliasreduce(mad_fixed_t xr[576], int lines)
{
  int i;

  /*
   * The upper half of the products is enough, as in mad_f_mulc(): c is
   * 32 * cs[i] - 2 * 2^32 and s is 32 * -ca[i], minus 2^32 if i < 3.
   */

  for (i = 0; i < 8; ++i) {
    mad_fixed_t *pa = &xr[17 - i], *pb = &xr[18 + i];
    mad_fixed_t const *last = &pb[lines - 36];
    mad_fixed_t const c = (unsigned long) cs[i] << 5;
    mad_fixed_t const s = (unsigned long) -ca[i] << 5;
    register mad_fixed_t a, b, na, nb, hi;

    /* the new b is written while the next pair is read */

# define BUTTERFLIES(add_b, sub_a)  \
    asm volatile (".set	push\n\t"  \
	 ".set	noreorder\n\t"  \
	 "lw	%[a],0(%[pa])\n\t"  \
	 "lw	%[b],0(%[pb])\n\t"  \
	 "addiu	%[pb],%[pb],-72\n\t"  \
	 "b	2f\n\t"  \
	 "mult	%[a],%[c]\n"  \
     "1:	lw	%[a],72(%[pa])\n\t"  \
	 "lw	%[b],72(%[pb])\n\t"  \
	 "addiu	%[pa],%[pa],72\n\t"  \
	 "addu	%[nb],%[nb],%[hi]\n\t"  \
	 "mult	%[a],%[c]\n\t"  \
	 "sra	%[nb],%[nb],1\n\t"  \
	 "sw	%[nb],0(%[pb])\n"  \
     "2:	sll	%[na],%[a],1\n\t"  \
	 "madd	%[b],%[s]\n\t"  \
	 "addiu	%[na],%[na],1\n\t"  \
	 add_b  \
	 "sll	%[nb],%[b],1\n\t"  \
	 "addiu	%[nb],%[nb],1\n\t"  \
	 "mfhi	%[hi]\n\t"  \
	 "mult	%[b],%[c]\n\t"  \
	 "addiu	%[pb],%[pb],72\n\t"  \
	 sub_a  \
	 "addu	%[na],%[na],%[hi]\n\t"  \
	 "msub	%[a],%[s]\n\t"  \
	 "sra	%[na],%[na],1\n\t"  \
	 "sw	%[na],0(%[pa])\n\t"  \
	 "bne	%[pb],%[last],1b\n\t"  \
	 "mfhi	%[hi]\n\t"  \
	 "addu	%[nb],%[nb],%[hi]\n\t"  \
	 "sra	%[nb],%[nb],1\n\t"  \
	 "sw	%[nb],0(%[pb])\n\t"  \
	 ".set	pop"  \
	 : [pa] "+r" (pa), [pb] "+r" (pb), [a] "=&r" (a), [b] "=&r" (b),  \
	   [na] "=&r" (na), [nb] "=&r" (nb), [hi] "=&r" (hi)  \
	 : [c] "r" (c), [s] "r" (s), [last] "r" (last)  \
	 : "hi", "lo", "memory")

    if (i < 3)
      BUTTERFLIES("addu	%[na],%[na],%[b]\n\t",
		  "subu	%[nb],%[nb],%[a]\n\t");
    else
      BUTTERFLIES("", "");

# undef BUTTERFLIES
  }
}
# else
/*
 * NAME:	III_aliasreduce()
 * DESCRIPTION:	perform frequency line alias reduction
 */
static
void III_aliasreduce(mad_fixed_t xr[576], int lines)
{
  mad_fixed_t const *bound;
  int i;

  bound = &xr[lines];
  for (xr += 18; xr < bound; xr += 18) {
    for (i = 0; i < 8; ++i) {
      register mad_fixed_t a, b;
      register mad_fixed64hi_t hi;
      register mad_fixed64lo_t lo;

      a = xr[-1 - i];
      b = xr[     i];

# if defined(ASO_ZEROCHECK)
      if (a | b) {
# endif
	MAD_F_ML0(hi, lo,  a, cs[i]);
	MAD_F_MLA(hi, lo, -b, ca[i]);

	xr[-1 - i] = MAD_F_MLZ(hi, lo);

	MAD_F_ML0(hi, lo,  b, cs[i]);
	MAD_F_MLA(hi, lo,  a, ca[i]);

	xr[     i] = MAD_F_MLZ(hi, lo);
# if defined(ASO_ZEROCHECK)
      }
# endif
    }
  }
}
# endif

# if defined(ASO_IMDCT)
void III_imdct_l(mad_fixed_t const [18], mad_fixed_t [36], unsigned int);
# else
/*
 * 9-point SDCT-II of x0 to x8, in y0 to y8.
 */
# define SDCT9(x0, x1, x2, x3, x4, x5, x6, x7, x8,  \
	       y0, y1, y2, y3, y4, y5, y6, y7, y8)  \
    do {  \
      mad_fixed_t a0, a1, a2, a3, a4, a5, a6, a7;  \
      mad_fixed_t m0, m1, m2, m3, m4, m5, m6, m7;  \
      a1 = x3 - x5;	a0 = x3 + x5;  \
      a3 = x6 - x2;	a2 = x6 + x2;  \
      a7 = x8 - x0;	a6 = x8 + x0;  \
      m0 = mad_f_mulc(a1 + a3, -MAD_F(0x1491b752));  \
      m1 = mad_f_mulc(a1 - a7, -MAD_F(0x1f838b8d));  \
      m2 = mad_f_mulc(a3 + a7, -MAD_F(0x0af1d43a));  \
      m3 = mad_f_mulc(a1 - a3 + a7, -MAD_F(0x1bb67ae8));  \
      a5 = x1 - x7;	a4 = x1 + x7;  \
      m4 = mad_f_mulc(a5, -MAD_F(0x1bb67ae8));  \
      m5 = mad_f_mulc(a2 - a6, MAD_F(0x1e11f642));  \
      m6 = mad_f_mulc(a0 - a6, -MAD_F(0x058e86a0));  \
      m7 = mad_f_mulc(a0 - a2, -MAD_F(0x18836fa3));  \
      a5 = x4 + a4;  \
      a4 = 2 * x4 - a4;  \
      a0 = a0 + a2 + a6;  \
      y3 = m3;  \
      y0 = a5 + a0;  \
      y6 = a0 - 2 * a5;  \
      y1 = m0 - (m4 + m1);  \
      y5 = m4 - m2 - m1;  \
      y7 = m4 + m2 + m0;  \
      y2 = m7 - (a4 + m5);  \
      y4 = a4 - m5 - m6;  \
      y8 = a4 + m6 + m7;  \
    } while (0)

/*
 * NAME:	dctIV()
 * DESCRIPTION:	perform 18-point DCT-IV, the core of the IMDCT, using Szu-Wei
 *		Lee's fast algorithm; the cache lines of overlap, needed next,
 *		are fetched in the meantime
 */
static inline
void dctIV(mad_fixed_t const x[18], mad_fixed_t X[18],
	   mad_fixed_t const overlap[18])
{
  mad_fixed_t a, b;
  mad_fixed_t e0, e1, e2, e3, e4, e5, e6, e7, e8;
  mad_fixed_t E[9], o[9];

  __dcache_line_fetch(&overlap[0]);

  /*
   * scale by 2 * cos(PI * (2 * i + 1) / (4 * 18)), divide the 18-point SDCT-II
   * into two 9-point SDCT-IIs, and scale the input of the second one by
   * 2 * cos(PI * (2 * i + 1) / (2 * 18))
   */

# define SDCT18(i, ci, c17_i, c)  \
    a = mad_f_mulc(x[i], ci);  \
    b = mad_f_mulc(x[17 - (i)], c17_i);  \
    e##i = a + b;  \
    o[i] = mad_f_mulc(a - b, c)

  SDCT18(0, MAD_F(0x1ff833fa), MAD_F(0x0165547c), MAD_F(0x1fe0d3b4));
  SDCT18(1, MAD_F(0x1fb9ea93), MAD_F(0x042d4544), MAD_F(0x1ee8dd47));
  SDCT18(2, MAD_F(0x1f3dd120), MAD_F(0x06ed12c5), MAD_F(0x1d007930));
  SDCT18(3, MAD_F(0x1e84d969), MAD_F(0x099f61c5), MAD_F(0x1a367e59));
  SDCT18(4, MAD_F(0x1d906bcf), MAD_F(0x0c3ef153), MAD_F(0x16a09e66));
  SDCT18(5, MAD_F(0x1c62648b), MAD_F(0x0ec6a507), MAD_F(0x125abcf8));
  SDCT18(6, MAD_F(0x1afd100f), MAD_F(0x11318ef3), MAD_F(0x0d8616bc));
  SDCT18(7, MAD_F(0x1963268b), MAD_F(0x137af940), MAD_F(0x08483ee1));
  SDCT18(8, MAD_F(0x1797c6a4), MAD_F(0x159e6f5b), MAD_F(0x02c9fad7));

# undef SDCT18

  __dcache_line_fetch(&overlap[8]);

  SDCT9(e0, e1, e2, e3, e4, e5, e6, e7, e8,
	E[0], E[1], E[2], E[3], E[4], E[5], E[6], E[7], E[8]);

  e0 = o[0];  e1 = o[1];  e2 = o[2];
  e3 = o[3];  e4 = o[4];  e5 = o[5];
  e6 = o[6];  e7 = o[7];  e8 = o[8];

  __dcache_line_fetch(&overlap[17]);
  SDCT9(e0, e1, e2, e3, e4, e5, e6, e7, e8,
	e0, e1, e2, e3, e4, e5, e6, e7, e8);

  /* output accumulation of the SDCT-II, then of the DCT-IV */

  a = E[0] / 2;		X[ 0] = a;
  b = e0 / 2 - a;	X[ 1] = b;

# define ACCUMULATE(i, prev, cur)  \
    a = E[i] / 2 - b;	X[2 * (i)] = a;  \
    cur -= prev;  \
    b = cur / 2 - a;	X[2 * (i) + 1] = b

  ACCUMULATE(1, e0, e1);
  ACCUMULATE(2, e1, e2);
  ACCUMULATE(3, e2, e3);
  ACCUMULATE(4, e3, e4);
  ACCUMULATE(5, e4, e5);
  ACCUMULATE(6, e5, e6);
  ACCUMULATE(7, e6, e7);
  ACCUMULATE(8, e7, e8);

# undef ACCUMULATE
}

# undef SDCT9

/*
 * NAME:	III_hybrid_l()
 * DESCRIPTION:	perform IMDCT, windowing, overlap-add and frequency inversion
 *		for long blocks
 */
static
void III_hybrid_l(mad_fixed_t const X[18], mad_fixed_t overlap[18],
		  mad_fixed_t sample[18][32], unsigned int sb,
		  unsigned int block_type)
{
  mad_fixed_t x[18], a, b, c, d;
  mad_fixed_t const invert = -(sb & 1);	/* odd samples of odd subbands */
  unsigned int i;

  /*
   * The 36 outputs of the IMDCT are x[9] to x[17], -x[17] to -x[9],
   * -x[8] to -x[0] and -x[0] to -x[8].
   */

  dctIV(X, x, overlap);

  sample = (mad_fixed_t (*)[32]) &sample[0][sb];

# define SAMPLE(i, value)  \
    sample[i][0] = ((i) & 1) ? ((value) ^ invert) - invert : (value)

  switch (block_type) {
  case 0:  /* normal window */
# define NORMAL(i, w0, w1)	/* w0 = window_l[i], w1 = window_l[17 - i] */  \
    a = x[9 + (i)];  \
    b = -x[8 - (i)];  \
    c = mad_f_mulc(a, w0);  \
    d = mad_f_mulc(-a, w1);  \
    a = mad_f_mulc(b, w1);  \
    MAD_F_HIDE(b);  \
    b = mad_f_mulc(b, w0);  \
    c += overlap[i];  \
    d += overlap[17 - (i)];  \
    overlap[i]        = a;  \
    overlap[17 - (i)] = b;  \
    SAMPLE(i, c);  \
    SAMPLE(17 - (i), d)

    NORMAL(0, MAD_F(0x00b2aa3e), MAD_F(0x0ffc19fd));
    NORMAL(1, MAD_F(0x0216a2a2), MAD_F(0x0fdcf549));
    NORMAL(2, MAD_F(0x03768962), MAD_F(0x0f9ee890));
    NORMAL(3, MAD_F(0x04cfb0e2), MAD_F(0x0f426cb5));
    NORMAL(4, MAD_F(0x061f78aa), MAD_F(0x0ec835e8));
    NORMAL(5, MAD_F(0x07635284), MAD_F(0x0e313245));
    NORMAL(6, MAD_F(0x0898c779), MAD_F(0x0d7e8807));
    NORMAL(7, MAD_F(0x09bd7ca0), MAD_F(0x0cb19346));
    NORMAL(8, MAD_F(0x0acf37ad), MAD_F(0x0bcbe352));
# undef NORMAL
    break;

  case 1:  /* start block */
    for (i = 0; i < 9; ++i) {
      c = mad_f_mul( x[9 + i], window_l[i])      + overlap[i];
      d = mad_f_mul(-x[9 + i], window_l[17 - i]) + overlap[17 - i];
      SAMPLE(i, c);
      SAMPLE(17 - i, d);
    }

    for (i = 0; i <  6; ++i) overlap[i] = -x[8 - i];
    for (i = 6; i <  9; ++i) {
      overlap[i]      = mad_f_mul(-x[8 - i], window_s[i]);
      overlap[17 - i] = mad_f_mul(-x[8 - i], window_s[17 - i]);
    }
    for (i = 12; i < 18; ++i) overlap[i] = 0;
    break;

  case 3:  /* stop block */
    for (i = 0; i < 9; ++i) {
      c = overlap[i];
      d = overlap[17 - i];
      if (i < 6)
	d -= x[9 + i];
      else {
	c += mad_f_mul( x[9 + i], window_s[i - 6]);
	d += mad_f_mul(-x[9 + i], window_s[11 - i]);
      }
      SAMPLE(i, c);
      SAMPLE(17 - i, d);
    }

    for (i = 0; i < 9; ++i) {
      overlap[i]      = mad_f_mul(-x[8 - i], window_l[17 - i]);
      overlap[17 - i] = mad_f_mul(-x[8 - i], window_l[i]);
    }
    break;
  }

# undef SAMPLE
}
# endif  /* ASO_IMDCT */

/*
 * NAME:	III_hybrid_s()
 * DESCRIPTION:	perform IMDCT, windowing, overlap-add and frequency inversion
 *		for short blocks
 */
static
void III_hybrid_s(mad_fixed_t const X[18], mad_fixed_t overlap[18],
		  mad_fixed_t sample[18][32], unsigned int sb)
{
  mad_fixed_t y[3][3], z[3][3], a, b, c, d;
  mad_fixed_t const invert = -(sb & 1);	/* odd samples of odd subbands */
  register mad_fixed64hi_t hi;
  register mad_fixed64lo_t lo;
  unsigned int w;

  /*
   * The 12 outputs of the IMDCT of the window w are y[w][0] to y[w][2],
   * -y[w][2] to -y[w][0], z[w][0] to z[w][2] and z[w][2] to z[w][0].
   */

  for (w = 0; w < 3; ++w) {
# define SUM(out, s)  \
    MAD_F_ML0(hi, lo, X[0], MAD_F_CL(imdct_s[s][0]));  \
    MAD_F_MLA(hi, lo, X[1], MAD_F_CL(imdct_s[s][1]));  \
    MAD_F_MLA(hi, lo, X[2], MAD_F_CL(imdct_s[s][2]));  \
    MAD_F_MLA(hi, lo, X[3], MAD_F_CL(imdct_s[s][3]));  \
    MAD_F_MLA(hi, lo, X[4], MAD_F_CL(imdct_s[s][4]));  \
    MAD_F_MLA(hi, lo, X[5], MAD_F_CL(imdct_s[s][5]));  \
    out = MAD_F_MLZC(hi, lo, X[0] * MAD_F_CH(imdct_s[s][0]) +  \
			     X[1] * MAD_F_CH(imdct_s[s][1]) +  \
			     X[2] * MAD_F_CH(imdct_s[s][2]) +  \
			     X[3] * MAD_F_CH(imdct_s[s][3]) +  \
			     X[4] * MAD_F_CH(imdct_s[s][4]) +  \
			     X[5] * MAD_F_CH(imdct_s[s][5]))

    __dcache_line_fetch(&overlap[8 * w]);

    SUM(y[w][0], 0);
    SUM(z[w][0], 1);
    SUM(y[w][1], 2);
    SUM(z[w][1], 3);
    SUM(y[w][2], 4);
    SUM(z[w][2], 5);

# undef SUM

    X += 6;
  }

  sample = (mad_fixed_t (*)[32]) &sample[0][sb];

  /* the first and the last six outputs of the three windows are zero */

  for (w = 0; w < 6; w += 2) {
    sample[w + 0][0] = overlap[w + 0];
    sample[w + 1][0] = (overlap[w + 1] ^ invert) - invert;
  }

# define SUM2(out, x1, c1, x2, c2)  \
    MAD_F_ML0(hi, lo, x1, MAD_F_CL(c1));  \
    MAD_F_MLA(hi, lo, x2, MAD_F_CL(c2));  \
    out = MAD_F_MLZC(hi, lo, x1 * MAD_F_CH(c1) + x2 * MAD_F_CH(c2))

# define SAMPLE(i, value)  \
    sample[i][0] = ((i) & 1) ? ((value) ^ invert) - invert : (value)

# define WINDOW(i)  \
    a = y[0][i];  \
    b = mad_f_mulc( a, window_s[i]) + overlap[6 + (i)];  \
    a = mad_f_mulc(-a, window_s[5 - (i)]) + overlap[11 - (i)];  \
    SAMPLE(6 + (i), b);  \
    SAMPLE(11 - (i), a);  \
    c = z[0][i];  \
    d = y[1][i];  \
    SUM2(a, c, window_s[5 - (i)], d, window_s[i]);  \
    d = -d;  \
    SUM2(b, c, window_s[i], d, window_s[5 - (i)]);  \
    a += overlap[12 + (i)];  \
    b += overlap[17 - (i)];  \
    SAMPLE(12 + (i), a);  \
    SAMPLE(17 - (i), b);  \
    c = z[1][i];  \
    d = y[2][i];  \
    SUM2(overlap[i], c, window_s[5 - (i)], d, window_s[i]);  \
    d = -d;  \
    SUM2(overlap[5 - (i)], c, window_s[i], d, window_s[5 - (i)]);  \
    a = z[2][i];  \
    overlap[6 + (i)] = mad_f_mulc(a, window_s[5 - (i)]);  \
    MAD_F_HIDE(a);  \
    overlap[11 - (i)] = mad_f_mulc(a, window_s[i]);  \
    overlap[12 + (i)] = 0;  \
    overlap[17 - (i)] = 0

  WINDOW(0);
  WINDOW(1);
  WINDOW(2);

# undef WINDOW
# undef SAMPLE
# undef SUM2
}

# if defined(ASO_IMDCT)
/*
 * NAME:	III_overlap()
 * DESCRIPTION:	perform overlap-add of windowed IMDCT outputs
 */
static
void III_overlap(mad_fixed_t const output[36], mad_fixed_t overlap[18],
		 mad_fixed_t sample[18][32], unsigned int sb)
{
  unsigned int i;

# if defined(ASO_INTERLEAVE2)
  {
    register mad_fixed_t tmp1, tmp2;

    tmp1 = overlap[0];
    tmp2 = overlap[1];

    for (i = 0; i < 16; i += 2) {
      sample[i + 0][sb] = output[i + 0 +  0] + tmp1;
      overlap[i + 0]    = output[i + 0 + 18];
      tmp1 = overlap[i + 2];

      sample[i + 1][sb] = output[i + 1 +  0] + tmp2;
      overlap[i + 1]    = output[i + 1 + 18];
      tmp2 = overlap[i + 3];
    }

    sample[16][sb] = output[16 +  0] + tmp1;
    overlap[16]    = output[16 + 18];
    sample[17][sb] = output[17 +  0] + tmp2;
    overlap[17]    = output[17 + 18];
  }
# elif 0
  for (i = 0; i < 18; i += 2) {
    sample[i + 0][sb] = output[i + 0 +  0] + overlap[i + 0];
    overlap[i + 0]    = output[i + 0 + 18];

    sample[i + 1][sb] = output[i + 1 +  0] + overlap[i + 1];
    overlap[i + 1]    = output[i + 1 + 18];
  }
# else
  for (i = 0; i < 18; ++i) {
    sample[i][sb] = output[i +  0] + overlap[i];
    overlap[i]    = output[i + 18];
  }
# endif
}
# endif  /* ASO_IMDCT */

/*
 * NAME:	III_overlap_z()
 * DESCRIPTION:	perform "overlap-add" of zero IMDCT outputs, then frequency
 *		inversion
 */
static
void III_overlap_z(mad_fixed_t overlap[18],
		   mad_fixed_t sample[18][32], unsigned int sb)
{
  mad_fixed_t const invert = -(sb & 1);	/* odd samples of odd subbands */
  register mad_fixed_t tmp1, tmp2, nonzero;
  unsigned int i;

  nonzero = 0;
  for (i = 0; i < 18; i += 2) {
    tmp1 = overlap[i + 0];
    tmp2 = overlap[i + 1];
    nonzero |= tmp1 | tmp2;

    sample[i + 0][sb] = tmp1;
    sample[i + 1][sb] = (tmp2 ^ invert) - invert;
  }

  if (nonzero) {  /* else, no cache line to write back */
    for (i = 0; i < 18; ++i)
      overlap[i] = 0;
  }
}

# if defined(ASO_IMDCT)
/*
 * NAME:	III_freqinver()
 * DESCRIPTION:	perform subband frequency inversion for odd sample lines
 */
static
void III_freqinver(mad_fixed_t sample[18][32], unsigned int sb)
{
  unsigned int i;

# if 1 || defined(ASO_INTERLEAVE1) || defined(ASO_INTERLEAVE2)
  {
    register mad_fixed_t tmp1, tmp2;

    tmp1 = sample[1][sb];
    tmp2 = sample[3][sb];

    for (i = 1; i < 13; i += 4) {
      sample[i + 0][sb] = -tmp1;
      tmp1 = sample[i + 4][sb];
      sample[i + 2][sb] = -tmp2;
      tmp2 = sample[i + 6][sb];
    }

    sample[13][sb] = -tmp1;
    tmp1 = sample[17][sb];
    sample[15][sb] = -tmp2;
    sample[17][sb] = -tmp1;
  }
# else
  for (i = 1; i < 18; i += 2)
    sample[i][sb] = -sample[i][sb];
# endif
}
# endif  /* ASO_IMDCT */

/*
 * NAME:	III_decode()
 * DESCRIPTION:	decode frame main_data
 */
static
enum mad_error III_decode(struct mad_bitptr *ptr, struct mad_frame *frame,
			  struct sideinfo *si, unsigned int nch)
{
  struct mad_header *header = &frame->header;
  unsigned int sfreqi, ngr, gr;

  {
    unsigned int sfreq;

    sfreq = header->samplerate;
    if (header->flags & MAD_FLAG_MPEG_2_5_EXT)
      sfreq *= 2;

    /* 48000 => 0, 44100 => 1, 32000 => 2,
       24000 => 3, 22050 => 4, 16000 => 5 */
    sfreqi = ((sfreq >>  7) & 0x000f) +
             ((sfreq >> 15) & 0x0001) - 8;

    if (header->flags & MAD_FLAG_MPEG_2_5_EXT)
      sfreqi += 3;
  }

  /* scalefactors, Huffman decoding, requantization */

  ngr = (header->flags & MAD_FLAG_LSF_EXT) ? 1 : 2;

  for (gr = 0; gr < ngr; ++gr) {
    struct granule *granule = &si->gr[gr];
    unsigned char const *sfbwidth[2];
    mad_fixed_t xr[2][576];
    unsigned int ch;
    enum mad_error error;

    for (ch = 0; ch < nch; ++ch) {
      struct channel *channel = &granule->ch[ch];
      unsigned int part2_length;

      sfbwidth[ch] = sfbwidth_table[sfreqi].l;
      if (channel->block_type == 2) {
	sfbwidth[ch] = (channel->flags & mixed_block_flag) ?
	  sfbwidth_table[sfreqi].m : sfbwidth_table[sfreqi].s;
      }

      if (header->flags & MAD_FLAG_LSF_EXT) {
	part2_length = III_scalefactors_lsf(ptr, channel,
					    ch == 0 ? 0 : &si->gr[1].ch[1],
					    header->mode_extension);
      }
      else {
	part2_length = III_scalefactors(ptr, channel, &si->gr[0].ch[ch],
					gr == 0 ? 0 : si->scfsi[ch]);
      }

      error = III_huffdecode(ptr, xr[ch], channel, sfbwidth[ch], part2_length);
      if (error)
	return error;
    }

    /* joint stereo processing */

    if (header->mode == MAD_MODE_JOINT_STEREO && header->mode_extension) {
      unsigned int lines;

      lines = granule->ch[0].lines;
      if (lines < granule->ch[1].lines)
	lines = granule->ch[1].lines;

      error = III_stereo(xr, granule, header, sfbwidth[0], lines);
      if (error)
	return error;

      granule->ch[0].lines = granule->ch[1].lines = lines;
    }

    /* reordering, alias reduction, IMDCT, overlap-add, frequency inversion */

    for (ch = 0; ch < nch; ++ch) {
      struct channel const *channel = &granule->ch[ch];
      mad_fixed_t (*sample)[32] = &frame->sbsample[ch][18 * gr];
      unsigned int sb, l, sblimit;
# if defined(ASO_IMDCT)
      mad_fixed_t output[36];
# endif

# if defined(MPU_JZ4740)
      /* the 18 * 32 samples are all going to be written */
      {
	unsigned long line = ((unsigned long) sample + DCACHE_LINE_SIZE - 1) &
	  -DCACHE_LINE_SIZE;

	for (; line + DCACHE_LINE_SIZE <= (unsigned long) &sample[18];
	     line += DCACHE_LINE_SIZE)
	  __dcache_line_prepare(line);
      }
# endif

      if (channel->block_type == 2) {
	sblimit = III_reorder(xr[ch], channel, sfbwidth[ch]);

# if !defined(OPT_STRICT)
	/*
	 * According to ISO/IEC 11172-3, "Alias reduction is not applied for
	 * granules with block_type == 2 (short block)." However, other
	 * sources suggest alias reduction should indeed be performed on the
	 * lower two subbands of mixed blocks. Most other implementations do
	 * this, so by default we will too.
	 */
	if (channel->flags & mixed_block_flag)
	  III_aliasreduce(xr[ch], 36);
# endif
      }
      else {
	/* the alias reduction adds at most 8 lines to the nonzero ones */
	sblimit = (channel->lines + 8 + 17) / 18;
	if (sblimit < 2)
	  sblimit = 2;
	else if (sblimit > 32)
	  sblimit = 32;

	III_aliasreduce(xr[ch], 18 * sblimit);
      }

      l = 0;

      /* subbands 0-1 */

      if (channel->block_type != 2 || (channel->flags & mixed_block_flag)) {
	unsigned int block_type;

	block_type = channel->block_type;
	if (channel->flags & mixed_block_flag)
	  block_type = 0;

	/* long blocks */
	for (sb = 0; sb < 2; ++sb, l += 18) {
# if defined(ASO_IMDCT)
	  III_imdct_l(&xr[ch][l], output, block_type);
	  III_overlap(output, (*frame->overlap)[ch][sb], sample, sb);

	  if (sb & 1)
	    III_freqinver(sample, sb);
# else
	  III_hybrid_l(&xr[ch][l], (*frame->overlap)[ch][sb], sample, sb,
		       block_type);
# endif
	}
      }
      else {
	/* short blocks */
	for (sb = 0; sb < 2; ++sb, l += 18)
	  III_hybrid_s(&xr[ch][l], (*frame->overlap)[ch][sb], sample, sb);
      }

      /* (nonzero) subbands 2-31 */

      if (channel->block_type != 2) {
	/* long blocks */
	for (sb = 2; sb < sblimit; ++sb, l += 18) {
# if defined(ASO_IMDCT)
	  III_imdct_l(&xr[ch][l], output, channel->block_type);
	  III_overlap(output, (*frame->overlap)[ch][sb], sample, sb);

	  if (sb & 1)
	    III_freqinver(sample, sb);
# else
	  III_hybrid_l(&xr[ch][l], (*frame->overlap)[ch][sb], sample, sb,
		       channel->block_type);
# endif
	}
      }
      else {
	/* short blocks */
	for (sb = 2; sb < sblimit; ++sb, l += 18)
	  III_hybrid_s(&xr[ch][l], (*frame->overlap)[ch][sb], sample, sb);
      }

      /* remaining (zero) subbands */

      for (; sb < 32; ++sb)
	III_overlap_z((*frame->overlap)[ch][sb], sample, sb);
    }
  }

  return MAD_ERROR_NONE;
}

/*
 * NAME:	layer->III()
 * DESCRIPTION:	decode a single Layer III frame
 */
int mad_layer_III(struct mad_stream *stream, struct mad_frame *frame)
{
  struct mad_header *header = &frame->header;
  unsigned int nch, priv_bitlen, next_md_begin = 0;
  unsigned int si_len, data_bitlen, md_len;
  unsigned int frame_space, frame_used, frame_free;
  struct mad_bitptr ptr;
  struct sideinfo si;
  enum mad_error error;
  int result = 0;

  /* allocate Layer III dynamic structures */

  if (stream->main_data == 0) {
    stream->main_data = malloc(MAD_BUFFER_MDLEN);
    if (stream->main_data == 0) {
      stream->error = MAD_ERROR_NOMEM;
      return -1;
    }
  }

  if (frame->overlap == 0) {
    frame->overlap = calloc(2 * 32 * 18, sizeof(mad_fixed_t));
    if (frame->overlap == 0) {
      stream->error = MAD_ERROR_NOMEM;
      return -1;
    }
  }

  nch = MAD_NCHANNELS(header);
  si_len = (header->flags & MAD_FLAG_LSF_EXT) ?
    (nch == 1 ? 9 : 17) : (nch == 1 ? 17 : 32);

  /* check frame sanity */

  if (stream->next_frame - mad_bit_nextbyte(&stream->ptr) <
      (signed int) si_len) {
    stream->error = MAD_ERROR_BADFRAMELEN;
    stream->md_len = 0;
    return -1;
  }

  /* check CRC word */

  if (header->flags & MAD_FLAG_PROTECTION) {
    header->crc_check =
      mad_bit_crc(stream->ptr, si_len * CHAR_BIT, header->crc_check);

    if (header->crc_check != header->crc_target &&
	!(frame->options & MAD_OPTION_IGNORECRC)) {
      stream->error = MAD_ERROR_BADCRC;
      result = -1;
    }
  }

  /* decode frame side information */

  error = III_sideinfo(&stream->ptr, nch, header->flags & MAD_FLAG_LSF_EXT,
		       &si, &data_bitlen, &priv_bitlen);
  if (error && result == 0) {
    stream->error = error;
    result = -1;
  }

  header->flags        |= priv_bitlen;
  header->private_bits |= si.private_bits;

  /* find main_data of next frame */

  {
    struct mad_bitptr peek;
    unsigned long header;

    mad_bit_init(&peek, stream->next_frame);

    header = mad_bit_read(&peek, 32);
    if ((header & 0xffe60000L) /* syncword | layer */ == 0xffe20000L) {
      if (!(header & 0x00010000L))  /* protection_bit */
	mad_bit_skip(&peek, 16);  /* crc_check */

      next_md_begin =
	mad_bit_read(&peek, (header & 0x00080000L) /* ID */ ? 9 : 8);
    }

    mad_bit_finish(&peek);
  }

  /* find main_data of this frame */

  frame_space = stream->next_frame - mad_bit_nextbyte(&stream->ptr);

  if (next_md_begin > si.main_data_begin + frame_space)
    next_md_begin = 0;

  md_len = si.main_data_begin + frame_space - next_md_begin;

  frame_used = 0;

  if (si.main_data_begin == 0) {
    ptr = stream->ptr;
    stream->md_len = 0;

    frame_used = md_len;
  }
  else {
    /* a free format frame can be larger than the buffer */
    if (si.main_data_begin > stream->md_len ||
	stream->md_len + frame_space - next_md_begin >
	MAD_BUFFER_MDLEN - MAD_BUFFER_GUARD) {
      if (result == 0) {
	stream->error = MAD_ERROR_BADDATAPTR;
	result = -1;
      }
    }
    else {
      mad_bit_init(&ptr,
		   *stream->main_data + stream->md_len - si.main_data_begin);

      if (md_len > si.main_data_begin) {
	memcpy(*stream->main_data + stream->md_len,
	       mad_bit_nextbyte(&stream->ptr),
	       frame_used = md_len - si.main_data_begin);
	stream->md_len += frame_used;
      }
    }
  }

  frame_free = frame_space - frame_used;

  /* decode main_data */

  if (result == 0) {
    error = III_decode(&ptr, frame, &si, nch);
    if (error) {
      stream->error = error;
      result = -1;
    }

    /* designate ancillary bits */

    stream->anc_ptr    = ptr;
    stream->anc_bitlen = md_len * CHAR_BIT - data_bitlen;
  }

# if 0 && defined(DEBUG)
  fprintf(stderr,
	  "main_data_begin:%u, md_len:%u, frame_free:%u, "
	  "data_bitlen:%u, anc_bitlen: %u\n",
	  si.main_data_begin, md_len, frame_free,
	  data_bitlen, stream->anc_bitlen);
# endif

  /* preload main_data buffer with up to 511 bytes for next frame(s) */

  if (frame_free >= next_md_begin) {
    memcpy(*stream->main_data,
	   stream->next_frame - next_md_begin, next_md_begin);
    stream->md_len = next_md_begin;
  }
  else {
    if (md_len < si.main_data_begin) {
      unsigned int extra;

      extra = si.main_data_begin - md_len;
      if (extra + frame_free > next_md_begin)
	extra = next_md_begin - frame_free;

      if (extra < stream->md_len) {
	memmove(*stream->main_data,
		*stream->main_data + stream->md_len - extra, extra);
	stream->md_len = extra;
      }
    }
    else
      stream->md_len = 0;

    memcpy(*stream->main_data + stream->md_len,
	   stream->next_frame - frame_free, frame_free);
    stream->md_len += frame_free;
  }

  return result;
}
