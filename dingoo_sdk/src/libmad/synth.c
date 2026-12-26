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
 * $Id: synth.c,v 1.25 2004/01/23 09:41:33 rob Exp $
 */

# ifdef HAVE_CONFIG_H
#  include "config.h"
# endif

# include "global.h"

# if defined(MPU_JZ4740)
#  include <dingoo/cache.h>
# endif

# include "fixed.h"
# include "frame.h"
# include "synth.h"

/*
 * NAME:	synth->init()
 * DESCRIPTION:	initialize synth struct
 */
void mad_synth_init(struct mad_synth *synth)
{
  mad_synth_mute(synth);

  synth->phase = 0;

  synth->pcm.samplerate = 0;
  synth->pcm.channels   = 0;
  synth->pcm.length     = 0;
}

/*
 * NAME:	synth->mute()
 * DESCRIPTION:	zero all polyphase filterbank values, resetting synthesis
 */
void mad_synth_mute(struct mad_synth *synth)
{
  unsigned int ch, s, v;

  for (ch = 0; ch < 2; ++ch) {
    for (s = 0; s < 16; ++s) {
      for (v = 0; v < 8; ++v) {
	synth->filter[ch][0][0][s][v] = synth->filter[ch][0][1][s][v] =
	synth->filter[ch][1][0][s][v] = synth->filter[ch][1][1][s][v] = 0;
      }
    }
  }
}

/*
 * An optional optimization called here the Subband Synthesis Optimization
 * (SSO) improves the performance of subband synthesis at the expense of
 * accuracy.
 *
 * The idea is to simplify 32x32->64-bit multiplication to 32x32->32 such
 * that extra scaling and rounding are not necessary. This often allows the
 * compiler to use faster 32-bit multiply-accumulate instructions instead of
 * explicit 64-bit multiply, shift, and add instructions.
 *
 * SSO works like this: a full 32x32->64-bit multiply of two mad_fixed_t
 * values requires the result to be right-shifted 28 bits to be properly
 * scaled to the same fixed-point format. Right shifts can be applied at any
 * time to either operand or to the result, so the optimization involves
 * careful placement of these shifts to minimize the loss of accuracy.
 *
 * First, a 14-bit shift is applied with rounding at compile-time to the D[]
 * table of coefficients for the subband synthesis window. This only loses 2
 * bits of accuracy because the lower 12 bits are always zero. A second
 * 12-bit shift occurs after the DCT calculation. This loses 12 bits of
 * accuracy. Finally, a third 2-bit shift occurs just before the sample is
 * saved in the PCM buffer. 14 + 12 + 2 == 28 bits.
 */

/* FPM_DEFAULT without OPT_SSO will actually lose accuracy and performance */

# if defined(FPM_DEFAULT) && !defined(OPT_SSO)
#  define OPT_SSO
# endif

/* second SSO shift, with rounding */

# if defined(OPT_SSO)
#  define SHIFT(x)  (((x) + (1L << 11)) >> 12)
# else
#  define SHIFT(x)  (x)
# endif

/* possible DCT speed optimization */

# if defined(OPT_SPEED) && defined(MAD_F_MLX)
#  define OPT_DCTO
#  define MUL(x, y)  \
    ({ mad_fixed64hi_t hi;  \
       mad_fixed64lo_t lo;  \
       MAD_F_MLX(hi, lo, (x), (y));  \
       hi << (32 - MAD_F_SCALEBITS - 3);  \
    })
# else
#  undef OPT_DCTO
#  define MUL(x, y)  mad_f_mulc((x), (y))
# endif

/*
 * NAME:	dct32()
 * DESCRIPTION:	perform fast in[32]->out[32] DCT
 */
static
void dct32(mad_fixed_t const in[32], unsigned int slot,
	   mad_fixed_t lo[16][8], mad_fixed_t hi[16][8])
{
  mad_fixed_t t[4][8];
  mad_fixed_t t0, t1, t2, t3, t4, t5, t6, t7;

  /* costab[i] = cos(PI / (2 * 32) * i) */

# if defined(OPT_DCTO)
#  define costab1	MAD_F(0x7fd8878e)
#  define costab2	MAD_F(0x7f62368f)
#  define costab3	MAD_F(0x7e9d55fc)
#  define costab4	MAD_F(0x7d8a5f40)
#  define costab5	MAD_F(0x7c29fbee)
#  define costab6	MAD_F(0x7a7d055b)
#  define costab7	MAD_F(0x78848414)
#  define costab8	MAD_F(0x7641af3d)
#  define costab9	MAD_F(0x73b5ebd1)
#  define costab10	MAD_F(0x70e2cbc6)
#  define costab11	MAD_F(0x6dca0d14)
#  define costab12	MAD_F(0x6a6d98a4)
#  define costab13	MAD_F(0x66cf8120)
#  define costab14	MAD_F(0x62f201ac)
#  define costab15	MAD_F(0x5ed77c8a)
#  define costab16	MAD_F(0x5a82799a)
#  define costab17	MAD_F(0x55f5a4d2)
#  define costab18	MAD_F(0x5133cc94)
#  define costab19	MAD_F(0x4c3fdff4)
#  define costab20	MAD_F(0x471cece7)
#  define costab21	MAD_F(0x41ce1e65)
#  define costab22	MAD_F(0x3c56ba70)
#  define costab23	MAD_F(0x36ba2014)
#  define costab24	MAD_F(0x30fbc54d)
#  define costab25	MAD_F(0x2b1f34eb)
#  define costab26	MAD_F(0x25280c5e)
#  define costab27	MAD_F(0x1f19f97b)
#  define costab28	MAD_F(0x18f8b83c)
#  define costab29	MAD_F(0x12c8106f)
#  define costab30	MAD_F(0x0c8bd35e)
#  define costab31	MAD_F(0x0647d97c)
# else
#  define costab1	MAD_F(0x0ffb10f2)  /* 0.998795456 */
#  define costab2	MAD_F(0x0fec46d2)  /* 0.995184727 */
#  define costab3	MAD_F(0x0fd3aac0)  /* 0.989176510 */
#  define costab4	MAD_F(0x0fb14be8)  /* 0.980785280 */
#  define costab5	MAD_F(0x0f853f7e)  /* 0.970031253 */
#  define costab6	MAD_F(0x0f4fa0ab)  /* 0.956940336 */
#  define costab7	MAD_F(0x0f109082)  /* 0.941544065 */
#  define costab8	MAD_F(0x0ec835e8)  /* 0.923879533 */
#  define costab9	MAD_F(0x0e76bd7a)  /* 0.903989293 */
#  define costab10	MAD_F(0x0e1c5979)  /* 0.881921264 */
#  define costab11	MAD_F(0x0db941a3)  /* 0.857728610 */
#  define costab12	MAD_F(0x0d4db315)  /* 0.831469612 */
#  define costab13	MAD_F(0x0cd9f024)  /* 0.803207531 */
#  define costab14	MAD_F(0x0c5e4036)  /* 0.773010453 */
#  define costab15	MAD_F(0x0bdaef91)  /* 0.740951125 */
#  define costab16	MAD_F(0x0b504f33)  /* 0.707106781 */
#  define costab17	MAD_F(0x0abeb49a)  /* 0.671558955 */
#  define costab18	MAD_F(0x0a267993)  /* 0.634393284 */
#  define costab19	MAD_F(0x0987fbfe)  /* 0.595699304 */
#  define costab20	MAD_F(0x08e39d9d)  /* 0.555570233 */
#  define costab21	MAD_F(0x0839c3cd)  /* 0.514102744 */
#  define costab22	MAD_F(0x078ad74e)  /* 0.471396737 */
#  define costab23	MAD_F(0x06d74402)  /* 0.427555093 */
#  define costab24	MAD_F(0x061f78aa)  /* 0.382683432 */
#  define costab25	MAD_F(0x0563e69d)  /* 0.336889853 */
#  define costab26	MAD_F(0x04a5018c)  /* 0.290284677 */
#  define costab27	MAD_F(0x03e33f2f)  /* 0.242980180 */
#  define costab28	MAD_F(0x031f1708)  /* 0.195090322 */
#  define costab29	MAD_F(0x0259020e)  /* 0.146730474 */
#  define costab30	MAD_F(0x01917a6c)  /* 0.098017140 */
#  define costab31	MAD_F(0x00c8fb30)  /* 0.049067674 */
# endif

/*
 * The first two stages, on in[i], in[31 - i], in[15 - i] and in[16 + i]: one
 * value for each of the four 8-point DCTs that remain.
 */
# define DCT32_IN(g, i, c1, c2, c3)  \
    do {  \
      mad_fixed_t __a, __b, __c, __d;  \
      __a = in[i];		__b = in[31 - (i)];  \
      __c = in[15 - (i)];	__d = in[16 + (i)];  \
      t0 = __a + __b;	__a = MUL(__a - __b, c1);  \
      t1 = __c + __d;	__c = MUL(__c - __d, c2);  \
      t[0][g] = t0  + t1;	t[2][g] = MUL(t0  - t1,  c3);  \
      t[1][g] = __a + __c;	t[3][g] = MUL(__a - __c, c3);  \
    } while (0)

/*
 * 8-point DCT of x[], in t0 to t7.
 */
# define DCT8(x)  \
    do {  \
      mad_fixed_t __a, __b, __c, __d, __e, __f, __g, __h;  \
      t0  = (x)[0];		t1  = (x)[1];  \
      t2  = (x)[2];		t3  = (x)[3];  \
      __a = t0 + t1;		__e = MUL(t0 - t1, costab4);  \
      __b = t2 + t3;		__f = MUL(t2 - t3, costab28);  \
      t4  = (x)[4];		t5  = (x)[5];  \
      t6  = (x)[6];		t7  = (x)[7];  \
      __c = t4 + t5;		__g = MUL(t4 - t5, costab12);  \
      __d = t6 + t7;		__h = MUL(t6 - t7, costab20);  \
      t0  = __a + __b;		t2  = MUL(__a - __b, costab8);  \
      t4  = __c + __d;		t6  = MUL(__c - __d, costab24);  \
      t1  = __e + __f;		t3  = MUL(__e - __f, costab8);  \
      t5  = __g + __h;		t7  = MUL(__g - __h, costab24);  \
      __a = t0 + t4;		t4  = MUL(t0 - t4, costab16);  \
      __b = t2 + t6;		t6  = MUL(t2 - t6, costab16) * 2 - __b;  \
      __c = t1 + t5;		t5  = MUL(t1 - t5, costab16) * 2;  \
      __d = t3 + t7;		t7  = MUL(t3 - t7, costab16) * 2 - __d;  \
      t0  = __a;  \
      t1  = __c;  \
      t2  = __b;  \
      t3  = __d * 2 - t1;  \
      t5  = t5  - t3;  \
      t7  = t7  * 2 - t5;  \
    } while (0)

  DCT32_IN(0, 0, costab1,  costab31, costab2);
  DCT32_IN(1, 7, costab15, costab17, costab30);
  DCT32_IN(2, 3, costab7,  costab25, costab14);
  DCT32_IN(3, 4, costab9,  costab23, costab18);
  DCT32_IN(4, 1, costab3,  costab29, costab6);
  DCT32_IN(5, 6, costab13, costab19, costab26);
  DCT32_IN(6, 2, costab5,  costab27, costab10);
  DCT32_IN(7, 5, costab11, costab21, costab22);

  DCT8(t[0]);

  /*  0 */ hi[15][slot] = SHIFT(t0);
  /*  4 */ hi[11][slot] = SHIFT(t1);
  /*  8 */ hi[ 7][slot] = SHIFT(t2);
  /* 12 */ hi[ 3][slot] = SHIFT(t3);
  /* 16 */ lo[ 0][slot] = SHIFT(t4);
  /* 20 */ lo[ 4][slot] = SHIFT(t5);
  /* 24 */ lo[ 8][slot] = SHIFT(t6);
  /* 28 */ lo[12][slot] = SHIFT(t7);

  /* each of the other outputs needs the one two (four) places before */

  DCT8(t[2]);

  /*  2 */ hi[13][slot] = SHIFT(t0);
  t1 = t1 * 2 - t0;
  /*  6 */ hi[ 9][slot] = SHIFT(t1);
  t2 = t2 * 2 - t1;
  /* 10 */ hi[ 5][slot] = SHIFT(t2);
  t3 = t3 * 2 - t2;
  /* 14 */ hi[ 1][slot] = SHIFT(t3);
  t4 = t4 * 2 - t3;
  /* 18 */ lo[ 2][slot] = SHIFT(t4);
  t5 = t5 * 2 - t4;
  /* 22 */ lo[ 6][slot] = SHIFT(t5);
  t6 = t6 * 2 - t5;
  /* 26 */ lo[10][slot] = SHIFT(t6);
  t7 = t7 * 2 - t6;
  /* 30 */ lo[14][slot] = SHIFT(t7);

  DCT8(t[3]);

  t1 = t1 * 2 - t0;
  t2 = t2 * 2 - t1;
  t3 = t3 * 2 - t2;
  t4 = t4 * 2 - t3;
  t5 = t5 * 2 - t4;
  t6 = t6 * 2 - t5;
  t7 = t7 * 2 - t6;

  t[3][0] = t0;  t[3][1] = t1;  t[3][2] = t2;  t[3][3] = t3;
  t[3][4] = t4;  t[3][5] = t5;  t[3][6] = t6;  t[3][7] = t7;

  DCT8(t[1]);

  /*  1 */ hi[14][slot] = SHIFT(t0);
  t0 = t[3][0] * 2 - t0;
  /*  3 */ hi[12][slot] = SHIFT(t0);
  t1 = t1 * 2 - t0;
  /*  5 */ hi[10][slot] = SHIFT(t1);
  t1 = t[3][1] * 2 - t1;
  /*  7 */ hi[ 8][slot] = SHIFT(t1);
  t2 = t2 * 2 - t1;
  /*  9 */ hi[ 6][slot] = SHIFT(t2);
  t2 = t[3][2] * 2 - t2;
  /* 11 */ hi[ 4][slot] = SHIFT(t2);
  t3 = t3 * 2 - t2;
  /* 13 */ hi[ 2][slot] = SHIFT(t3);
  t3 = t[3][3] * 2 - t3;
  /* 15 */ hi[ 0][slot] = SHIFT(t3);
  t4 = t4 * 2 - t3;
  /* 17 */ lo[ 1][slot] = SHIFT(t4);
  t4 = t[3][4] * 2 - t4;
  /* 19 */ lo[ 3][slot] = SHIFT(t4);
  t5 = t5 * 2 - t4;
  /* 21 */ lo[ 5][slot] = SHIFT(t5);
  t5 = t[3][5] * 2 - t5;
  /* 23 */ lo[ 7][slot] = SHIFT(t5);
  t6 = t6 * 2 - t5;
  /* 25 */ lo[ 9][slot] = SHIFT(t6);
  t6 = t[3][6] * 2 - t6;
  /* 27 */ lo[11][slot] = SHIFT(t6);
  t7 = t7 * 2 - t6;
  /* 29 */ lo[13][slot] = SHIFT(t7);
  t7 = t[3][7] * 2 - t7;
  /* 31 */ lo[15][slot] = SHIFT(t7);

  /*
   * Totals:
   *  80 multiplies
   *  80 additions
   * 119 subtractions
   *  49 shifts (not counting SSO)
   */
}

# undef DCT32_IN
# undef DCT8
# undef MUL
# undef SHIFT

/* third SSO shift and/or D[] optimization preshift */

# if defined(OPT_SSO)
#  if MAD_F_FRACBITS != 28
#   error "MAD_F_FRACBITS must be 28 to use OPT_SSO"
#  endif
#  define ML0(hi, lo, x, y)	((lo)  = (x) * (y))
#  define MLA(hi, lo, x, y)	((lo) += (x) * (y))
#  define MLN(hi, lo)		((lo)  = -(lo))
#  define MLZ(hi, lo)		((void) (hi), (mad_fixed_t) (lo))
#  define SHIFT(x)		((x) >> 2)
#  define PRESHIFT(x)		((MAD_F(x) + (1L << 13)) >> 14)
# else
#  define ML0(hi, lo, x, y)	MAD_F_ML0((hi), (lo), (x), (y))
#  define MLA(hi, lo, x, y)	MAD_F_MLA((hi), (lo), (x), (y))
#  define MLN(hi, lo)		MAD_F_MLN((hi), (lo))
#  define MLZ(hi, lo)		MAD_F_MLZ((hi), (lo))
#  define SHIFT(x)		(x)
#  if defined(MAD_F_SCALEBITS)
#   undef  MAD_F_SCALEBITS
#   define MAD_F_SCALEBITS	(MAD_F_FRACBITS - 12)
#   define PRESHIFT(x)		(MAD_F(x) >> 12)
#  else
#   define PRESHIFT(x)		MAD_F(x)
#  endif
# endif

static
mad_fixed_t const D[17][32] = {
# include "D.dat"
};

# if defined(ASO_SYNTH)
void synth_full(struct mad_synth *, struct mad_frame const *,
		unsigned int, unsigned int);
# elif defined(MPU_JZ4740) && defined(HAVE_MADD_ASM) && !defined(OPT_SSO)
/*
 * NAME:	synth_window()
 * DESCRIPTION:	compute 32 samples: the values of the filter by the window D[];
 *		with a step of 2, only those of even number
 *
 * A product can start every four cycles, and a value read from memory can be
 * used after four cycles.  So each product (MAC) goes with the two reads of the
 * product after the next one, and with one instruction of something else: the
 * rounding and the writing of the previous sample, the pointers, or the cache
 * for the next call.  This reads next[] ahead, and reserves the lines from
 * line to last, which the next samples will fill, without reading them.
 */
#  define MAC(op, x, y, from_x, from_y, other)  \
	    op "	%[" #x "],%[" #y "]\n\t"  \
	    "lw	%[" #x "]," from_x "\n\t"  \
	    "lw	%[" #y "]," from_y "\n\t"  \
	    other "\n\t"
#  define FE(i)	#i "*4(%[fe])"
#  define FX(i)	#i "*4(%[fx])"
#  define FO(i)	#i "*4(%[fo])"
#  define D1(i)	#i "*4(%[d1])"
#  define D2(i)	#i "*4(%[d2])"
#  define D3(i)	#i "*4(%[d3])"
#  define D4(i)	#i "*4(%[d4])"

	/* sample = (((hi << 17) | (lo >> 15)) + 1) >> 1 */
#  define ROUND1	"sll	%[hi],%[hi],17"
#  define ROUND2	"srl	%[lo],%[lo],15"
#  define ROUND3	"or	%[hi],%[hi],%[lo]"
#  define ROUND4	"addiu	%[hi],%[hi],1"
#  define ROUND5	"sra	%[hi],%[hi],1"

#  if !defined(NO_PREF4)
#   define FETCH	"pref	4,0(%[next])"
#  else
#   define FETCH	"nop"
#  endif
#  if !defined(NO_PREF30)
#   define RESERVE	"pref	30,0(%[line])"
#  else
#   define RESERVE	"nop"
#  endif

static inline
void synth_window(mad_fixed_t const *fe, mad_fixed_t const *fx,
		  mad_fixed_t const *fo, unsigned int pe, unsigned int po,
		  mad_fixed_t *pcm, mad_fixed_t const *next,
		  char *line, char *last, unsigned int step)
{
  mad_fixed_t const *d1, *d2, *d3, *d4;
  mad_fixed_t *pcm2;
  mad_fixed_t a, b, c, d, hi, lo;

  d1   = &D[0][pe];
  d2   = &D[0][po];
  d3   = &D[step][-pe];	/* D[32 - sb][i] == -D[sb][31 - i] */
  d4   = &D[step][-po];
  fo  += 8 * (step - 1);
  pcm2 = pcm + 32 / step - 2;	/* one before; pcm at the end of the loop */

  asm volatile (
       ".set	push\n\t"
       ".set	noreorder\n\t"
       "lw	%[a]," FE(0) "\n\t"
       "lw	%[b]," D1(0) "\n\t"
       "lw	%[c]," FE(1) "\n\t"
       "lw	%[d]," D1(14) "\n\t"
       "nop\n\t"
       "nop\n\t"

       /* sample 0 */
       MAC("mult", a, b, FE(2),  D1(12), "nop")
       MAC("madd", c, d, FE(3),  D1(10), "nop")
       MAC("madd", a, b, FE(4),  D1(8),  "nop")
       MAC("madd", c, d, FE(5),  D1(6),  "nop")
       MAC("madd", a, b, FE(6),  D1(4),  "nop")
       MAC("madd", c, d, FE(7),  D1(2),  "nop")
       MAC("madd", a, b, FX(0),  D2(0),  "addu	%[d1],%[d1],%[dstep]")
       MAC("madd", c, d, FX(1),  D2(14), "addu	%[fe],%[fe],%[fstep]")
       MAC("msub", a, b, FX(2),  D2(12), "nop")
       MAC("msub", c, d, FX(3),  D2(10), "nop")
       MAC("msub", a, b, FX(4),  D2(8),  "nop")
       MAC("msub", c, d, FX(5),  D2(6),  "nop")
       MAC("msub", a, b, FX(6),  D2(4),  "nop")
       MAC("msub", c, d, FX(7),  D2(2),  "addu	%[d2],%[d2],%[dstep]")
       MAC("msub", a, b, FE(0),  D3(15), "nop")
       MAC("msub", c, d, FE(1),  D3(17), "nop")
       "mfhi	%[hi]\n"

       "1:	mflo	%[lo]\n\t"

       /* samples 31 to 17 */
       MAC("mult", a, b, FE(2),  D3(19), ROUND1)
       MAC("madd", c, d, FE(3),  D3(21), ROUND2)
       MAC("madd", a, b, FE(4),  D3(23), ROUND3)
       MAC("madd", c, d, FE(5),  D3(25), ROUND4)
       MAC("madd", a, b, FE(6),  D3(27), ROUND5)
       MAC("madd", c, d, FE(7),  D3(29), "sw	%[hi],0(%[pcm])")
       MAC("madd", a, b, FO(0),  D4(15), "addiu	%[pcm],%[pcm],4")
       MAC("madd", c, d, FO(1),  D4(17), "addu	%[d3],%[d3],%[dstep]")
       MAC("madd", a, b, FO(2),  D4(19), FETCH)
       MAC("madd", c, d, FO(3),  D4(21), "addiu	%[next],%[next],8")
       MAC("madd", a, b, FO(4),  D4(23), "nop")
       MAC("madd", c, d, FO(5),  D4(25), "nop")
       MAC("madd", a, b, FO(6),  D4(27), "nop")
       MAC("madd", c, d, FO(7),  D4(29), "addu	%[d4],%[d4],%[dstep]")
       MAC("madd", a, b, FE(0),  D1(0),  "nop")
       MAC("madd", c, d, FE(1),  D1(14), "nop")
       "mfhi	%[hi]\n\t"
       "mflo	%[lo]\n\t"

       /* samples 1 to 15 */
       MAC("mult", a, b, FE(2),  D1(12), ROUND1)
       MAC("madd", c, d, FE(3),  D1(10), ROUND2)
       MAC("madd", a, b, FE(4),  D1(8),  ROUND3)
       MAC("madd", c, d, FE(5),  D1(6),  ROUND4)
       MAC("madd", a, b, FE(6),  D1(4),  ROUND5)
       MAC("madd", c, d, FE(7),  D1(2),  "sw	%[hi],4(%[pcm2])")
       MAC("madd", a, b, FO(0),  D2(0),  "addiu	%[pcm2],%[pcm2],-4")
       MAC("madd", c, d, FO(1),  D2(14), "addu	%[d1],%[d1],%[dstep]")
       MAC("msub", a, b, FO(2),  D2(12), "addu	%[fe],%[fe],%[fstep]")
       MAC("msub", c, d, FO(3),  D2(10), RESERVE)
       MAC("msub", a, b, FO(4),  D2(8),  "addiu	%[line],%[line],32")
       MAC("msub", c, d, FO(5),  D2(6),  "sltu	%[lo],%[last],%[line]")
       MAC("msub", a, b, FO(6),  D2(4),  "movn	%[line],%[last],%[lo]")
       MAC("msub", c, d, FO(7),  D2(2),  "addu	%[d2],%[d2],%[dstep]")
       MAC("msub", a, b, FE(0),  D3(15), "addu	%[fo],%[fo],%[fstep]")
       MAC("msub", c, d, FE(1),  D3(17), "bne	%[pcm],%[pcm2],1b")
       "mfhi	%[hi]\n\t"

       /* sample 16 */
       "mflo	%[lo]\n\t"
       "lw	%[a]," FO(0) "\n\t"
       "lw	%[b]," D2(0) "\n\t"
       "lw	%[c]," FO(1) "\n\t"
       "lw	%[d]," D2(14) "\n\t"
       ROUND1 "\n\t"
       MAC("mult", a, b, FO(2),  D2(12), ROUND2)
       MAC("madd", c, d, FO(3),  D2(10), ROUND3)
       MAC("madd", a, b, FO(4),  D2(8),  ROUND4)
       MAC("madd", c, d, FO(5),  D2(6),  ROUND5)
       MAC("madd", a, b, FO(6),  D2(4),  "sw	%[hi],0(%[pcm])")
       MAC("madd", c, d, FO(7),  D2(2),  "nop")
       "madd	%[a],%[b]\n\t"
       "madd	%[c],%[d]\n\t"
       "mfhi	%[hi]\n\t"
       "mflo	%[lo]\n\t"
       ROUND1 "\n\t"
       ROUND2 "\n\t"
       ROUND3 "\n\t"
       ROUND4 "\n\t"
       ROUND5 "\n\t"
       "subu	%[hi],$0,%[hi]\n\t"
       "sw	%[hi],4(%[pcm])\n\t"
       ".set	pop"
       : [fe] "+r" (fe), [fo] "+r" (fo), [d1] "+r" (d1), [d2] "+r" (d2),
	 [d3] "+r" (d3), [d4] "+r" (d4), [pcm] "+r" (pcm), [pcm2] "+r" (pcm2),
	 [next] "+r" (next), [line] "+r" (line),
	 [a] "=&r" (a), [b] "=&r" (b), [c] "=&r" (c), [d] "=&r" (d),
	 [hi] "=&r" (hi), [lo] "=&r" (lo)
       : [fx] "r" (fx), [last] "r" (last),
	 [fstep] "r" (step * 8 * 4), [dstep] "r" (step * 32 * 4)
       : "hi", "lo", "memory");
}

#  undef MAC
#  undef FE
#  undef FX
#  undef FO
#  undef D1
#  undef D2
#  undef D3
#  undef D4
#  undef ROUND1
#  undef ROUND2
#  undef ROUND3
#  undef ROUND4
#  undef ROUND5
#  undef FETCH
#  undef RESERVE

/*
 * NAME:	synth_slots()
 * DESCRIPTION:	perform PCM synthesis, keeping one sample out of step (1 or 2)
 */
static inline
void synth_slots(struct mad_synth *synth, struct mad_frame const *frame,
		 unsigned int nch, unsigned int first, unsigned int ns,
		 unsigned int step)
{
  unsigned int phase, ch, s;
  mad_fixed_t *pcm, (*filter)[2][16][8];
  mad_fixed_t const (*sbsample)[32], *next;
  char unused[2 * DCACHE_LINE_SIZE], *line, *last;

  for (ch = 0; ch < nch; ++ch) {
    sbsample = frame->sbsample[ch] + first;
    filter   = synth->filter[ch];
    phase    = synth->phase;
    pcm      = synth->pcm.samples[ch];

    for (s = 0; s < ns; ++s) {
      dct32(sbsample[s], phase >> 1,
	    filter[0][phase & 1], filter[1][phase & 1]);

      /* only the lines of the cache that the next samples fill entirely */

      next = sbsample[s];
      line = unused;
      if (s + 1 < ns) {
	next += 32;
	line  = (char *) (pcm + 32 / step);
      }
      line = (char *) (((unsigned long) line + DCACHE_LINE_SIZE - 1) &
		       -DCACHE_LINE_SIZE);
      last = line;
      if (s + 1 < ns) {
	last += (4 / step - 2) * DCACHE_LINE_SIZE;
	if (s + 2 < ns)
	  last += DCACHE_LINE_SIZE;
      }

      synth_window(filter[0][ phase & 1][0], filter[0][~phase & 1][0],
		   filter[1][~phase & 1][0], phase & ~1,
		   ((phase - 1) & 0xf) | 1, pcm, next, line, last, step);
      pcm += 32 / step;

      phase = (phase + 1) % 16;
    }
  }
}

/*
 * NAME:	synth->full()
 * DESCRIPTION:	perform full frequency PCM synthesis
 */
static
void synth_full(struct mad_synth *synth, struct mad_frame const *frame,
		unsigned int nch, unsigned int first, unsigned int ns)
{
  synth_slots(synth, frame, nch, first, ns, 1);
}

/*
 * NAME:	synth->half()
 * DESCRIPTION:	perform half frequency PCM synthesis
 */
static
void synth_half(struct mad_synth *synth, struct mad_frame const *frame,
		unsigned int nch, unsigned int first, unsigned int ns)
{
  synth_slots(synth, frame, nch, first, ns, 2);
}

#  define HAVE_SYNTH_HALF
# else
/*
 * NAME:	synth->full()
 * DESCRIPTION:	perform full frequency PCM synthesis
 */
static
void synth_full(struct mad_synth *synth, struct mad_frame const *frame,
		unsigned int nch, unsigned int first, unsigned int ns)
{
  unsigned int phase, ch, s, sb, pe, po;
  mad_fixed_t *pcm1, *pcm2, (*filter)[2][2][16][8];
  mad_fixed_t const (*sbsample)[36][32];
  register mad_fixed_t (*fe)[8], (*fx)[8], (*fo)[8];
  register mad_fixed_t const (*Dptr)[32], *ptr;
  register mad_fixed64hi_t hi;
  register mad_fixed64lo_t lo;

  for (ch = 0; ch < nch; ++ch) {
    sbsample = &frame->sbsample[ch];
    filter   = &synth->filter[ch];
    phase    = synth->phase;
    pcm1     = synth->pcm.samples[ch];

    for (s = 0; s < ns; ++s) {
      dct32((*sbsample)[first + s], phase >> 1,
	    (*filter)[0][phase & 1], (*filter)[1][phase & 1]);

      pe = phase & ~1;
      po = ((phase - 1) & 0xf) | 1;

      /* calculate 32 samples */

      fe = &(*filter)[0][ phase & 1][0];
      fx = &(*filter)[0][~phase & 1][0];
      fo = &(*filter)[1][~phase & 1][0];

      Dptr = &D[0];

      ptr = *Dptr + po;
      ML0(hi, lo, (*fx)[0], ptr[ 0]);
      MLA(hi, lo, (*fx)[1], ptr[14]);
      MLA(hi, lo, (*fx)[2], ptr[12]);
      MLA(hi, lo, (*fx)[3], ptr[10]);
      MLA(hi, lo, (*fx)[4], ptr[ 8]);
      MLA(hi, lo, (*fx)[5], ptr[ 6]);
      MLA(hi, lo, (*fx)[6], ptr[ 4]);
      MLA(hi, lo, (*fx)[7], ptr[ 2]);
      MLN(hi, lo);

      ptr = *Dptr + pe;
      MLA(hi, lo, (*fe)[0], ptr[ 0]);
      MLA(hi, lo, (*fe)[1], ptr[14]);
      MLA(hi, lo, (*fe)[2], ptr[12]);
      MLA(hi, lo, (*fe)[3], ptr[10]);
      MLA(hi, lo, (*fe)[4], ptr[ 8]);
      MLA(hi, lo, (*fe)[5], ptr[ 6]);
      MLA(hi, lo, (*fe)[6], ptr[ 4]);
      MLA(hi, lo, (*fe)[7], ptr[ 2]);

      *pcm1++ = SHIFT(MLZ(hi, lo));

      pcm2 = pcm1 + 30;

      for (sb = 1; sb < 16; ++sb) {
	++fe;
	++Dptr;

	/* D[32 - sb][i] == -D[sb][31 - i] */

	ptr = *Dptr + po;
	ML0(hi, lo, (*fo)[0], ptr[ 0]);
	MLA(hi, lo, (*fo)[1], ptr[14]);
	MLA(hi, lo, (*fo)[2], ptr[12]);
	MLA(hi, lo, (*fo)[3], ptr[10]);
	MLA(hi, lo, (*fo)[4], ptr[ 8]);
	MLA(hi, lo, (*fo)[5], ptr[ 6]);
	MLA(hi, lo, (*fo)[6], ptr[ 4]);
	MLA(hi, lo, (*fo)[7], ptr[ 2]);
	MLN(hi, lo);

	ptr = *Dptr + pe;
	MLA(hi, lo, (*fe)[7], ptr[ 2]);
	MLA(hi, lo, (*fe)[6], ptr[ 4]);
	MLA(hi, lo, (*fe)[5], ptr[ 6]);
	MLA(hi, lo, (*fe)[4], ptr[ 8]);
	MLA(hi, lo, (*fe)[3], ptr[10]);
	MLA(hi, lo, (*fe)[2], ptr[12]);
	MLA(hi, lo, (*fe)[1], ptr[14]);
	MLA(hi, lo, (*fe)[0], ptr[ 0]);

	*pcm1++ = SHIFT(MLZ(hi, lo));

	ptr = *Dptr - pe;
	ML0(hi, lo, (*fe)[0], ptr[31 - 16]);
	MLA(hi, lo, (*fe)[1], ptr[31 - 14]);
	MLA(hi, lo, (*fe)[2], ptr[31 - 12]);
	MLA(hi, lo, (*fe)[3], ptr[31 - 10]);
	MLA(hi, lo, (*fe)[4], ptr[31 -  8]);
	MLA(hi, lo, (*fe)[5], ptr[31 -  6]);
	MLA(hi, lo, (*fe)[6], ptr[31 -  4]);
	MLA(hi, lo, (*fe)[7], ptr[31 -  2]);

	ptr = *Dptr - po;
	MLA(hi, lo, (*fo)[7], ptr[31 -  2]);
	MLA(hi, lo, (*fo)[6], ptr[31 -  4]);
	MLA(hi, lo, (*fo)[5], ptr[31 -  6]);
	MLA(hi, lo, (*fo)[4], ptr[31 -  8]);
	MLA(hi, lo, (*fo)[3], ptr[31 - 10]);
	MLA(hi, lo, (*fo)[2], ptr[31 - 12]);
	MLA(hi, lo, (*fo)[1], ptr[31 - 14]);
	MLA(hi, lo, (*fo)[0], ptr[31 - 16]);

	*pcm2-- = SHIFT(MLZ(hi, lo));

	++fo;
      }

      ++Dptr;

      ptr = *Dptr + po;
      ML0(hi, lo, (*fo)[0], ptr[ 0]);
      MLA(hi, lo, (*fo)[1], ptr[14]);
      MLA(hi, lo, (*fo)[2], ptr[12]);
      MLA(hi, lo, (*fo)[3], ptr[10]);
      MLA(hi, lo, (*fo)[4], ptr[ 8]);
      MLA(hi, lo, (*fo)[5], ptr[ 6]);
      MLA(hi, lo, (*fo)[6], ptr[ 4]);
      MLA(hi, lo, (*fo)[7], ptr[ 2]);

      *pcm1 = SHIFT(-MLZ(hi, lo));
      pcm1 += 16;

      phase = (phase + 1) % 16;
    }
  }
}
# endif

# if !defined(HAVE_SYNTH_HALF)
/*
 * NAME:	synth->half()
 * DESCRIPTION:	perform half frequency PCM synthesis
 */
static
void synth_half(struct mad_synth *synth, struct mad_frame const *frame,
		unsigned int nch, unsigned int first, unsigned int ns)
{
  unsigned int phase, ch, s, sb, pe, po;
  mad_fixed_t *pcm1, *pcm2, (*filter)[2][2][16][8];
  mad_fixed_t const (*sbsample)[36][32];
  register mad_fixed_t (*fe)[8], (*fx)[8], (*fo)[8];
  register mad_fixed_t const (*Dptr)[32], *ptr;
  register mad_fixed64hi_t hi;
  register mad_fixed64lo_t lo;

  for (ch = 0; ch < nch; ++ch) {
    sbsample = &frame->sbsample[ch];
    filter   = &synth->filter[ch];
    phase    = synth->phase;
    pcm1     = synth->pcm.samples[ch];

    for (s = 0; s < ns; ++s) {
      dct32((*sbsample)[first + s], phase >> 1,
	    (*filter)[0][phase & 1], (*filter)[1][phase & 1]);

      pe = phase & ~1;
      po = ((phase - 1) & 0xf) | 1;

      /* calculate 16 samples */

      fe = &(*filter)[0][ phase & 1][0];
      fx = &(*filter)[0][~phase & 1][0];
      fo = &(*filter)[1][~phase & 1][0];

      Dptr = &D[0];

      ptr = *Dptr + po;
      ML0(hi, lo, (*fx)[0], ptr[ 0]);
      MLA(hi, lo, (*fx)[1], ptr[14]);
      MLA(hi, lo, (*fx)[2], ptr[12]);
      MLA(hi, lo, (*fx)[3], ptr[10]);
      MLA(hi, lo, (*fx)[4], ptr[ 8]);
      MLA(hi, lo, (*fx)[5], ptr[ 6]);
      MLA(hi, lo, (*fx)[6], ptr[ 4]);
      MLA(hi, lo, (*fx)[7], ptr[ 2]);
      MLN(hi, lo);

      ptr = *Dptr + pe;
      MLA(hi, lo, (*fe)[0], ptr[ 0]);
      MLA(hi, lo, (*fe)[1], ptr[14]);
      MLA(hi, lo, (*fe)[2], ptr[12]);
      MLA(hi, lo, (*fe)[3], ptr[10]);
      MLA(hi, lo, (*fe)[4], ptr[ 8]);
      MLA(hi, lo, (*fe)[5], ptr[ 6]);
      MLA(hi, lo, (*fe)[6], ptr[ 4]);
      MLA(hi, lo, (*fe)[7], ptr[ 2]);

      *pcm1++ = SHIFT(MLZ(hi, lo));

      pcm2 = pcm1 + 14;

      for (sb = 1; sb < 16; ++sb) {
	++fe;
	++Dptr;

	/* D[32 - sb][i] == -D[sb][31 - i] */

	if (!(sb & 1)) {
	  ptr = *Dptr + po;
	  ML0(hi, lo, (*fo)[0], ptr[ 0]);
	  MLA(hi, lo, (*fo)[1], ptr[14]);
	  MLA(hi, lo, (*fo)[2], ptr[12]);
	  MLA(hi, lo, (*fo)[3], ptr[10]);
	  MLA(hi, lo, (*fo)[4], ptr[ 8]);
	  MLA(hi, lo, (*fo)[5], ptr[ 6]);
	  MLA(hi, lo, (*fo)[6], ptr[ 4]);
	  MLA(hi, lo, (*fo)[7], ptr[ 2]);
	  MLN(hi, lo);

	  ptr = *Dptr + pe;
	  MLA(hi, lo, (*fe)[7], ptr[ 2]);
	  MLA(hi, lo, (*fe)[6], ptr[ 4]);
	  MLA(hi, lo, (*fe)[5], ptr[ 6]);
	  MLA(hi, lo, (*fe)[4], ptr[ 8]);
	  MLA(hi, lo, (*fe)[3], ptr[10]);
	  MLA(hi, lo, (*fe)[2], ptr[12]);
	  MLA(hi, lo, (*fe)[1], ptr[14]);
	  MLA(hi, lo, (*fe)[0], ptr[ 0]);

	  *pcm1++ = SHIFT(MLZ(hi, lo));

	  ptr = *Dptr - po;
	  ML0(hi, lo, (*fo)[7], ptr[31 -  2]);
	  MLA(hi, lo, (*fo)[6], ptr[31 -  4]);
	  MLA(hi, lo, (*fo)[5], ptr[31 -  6]);
	  MLA(hi, lo, (*fo)[4], ptr[31 -  8]);
	  MLA(hi, lo, (*fo)[3], ptr[31 - 10]);
	  MLA(hi, lo, (*fo)[2], ptr[31 - 12]);
	  MLA(hi, lo, (*fo)[1], ptr[31 - 14]);
	  MLA(hi, lo, (*fo)[0], ptr[31 - 16]);

	  ptr = *Dptr - pe;
	  MLA(hi, lo, (*fe)[0], ptr[31 - 16]);
	  MLA(hi, lo, (*fe)[1], ptr[31 - 14]);
	  MLA(hi, lo, (*fe)[2], ptr[31 - 12]);
	  MLA(hi, lo, (*fe)[3], ptr[31 - 10]);
	  MLA(hi, lo, (*fe)[4], ptr[31 -  8]);
	  MLA(hi, lo, (*fe)[5], ptr[31 -  6]);
	  MLA(hi, lo, (*fe)[6], ptr[31 -  4]);
	  MLA(hi, lo, (*fe)[7], ptr[31 -  2]);

	  *pcm2-- = SHIFT(MLZ(hi, lo));
	}

	++fo;
      }

      ++Dptr;

      ptr = *Dptr + po;
      ML0(hi, lo, (*fo)[0], ptr[ 0]);
      MLA(hi, lo, (*fo)[1], ptr[14]);
      MLA(hi, lo, (*fo)[2], ptr[12]);
      MLA(hi, lo, (*fo)[3], ptr[10]);
      MLA(hi, lo, (*fo)[4], ptr[ 8]);
      MLA(hi, lo, (*fo)[5], ptr[ 6]);
      MLA(hi, lo, (*fo)[6], ptr[ 4]);
      MLA(hi, lo, (*fo)[7], ptr[ 2]);

      *pcm1 = SHIFT(-MLZ(hi, lo));
      pcm1 += 8;

      phase = (phase + 1) % 16;
    }
  }
}
# endif

/*
 * NAME:	synth->frame()
 * DESCRIPTION:	perform PCM synthesis of frame subband samples
 */
void mad_synth_frame(struct mad_synth *synth, struct mad_frame const *frame)
{
  unsigned int nch, ns;
  void (*synth_frame)(struct mad_synth *, struct mad_frame const *,
		      unsigned int, unsigned int, unsigned int);

  nch = MAD_NCHANNELS(&frame->header);
  ns  = MAD_NSBSAMPLES(&frame->header);

  synth->pcm.samplerate = frame->header.samplerate;
  synth->pcm.channels   = nch;
  synth->pcm.length     = 32 * ns;

  synth_frame = synth_full;

  if (frame->options & MAD_OPTION_HALFSAMPLERATE) {
    synth->pcm.samplerate /= 2;
    synth->pcm.length     /= 2;

    synth_frame = synth_half;
  }

  synth_frame(synth, frame, nch, 0, ns);

  synth->phase = (synth->phase + ns) % 16;
}

/*
 * NAME:	pcm_s16()
 * DESCRIPTION:	round, clip and interleave the n (a multiple of 4) samples of
 *		a and those of b
 */
static inline
void pcm_s16(signed short *out, mad_fixed_t const *a, mad_fixed_t const *b,
	     unsigned int step, unsigned int n)
{
  /* with this offset, the samples to clip are those over 2 * MAD_F_ONE */
  unsigned long const offset = MAD_F_ONE + (1L << (MAD_F_FRACBITS - 16));
  register unsigned long a0, a1, a2, a3, b0, b1, b2, b3;
# if defined(MPU_JZ4740)
  /* the lines of the cache that are going to be filled entirely */
  char *line = (char *) (((unsigned long) out + DCACHE_LINE_SIZE - 1) &
			 -DCACHE_LINE_SIZE);
  char *last = (char *) ((unsigned long) (out + 2 * n) & -DCACHE_LINE_SIZE);
# endif

  do {
# if defined(MPU_JZ4740)
    if (line < last) {
      __dcache_line_prepare(line);
      line += DCACHE_LINE_SIZE;
    }
# endif

    a0 = a[0 * step];  b0 = b[0 * step];
    a1 = a[1 * step];  b1 = b[1 * step];
    a0 += offset;      b0 += offset;
    a2 = a[2 * step];  b2 = b[2 * step];
    a3 = a[3 * step];  b3 = b[3 * step];
    a1 += offset;      b1 += offset;
    a2 += offset;      b2 += offset;
    a3 += offset;      b3 += offset;

    if ((a0 | b0 | a1 | b1 | a2 | b2 | a3 | b3) >= 2 * MAD_F_ONE) {
# define CLIP(x)  \
      if (x >= 2 * MAD_F_ONE)  \
	x = (signed long) (x - offset) < 0 ? 0 : 2 * MAD_F_ONE - 1

      CLIP(a0);  CLIP(b0);
      CLIP(a1);  CLIP(b1);
      CLIP(a2);  CLIP(b2);
      CLIP(a3);  CLIP(b3);

# undef CLIP
    }

# define QUANTIZE(x)	(((x) >> (MAD_F_FRACBITS + 1 - 16)) - 32768)
# if defined(MPU_JZ4740)
    /* GCC would extend the sign of the result before it stores it */
#  define STORE(i, x)	asm ("sh	%1, %0" : "=m" (out[i]) : "r" (QUANTIZE(x)))
# else
#  define STORE(i, x)	out[i] = QUANTIZE(x)
# endif

    STORE(0, a0);  STORE(1, b0);
    STORE(2, a1);  STORE(3, b1);
    STORE(4, a2);  STORE(5, b2);
    STORE(6, a3);  STORE(7, b3);

# undef STORE
# undef QUANTIZE

    a   += 4 * step;
    b   += 4 * step;
    out += 8;
  }
  while (n -= 4);
}

/*
 * NAME:	synth->frame_s16()
 * DESCRIPTION:	perform PCM synthesis of frame subband samples, into rounded,
 *		clipped and interleaved 16-bit samples
 */
void mad_synth_frame_s16(struct mad_synth *synth,
			 struct mad_frame const *frame, signed short *samples)
{
  unsigned int nch, ns, s, length;
  mad_fixed_t const *left  = synth->pcm.samples[0];
  mad_fixed_t const *right = synth->pcm.samples[1];

  nch = MAD_NCHANNELS(&frame->header);
  ns  = MAD_NSBSAMPLES(&frame->header);

  synth->pcm.samplerate = frame->header.samplerate;
  synth->pcm.channels   = nch;
  synth->pcm.length     = 32 * ns;

  length = 32 * 6;

  if (frame->options & MAD_OPTION_HALFSAMPLERATE) {
    synth->pcm.samplerate /= 2;
    synth->pcm.length     /= 2;

    length /= 2;
  }

  /* six slots at a time (ns is 12, 18 or 36), to stay in the cache */

  for (s = 0; s < ns; s += 6) {
    if (frame->options & MAD_OPTION_HALFSAMPLERATE)
      synth_half(synth, frame, nch, s, 6);
    else
      synth_full(synth, frame, nch, s, 6);

    synth->phase = (synth->phase + 6) % 16;

    if (nch == 2)
      pcm_s16(samples, left, right, 1, length);
    else
      pcm_s16(samples, left, left + 1, 2, length / 2);

    samples += nch * length;
  }
}
