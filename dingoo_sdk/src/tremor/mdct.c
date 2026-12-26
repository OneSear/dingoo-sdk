/********************************************************************
 *                                                                  *
 * THIS FILE IS PART OF THE OggVorbis 'TREMOR' CODEC SOURCE CODE.   *
 *                                                                  *
 * USE, DISTRIBUTION AND REPRODUCTION OF THIS LIBRARY SOURCE IS     *
 * GOVERNED BY A BSD-STYLE SOURCE LICENSE INCLUDED WITH THIS SOURCE *
 * IN 'COPYING'. PLEASE READ THESE TERMS BEFORE DISTRIBUTING.       *
 *                                                                  *
 * THE OggVorbis 'TREMOR' SOURCE CODE IS (C) COPYRIGHT 1994-2002    *
 * BY THE Xiph.Org FOUNDATION http://www.xiph.org/                  *
 *                                                                  *
 ********************************************************************

 function: normalized modified discrete cosine transform
           power of two length transform only [64 <= n ]
 last mod: $Id: mdct.c,v 1.9 2002/10/16 09:17:39 xiphmont Exp $

 Original algorithm adapted long ago from _The use of multirate filter
 banks for coding of high quality digital audio_, by T. Sporer,
 K. Brandenburg and B. Edler, collection of the European Signal
 Processing Conference (EUSIPCO), Amsterdam, June 1992, Vol.1, pp
 211-214

 The below code implements an algorithm that no longer looks much like
 that presented in the paper, but the basic structure remains if you
 dig deep enough to see it.

 This module DOES NOT INCLUDE code to generate/apply the window
 function.  Everybody has their own weird favorite including me... I
 happen to like the properties of y=sin(.5PI*sin^2(x)), but others may
 vehemently disagree.

 ********************************************************************/

#include <string.h>
#include "ivorbiscodec.h"
#include "codebook.h"
#include "misc.h"
#include "mdct.h"
#include "mdct_lookup.h"


#ifndef MIPS_LOOPS
/* 8 point butterfly (in place) */
STIN void mdct_butterfly_8(DATA_TYPE *x){

  REG_TYPE r0   = x[4] + x[0];
  REG_TYPE r1   = x[4] - x[0];
  REG_TYPE r2   = x[5] + x[1];
  REG_TYPE r3   = x[5] - x[1];
  REG_TYPE r4   = x[6] + x[2];
  REG_TYPE r5   = x[6] - x[2];
  REG_TYPE r6   = x[7] + x[3];
  REG_TYPE r7   = x[7] - x[3];

	   x[0] = r5   + r3;
	   x[1] = r7   - r1;
	   x[2] = r5   - r3;
	   x[3] = r7   + r1;
           x[4] = r4   - r0;
	   x[5] = r6   - r2;
           x[6] = r4   + r0;
	   x[7] = r6   + r2;
	   MB();
}
#endif

/* 16 point butterfly (in place, 4 register) */
STIN void mdct_butterfly_16(DATA_TYPE *x){

#ifdef MIPS_LOOPS
  __asm__ __volatile__(".set push\n.set noreorder\n"
	"lw    $2,20(%[x])     ; lw    $3,56(%[x])     ; lw    $4,52(%[x])     ; lw    $5,48(%[x])\n"
	"lw    $6,36(%[x])     ; lw    $7,16(%[x])     ; addu  $8,$4,$2        ; subu  $2,$4,$2\n"
	"lw    $4,24(%[x])     ; subu  $9,$5,$7        ; subu  $10,$9,$2       ; mult  $10,%[c2]\n"
	"lw    $10,4(%[x])     ; lw    $11,32(%[x])    ; lw    $12,0(%[x])     ; mfhi  $13\n"
	"subu  $14,$10,$6      ; addu  $2,$9,$2        ; mult  $2,%[c2]        ; sll   $13,$13,1\n"
	"subu  $2,$12,$11      ; addu  $9,$2,$14       ; addu  $12,$11,$12     ; addu  $11,$3,$4\n"
	"addu  $7,$5,$7        ; addu  $5,$7,$12       ; subu  $12,$7,$12      ; lw    $7,8(%[x])\n"
	"subu  $4,$3,$4        ; lw    $3,44(%[x])     ; subu  $2,$14,$2       ; lw    $14,40(%[x])\n"
	"addu  $10,$6,$10      ; subu  $6,$8,$10       ; addu  $10,$8,$10      ; subu  $8,$14,$7\n"
	"addu  $7,$14,$7       ; addu  $14,$11,$7      ; subu  $7,$11,$7       ; subu  $11,$7,$6\n"
	"sw    $11,40(%[x])    ; subu  $11,$14,$5      ; sw    $11,48(%[x])    ; addu  $6,$7,$6\n"
	"lw    $7,12(%[x])     ; addu  $5,$14,$5       ; sw    $6,32(%[x])     ; lw    $6,28(%[x])\n"
	"addu  $14,$3,$7       ; subu  $3,$7,$3        ; subu  $7,$4,$3        ; addu  $3,$4,$3\n"
	"mfhi  $4              ; mult  $2,%[c2]        ; sw    $5,56(%[x])     ; lw    $5,60(%[x])\n"
	"sll   $4,$4,1         ; mfhi  $2              ; mult  $9,%[c2]        ; addu  $9,$5,$6\n"
	"addu  $11,$9,$14      ; subu  $6,$5,$6        ; addu  $5,$6,$8        ; subu  $14,$9,$14\n"
	"subu  $9,$14,$12      ; addu  $12,$14,$12     ; mfhi  $14             ; sw    $9,36(%[x])\n"
	"subu  $9,$11,$10      ; addu  $10,$11,$10     ; sw    $10,60(%[x])    ; sll   $2,$2,1\n"
	"addu  $10,$4,$2       ; subu  $2,$4,$2        ; subu  $4,$7,$2        ; addu  $2,$7,$2\n"
	"addu  $7,$5,$10       ; sw    $7,28(%[x])     ; sw    $2,0(%[x])      ; sw    $4,8(%[x])\n"
	"sll   $14,$14,1       ; addu  $4,$13,$14      ; addu  $2,$3,$4        ; sw    $2,24(%[x])\n"
	"sw    $9,52(%[x])     ; subu  $8,$6,$8        ; subu  $14,$13,$14     ; subu  $13,$8,$14\n"
	"addu  $14,$8,$14      ; sw    $14,12(%[x])    ; sw    $13,4(%[x])     ; subu  $4,$3,$4\n"
	"sw    $4,16(%[x])     ; subu  $10,$5,$10      ; sw    $10,20(%[x])    ; sw    $12,44(%[x])\n"
	".set pop\n"
	:
	: [x]"r"(x), [c2]"r"(cPI2_8)
	: "$2","$3","$4","$5","$6","$7","$8","$9","$10","$11","$12","$13","$14",
	  "hi","lo","memory");
#else
  REG_TYPE r0, r1;

	   r0 = x[ 0] - x[ 8]; x[ 8] += x[ 0];
	   r1 = x[ 1] - x[ 9]; x[ 9] += x[ 1];
	   x[ 0] = MULT31((r0 + r1) , cPI2_8);
	   x[ 1] = MULT31((r1 - r0) , cPI2_8);
	   MB();

	   r0 = x[10] - x[ 2]; x[10] += x[ 2];
	   r1 = x[ 3] - x[11]; x[11] += x[ 3];
	   x[ 2] = r1; x[ 3] = r0;
	   MB();

	   r0 = x[12] - x[ 4]; x[12] += x[ 4];
	   r1 = x[13] - x[ 5]; x[13] += x[ 5];
	   x[ 4] = MULT31((r0 - r1) , cPI2_8);
	   x[ 5] = MULT31((r0 + r1) , cPI2_8);
	   MB();

	   r0 = x[14] - x[ 6]; x[14] += x[ 6];
	   r1 = x[15] - x[ 7]; x[15] += x[ 7];
	   x[ 6] = r0; x[ 7] = r1;
	   MB();

	   mdct_butterfly_8(x);
	   mdct_butterfly_8(x+8);
#endif
}

/* first stage of the 32 point butterfly (in place, 4 register) */
STIN void mdct_butterfly_32(DATA_TYPE *x){

#ifdef MIPS_LOOPS
  __asm__ __volatile__(".set push\n.set noreorder\n"
	"lw    $2,44(%[x])     ; lw    $3,12(%[x])     ; lw    $4,120(%[x])    ; lw    $5,104(%[x])\n"
	"lw    $6,88(%[x])     ; lw    $7,40(%[x])     ; lw    $8,124(%[x])    ; lw    $9,0(%[x])\n"
	"lw    $10,76(%[x])    ; subu  $11,$5,$7       ; addu  $5,$7,$5        ; sw    $5,104(%[x])\n"
	"lw    $5,16(%[x])     ; lw    $7,116(%[x])    ; lw    $12,108(%[x])   ; lw    $13,48(%[x])\n"
	"lw    $14,96(%[x])    ; lw    $15,112(%[x])   ; addu  $24,$2,$12      ; subu  $2,$12,$2\n"
	"addu  $12,$11,$2      ; subu  $2,$11,$2       ; mult  $2,%[c2]        ; subu  $2,$15,$13\n"
	"addu  $15,$13,$15     ; sw    $15,112(%[x])   ; mfhi  $15             ; subu  $13,$3,$10\n"
	"addu  $10,$3,$10      ; lw    $3,72(%[x])     ; sll   $15,$15,1       ; sw    $15,40(%[x])\n"
	"lw    $15,8(%[x])     ; mult  $12,%[c2]       ; lw    $12,60(%[x])    ; lw    $11,64(%[x])\n"
	"sw    $24,108(%[x])   ; mfhi  $24             ; mult  $2,%[c1]        ; sw    $10,76(%[x])\n"
	"addu  $10,$12,$8      ; sll   $24,$24,1       ; sw    $24,44(%[x])    ; subu  $12,$8,$12\n"
	"addu  $8,$9,$11       ; sw    $8,64(%[x])     ; sw    $12,60(%[x])    ; mfhi  $12\n"
	"subu  $8,$15,$3       ; subu  $24,$13,$8      ; mult  $24,%[c2]       ; lw    $24,32(%[x])\n"
	"subu  $11,$9,$11      ; lw    $9,4(%[x])      ; addu  $3,$15,$3       ; sw    $3,72(%[x])\n"
	"mfhi  $3              ; mult  $11,%[c1]       ; addu  $15,$24,$14     ; sw    $15,96(%[x])\n"
	"sll   $3,$3,1         ; mfhi  $15             ; mult  $11,%[c3]       ; sw    $3,12(%[x])\n"
	"lw    $3,68(%[x])     ; lw    $11,28(%[x])    ; addu  $8,$13,$8       ; mfhi  $13\n"
	"mult  $8,%[c2]        ; addu  $8,$9,$3        ; sw    $8,68(%[x])     ; subu  $3,$9,$3\n"
	"mfhi  $9              ; mult  $3,%[c1]        ; lw    $8,80(%[x])     ; sw    $10,124(%[x])\n"
	"sll   $9,$9,1         ; sw    $9,8(%[x])      ; addu  $9,$5,$8        ; mfhi  $10\n"
	"subu  $8,$5,$8        ; sw    $9,80(%[x])     ; mult  $3,%[c3]        ; subu  $13,$10,$13\n"
	"sll   $13,$13,1       ; sw    $13,4(%[x])     ; mfhi  $13             ; lw    $10,36(%[x])\n"
	"lw    $3,100(%[x])    ; lw    $9,56(%[x])     ; lw    $5,24(%[x])     ; mult  $8,%[c1]\n"
	"subu  $24,$14,$24     ; subu  $14,$3,$10      ; addu  $3,$10,$3       ; mfhi  $10\n"
	"sw    $3,100(%[x])    ; mult  $14,%[c1]       ; addu  $3,$5,$6        ; subu  $5,$6,$5\n"
	"sw    $5,28(%[x])     ; mfhi  $5              ; mult  $24,%[c3]       ; subu  $6,$4,$9\n"
	"sw    $6,56(%[x])     ; lw    $6,52(%[x])     ; addu  $4,$9,$4        ; mfhi  $9\n"
	"mult  $14,%[c3]       ; addu  $14,$6,$7       ; sw    $14,116(%[x])   ; subu  $6,$7,$6\n"
	"mfhi  $7              ; mult  $6,%[c1]        ; sw    $4,120(%[x])    ; subu  $5,$9,$5\n"
	"sll   $5,$5,1         ; sw    $5,32(%[x])     ; mfhi  $5              ; mult  $6,%[c3]\n"
	"lw    $6,84(%[x])     ; lw    $9,20(%[x])     ; lw    $4,92(%[x])     ; mfhi  $14\n"
	"mult  $24,%[c1]       ; subu  $24,$9,$6       ; sw    $3,88(%[x])     ; subu  $3,$11,$4\n"
	"addu  $4,$11,$4       ; mfhi  $11             ; mult  $24,%[c1]       ; sw    $3,24(%[x])\n"
	"sw    $4,92(%[x])     ; addu  $11,$7,$11      ; mfhi  $7              ; mult  $24,%[c3]\n"
	"subu  $14,$12,$14     ; sll   $14,$14,1       ; sw    $14,48(%[x])    ; mfhi  $14\n"
	"sll   $11,$11,1       ; sw    $11,36(%[x])    ; mult  $2,%[c3]        ; subu  $10,$14,$10\n"
	"sll   $10,$10,1       ; sw    $10,20(%[x])    ; mfhi  $10             ; mult  $8,%[c3]\n"
	"addu  $13,$15,$13     ; sll   $13,$13,1       ; addu  $10,$5,$10      ; sll   $10,$10,1\n"
	"sw    $10,52(%[x])    ; mfhi  $10             ; sw    $13,0(%[x])     ; addu  $6,$9,$6\n"
	"sw    $6,84(%[x])     ; addu  $7,$10,$7       ; sll   $7,$7,1         ; sw    $7,16(%[x])\n"
	".set pop\n"
	:
	: [x]"r"(x), [c1]"r"(cPI1_8), [c2]"r"(cPI2_8), [c3]"r"(cPI3_8)
	: "$2","$3","$4","$5","$6","$7","$8","$9","$10","$11","$12","$13","$14","$15","$24",
	  "hi","lo","memory");
#else
  REG_TYPE r0, r1;

	   r0 = x[30] - x[14]; x[30] += x[14];           
	   r1 = x[31] - x[15]; x[31] += x[15];
	   x[14] = r0; x[15] = r1;
	   MB();

	   r0 = x[28] - x[12]; x[28] += x[12];           
	   r1 = x[29] - x[13]; x[29] += x[13];
	   XNPROD31( r0, r1, cPI1_8, cPI3_8, &x[12], &x[13] );
	   MB();

	   r0 = x[26] - x[10]; x[26] += x[10];
	   r1 = x[27] - x[11]; x[27] += x[11];
	   x[10] = MULT31((r0 - r1) , cPI2_8);
	   x[11] = MULT31((r0 + r1) , cPI2_8);
	   MB();

	   r0 = x[24] - x[ 8]; x[24] += x[ 8];
	   r1 = x[25] - x[ 9]; x[25] += x[ 9];
	   XNPROD31( r0, r1, cPI3_8, cPI1_8, &x[ 8], &x[ 9] );
	   MB();

	   r0 = x[22] - x[ 6]; x[22] += x[ 6];
	   r1 = x[ 7] - x[23]; x[23] += x[ 7];
	   x[ 6] = r1; x[ 7] = r0;
	   MB();

	   r0 = x[ 4] - x[20]; x[20] += x[ 4];
	   r1 = x[ 5] - x[21]; x[21] += x[ 5];
	   XPROD31 ( r0, r1, cPI3_8, cPI1_8, &x[ 4], &x[ 5] );
	   MB();

	   r0 = x[ 2] - x[18]; x[18] += x[ 2];
	   r1 = x[ 3] - x[19]; x[19] += x[ 3];
	   x[ 2] = MULT31((r1 + r0) , cPI2_8);
	   x[ 3] = MULT31((r1 - r0) , cPI2_8);
	   MB();

	   r0 = x[ 0] - x[16]; x[16] += x[ 0];
	   r1 = x[ 1] - x[17]; x[17] += x[ 1];
	   XPROD31 ( r0, r1, cPI1_8, cPI3_8, &x[ 0], &x[ 1] );
	   MB();
#endif
}

/* N/stage point generic N stage butterfly (in place, 2 register).  The
   four quarters of the turn go together, as they use the same sines */
STIN void mdct_butterfly_generic(DATA_TYPE *x,int points,int step){

  LOOKUP_T *T   = sincos_lookup0;
  int half      = points>>1;
  DATA_TYPE *x1 = x + points - 2;          /* downwards */
  DATA_TYPE *x2 = x + points - (half>>1);  /* upwards */
  DATA_TYPE *x3 = x2 - 2;                  /* downwards */
  DATA_TYPE *x4 = x + half;                /* upwards */
#ifdef MIPS_LOOPS
  DATA_TYPE *y1 = x1 - half;
  DATA_TYPE *y2 = x2 - half;
  DATA_TYPE *y3 = x3 - half;
  DATA_TYPE *y4 = x;

  __asm__ __volatile__(".set push\n.set noreorder\n"
	"1:\n"
	"addiu %[x1],%[x1],-8  ; addiu %[x2],%[x2],8   ; lw    $2,-8(%[x2])    ; addiu %[y3],%[y3],-8\n"
	"lw    $3,0(%[y4])     ; lw    $4,0(%[y2])     ; lw    $5,0(%[x3])     ; lw    $6,0(%[T])\n"
	"lw    $7,4(%[x3])     ; addu  $8,$2,$4        ; sw    $8,-8(%[x2])    ; lw    $8,0(%[x4])\n"
	"lw    $9,12(%[y3])    ; lw    $10,4(%[T])     ; addu  %[T],%[T],%[step]; subu  $11,$8,$3\n"
	"addu  $12,$7,$9       ; addu  $3,$8,$3        ; sw    $3,0(%[x4])     ; subu  $7,$9,$7\n"
	"mult  $7,$10          ; subu  $4,$2,$4        ; sw    $12,4(%[x3])    ; lw    $12,8(%[y3])\n"
	"mfhi  $2              ; mult  $7,$6           ; addiu %[y1],%[y1],-8  ; addu  $7,$5,$12\n"
	"sw    $7,0(%[x3])     ; mfhi  $7              ; subu  $5,$12,$5       ; mult  $5,$10\n"
	"lw    $12,8(%[x1])    ; lw    $9,8(%[y1])     ; lw    $3,0(%[T])      ; mfhi  $8\n"
	"mult  $5,$6           ; addu  $5,$12,$9       ; subu  $9,$12,$9       ; subu  $8,$7,$8\n"
	"mfhi  $7              ; mult  $9,$10          ; sw    $5,8(%[x1])     ; lw    $5,12(%[y1])\n"
	"addu  $2,$7,$2        ; mfhi  $7              ; mult  $9,$6           ; lw    $9,12(%[x1])\n"
	"sll   $2,$2,1         ; sw    $2,8(%[y3])     ; mfhi  $2              ; subu  $12,$5,$9\n"
	"mult  $12,$10         ; addu  $5,$9,$5        ; sw    $5,12(%[x1])    ; lw    $5,4(%[y2])\n"
	"mfhi  $9              ; mult  $12,$6          ; addiu %[x4],%[x4],8   ; lw    $6,-4(%[x2])\n"
	"subu  $9,$2,$9        ; mfhi  $2              ; mult  $4,$3           ; subu  $12,$6,$5\n"
	"addu  $5,$6,$5        ; sw    $5,-4(%[x2])    ; mfhi  $5              ; mult  $11,$3\n"
	"addu  $7,$2,$7        ; sll   $7,$7,1         ; sw    $7,8(%[y1])     ; mfhi  $7\n"
	"mult  $12,$3          ; lw    $2,4(%[T])      ; lw    $6,4(%[y4])     ; sll   $8,$8,1\n"
	"mfhi  $10             ; mult  $11,$2          ; sw    $8,12(%[y3])    ; lw    $8,-4(%[x4])\n"
	"addiu %[x3],%[x3],-8  ; mfhi  $11             ; mult  $12,$2          ; subu  $12,$6,$8\n"
	"addu  $6,$8,$6        ; sw    $6,-4(%[x4])    ; mfhi  $6              ; mult  $12,$3\n"
	"addiu %[y4],%[y4],8   ; sll   $9,$9,1         ; sw    $9,12(%[y1])    ; mfhi  $9\n"
	"mult  $4,$2           ; subu  $6,$5,$6        ; sll   $6,$6,1         ; sw    $6,0(%[y2])\n"
	"mfhi  $6              ; mult  $12,$2          ; subu  $11,$9,$11      ; sll   $11,$11,1\n"
	"addu  $6,$10,$6       ; sll   $6,$6,1         ; mfhi  $10             ; sw    $11,-8(%[y4])\n"
	"sw    $6,4(%[y2])     ; addiu %[y2],%[y2],8   ; addu  $10,$7,$10      ; sll   $10,$10,1\n"
	"bne   %[T],%[last],1b ; sw    $10,-4(%[y4])\n"
	".set pop\n"
	: [x1]"+&r"(x1), [y1]"+&r"(y1), [x2]"+&r"(x2), [y2]"+&r"(y2),
	  [x3]"+&r"(x3), [y3]"+&r"(y3), [x4]"+&r"(x4), [y4]"+&r"(y4),
	  [T]"+&r"(T)
	: [step]"r"(step*sizeof(*T)), [last]"r"(sincos_lookup0+1024)
	: "$2","$3","$4","$5","$6","$7","$8","$9","$10","$11","$12",
	  "hi","lo","memory");
#else
  REG_TYPE   r0;
  REG_TYPE   r1;

  do{
    r0 = x1[0] - x1[-half]; x1[0] += x1[-half];
    r1 = x1[1-half] - x1[1]; x1[1] += x1[1-half];
    XPROD31( r1, r0, T[0], T[1], &x1[-half], &x1[1-half] );

    r0 = x3[-half] - x3[0]; x3[0] += x3[-half];
    r1 = x3[1-half] - x3[1]; x3[1] += x3[1-half];
    XPROD31( r0, r1, T[0], T[1], &x3[-half], &x3[1-half] ); T+=step;

    r0 = x2[0] - x2[-half]; x2[0] += x2[-half];
    r1 = x2[1] - x2[1-half]; x2[1] += x2[1-half];
    XNPROD31( r0, r1, T[0], T[1], &x2[-half], &x2[1-half] );

    r0 = x4[0] - x4[-half]; x4[0] += x4[-half];
    r1 = x4[1-half] - x4[1]; x4[1] += x4[1-half];
    XNPROD31( r1, r0, T[0], T[1], &x4[-half], &x4[1-half] );

    x1-=2; x2+=2; x3-=2; x4+=2;
  }while(T<sincos_lookup0+1024);
#endif
}

STIN void mdct_butterflies(DATA_TYPE *x,int points,int shift){

  int stages=8-shift;
  int i,j;
  
  for(i=0;--stages>0;i++){
    for(j=0;j<(1<<i);j++)
      mdct_butterfly_generic(x+(points>>i)*j,points>>i,4<<(i+shift));
  }

  for(j=0;j<points;j+=32)
    mdct_butterfly_32(x+j);
  for(j=0;j<points;j+=16)
    mdct_butterfly_16(x+j);

}

#define REV2(x) (x),     (x)+128,    (x)+64,    (x)+192
#define REV4(x) REV2(x), REV2(x+32), REV2(x+16), REV2(x+48)
#define REV6(x) REV4(x), REV4(x+8),  REV4(x+4),  REV4(x+12)
static const unsigned char bitrev[256]={REV6(0), REV6(2), REV6(1), REV6(3)};

STIN int bitrev12(int x){
  return (bitrev[x>>8]>>4)|(bitrev[x&0xff]<<4);
}

/* the odd and the even values of in[0..n2) give the two halves of
   out[0..n2).  in[last] and the values after it are zeros */
STIN void mdct_rotate_in(DATA_TYPE *in,int last,DATA_TYPE *out,int n2,int step){

  DATA_TYPE *iX  = in+n2;
  DATA_TYPE *oX1 = out+(n2>>1);
  DATA_TYPE *oX2 = oX1;
  LOOKUP_T  *T0  = sincos_lookup0;
  LOOKUP_T  *T1  = T0+1;
  LOOKUP_T  *end = T0+1024;

  while(iX-8>=in+last && T0+2*step!=end){
    iX-=8;
    oX1-=4;
    oX1[0]=oX1[1]=oX1[2]=oX1[3]=0;
    oX2[0]=oX2[1]=oX2[2]=oX2[3]=0;
    oX2+=4;
    T0+=2*step;
    T1+=2*step;
  }

  do{
#ifdef MIPS_LOOPS
  __asm__ __volatile__(".set push\n.set noreorder\n"
	"1:\n"
	"lw    $2,0(%[T1])     ; lw    $3,-12(%[iX])   ; lw    $4,-4(%[iX])    ; addu  $5,%[T1],%[step]\n"
	"addiu %[oX2],%[oX2],16; mult  $3,$2           ; lw    $6,0($5)        ; addu  %[T1],$5,%[step]\n"
	"lw    $5,0(%[T0])     ; mfhi  $7              ; mult  $4,$2           ; addiu %[oX1],%[oX1],-16\n"
	"lw    $2,-16(%[iX])   ; lw    $8,-20(%[iX])   ; mfhi  $9              ; mult  $4,$5\n"
	"lw    $4,-28(%[iX])   ; addu  $10,%[T0],%[step]; addu  %[T0],$10,%[step]; mfhi  $11\n"
	"mult  $8,$6           ; lw    $12,0(%[T0])    ; lw    $10,0($10)      ; subu  $7,$11,$7\n"
	"mfhi  $11             ; mult  $3,$5           ; sll   $7,$7,1         ; sw    $7,12(%[oX1])\n"
	"lw    $7,-32(%[iX])   ; mfhi  $5              ; mult  $4,$10          ; addiu %[iX],%[iX],-32\n"
	"lw    $3,8(%[iX])     ; addu  $9,$5,$9        ; mfhi  $5              ; mult  $8,$10\n"
	"sll   $9,$9,1         ; sw    $9,8(%[oX1])    ; addu  $11,$5,$11      ; mfhi  $5\n"
	"mult  $3,$12          ; sll   $11,$11,1       ; sw    $11,0(%[oX1])   ; lw    $11,0(%[T1])\n"
	"mfhi  $9              ; mult  $7,$12          ; lw    $12,24(%[iX])   ; mfhi  $8\n"
	"mult  $3,$11          ; mfhi  $3              ; mult  $7,$11          ; addu  $3,$8,$3\n"
	"mfhi  $8              ; mult  $4,$6           ; sll   $3,$3,1         ; sw    $3,-4(%[oX2])\n"
	"subu  $8,$9,$8        ; mfhi  $9              ; mult  $12,$6          ; sll   $8,$8,1\n"
	"sw    $8,-8(%[oX2])   ; subu  $9,$5,$9        ; mfhi  $5              ; mult  $2,$10\n"
	"sll   $9,$9,1         ; sw    $9,4(%[oX1])    ; mfhi  $9              ; mult  $2,$6\n"
	"addu  $5,$9,$5        ; mfhi  $9              ; mult  $12,$10         ; sll   $5,$5,1\n"
	"sw    $5,-12(%[oX2])  ; mfhi  $5              ; subu  $9,$5,$9        ; sll   $9,$9,1\n"
	"bne   %[T0],%[end],1b ; sw    $9,-16(%[oX2])\n"
	".set pop\n"
	: [iX]"+&r"(iX), [oX1]"+&r"(oX1), [oX2]"+&r"(oX2), [T0]"+&r"(T0),
	  [T1]"+&r"(T1)
	: [step]"r"(step*(int)sizeof(*T0)), [end]"r"(end)
	: "$2","$3","$4","$5","$6","$7","$8","$9","$10","$11","$12",
	  "hi","lo","memory");
#else
    do{
      iX-=4;
      oX1-=2;
      XPROD31 ( iX[1], iX[3], *T0, *T1, &oX1[0], &oX1[1] ); T0+=step; T1+=step;
      XNPROD31( iX[2], iX[0], *T0, *T1, &oX2[0], &oX2[1] );
      oX2+=2;
    }while(T0!=end);
#endif
    /* then the sines downwards, the two of a pair swapped */
    step=-step;
    T0++;
    T1--;
    end=sincos_lookup0+1;
  }while(step<0);
}

/* bit reversal and last rotation, for n up to 2048.  A turn gives two values
   of left and two of right, from both ends */
STIN void mdct_rotate_out(DATA_TYPE *x,int n,int step,int shift,
			  DATA_TYPE *left,DATA_TYPE *right){

  DATA_TYPE   *top  = x+(n>>1)-2;
  DATA_TYPE   *l    = left+(n>>2);
  DATA_TYPE   *r    = right+(n>>2);
  const unsigned char *bit = bitrev;
  const unsigned char *end = bit;
  LOOKUP_T    *T0   = sincos_lookup0+(step>>1)+1;
  LOOKUP_T    *T1   = sincos_lookup0+(step>>1);
  int          tstep= step>>2;
  LOOKUP_T    *U    = (tstep>=4)?(sincos_lookup0+(tstep>>1)):sincos_lookup1;
  LOOKUP_T    *V    = U+1024;

  do{
    end+=n>>4;
#ifdef MIPS_LOOPS
  __asm__ __volatile__(".set push\n.set noreorder\n"
	"1:\n"
	"lw    $2,0(%[T0])     ; lbu   $3,0(%[tp])     ; lw    $4,0(%[T1])     ; addiu %[tp],%[tp],1\n"
	"addiu %[right],%[right],4; sll   $3,$3,4         ; srlv  $3,$3,%[sh]     ; addu  $5,%[x],$3\n"
	"lw    $6,0($5)        ; subu  $3,%[xt],$3     ; lw    $7,0($3)        ; lw    $3,4($3)\n"
	"lw    $5,4($5)        ; addiu %[r],%[r],-4    ; addu  $8,$7,$6        ; mult  $8,$2\n"
	"subu  $9,$5,$3        ; subu  $6,$7,$6        ; sra   $6,$6,1         ; mfhi  $7\n"
	"mult  $9,$4           ; addu  $5,$3,$5        ; sra   $5,$5,1         ; lw    $3,0(%[U])\n"
	"mfhi  $10             ; mult  $8,$4           ; addu  %[T1],%[T1],%[step]; addiu %[left],%[left],4\n"
	"addu  $10,$7,$10      ; mfhi  $7              ; mult  $9,$2           ; subu  $2,$5,$10\n"
	"addu  $10,$5,$10      ; lw    $5,4(%[U])      ; mfhi  $9              ; mult  $10,$3\n"
	"addu  %[U],%[U],%[tstep]; addiu %[l],%[l],-4    ; subu  $7,$9,$7        ; mfhi  $9\n"
	"mult  $10,$5          ; addu  $10,$6,$7       ; subu  $10,$0,$10      ; subu  $7,$6,$7\n"
	"mfhi  $6              ; mult  $10,$3          ; subu  %[V],%[V],%[tstep]; lw    $3,4(%[V])\n"
	"lw    $4,0(%[V])      ; mfhi  $8              ; mult  $10,$5          ; addu  %[T0],%[T0],%[step]\n"
	"subu  $6,$8,$6        ; mfhi  $8              ; mult  $2,$3           ; sll   $6,$6,1\n"
	"sw    $6,-4(%[right]) ; addu  $8,$9,$8        ; mfhi  $9              ; mult  $7,$3\n"
	"sll   $8,$8,1         ; sw    $8,0(%[l])      ; mfhi  $8              ; mult  $2,$4\n"
	"mfhi  $2              ; mult  $7,$4           ; addu  $8,$2,$8        ; mfhi  $2\n"
	"sll   $8,$8,1         ; sw    $8,-4(%[left])  ; subu  $9,$2,$9        ; sll   $9,$9,1\n"
	"bne   %[tp],%[last],1b; sw    $9,0(%[r])\n"
	".set pop\n"
	: [tp]"+&r"(bit), [T0]"+&r"(T0), [T1]"+&r"(T1), [U]"+&r"(U),
	  [V]"+&r"(V), [l]"+&r"(l), [left]"+&r"(left), [r]"+&r"(r),
	  [right]"+&r"(right)
	: [x]"r"(x), [xt]"r"(top), [sh]"r"(shift-2),
	  [step]"r"(step*(int)sizeof(*T0)), [tstep]"r"(tstep*sizeof(*U)),
	  [last]"r"(end)
	: "$2","$3","$4","$5","$6","$7","$8","$9","$10",
	  "hi","lo","memory");
#else
    do{
      int        rev = (*bit++<<2)>>(shift-2);
      DATA_TYPE *x0  = top-rev;
      DATA_TYPE *x1  = x+rev;
      DATA_TYPE  r2,r3;

      REG_TYPE   r0  = x0[0]  + x1[0];
      REG_TYPE   r1  = x1[1]  - x0[1];

      XPROD32( r0, r1, *T0, *T1, &r2, &r3 ); T0+=step; T1+=step;

      r0 = (x0[1] + x1[1])>>1;
      r1 = (x0[0] - x1[0])>>1;

      XPROD31( r0+r2, -(r1+r3), U[0], U[1], --l, right ); U+=tstep; right++;
      V-=tstep; XPROD31( r0-r2, r1-r3, V[0], V[1], left, --r ); left++;
    }while(bit!=end);
#endif
    /* then the sines downwards, the two of a pair swapped */
    step=-step;
    T0+=step-1;
    T1+=step+1;
  }while(step<0);
}

STIN void mdct_bitreverse(DATA_TYPE *x,DATA_TYPE *w,int n,int step,int shift){

  int          bit   = 0;
  DATA_TYPE   *w0    = w;
  DATA_TYPE   *w1    = w+(n>>1);
  LOOKUP_T    *T = (step>=4)?(sincos_lookup0+(step>>1)):sincos_lookup1;
  LOOKUP_T    *Ttop  = T+1024;
  DATA_TYPE    r2;

  do{
    DATA_TYPE r3     = bitrev12(bit++);
    DATA_TYPE *x0    = x + ((r3 ^ 0xfff)>>shift) -1;
    DATA_TYPE *x1    = x + (r3>>shift);

    REG_TYPE  r0     = x0[0]  + x1[0];
    REG_TYPE  r1     = x1[1]  - x0[1];

	      XPROD32( r0, r1, T[1], T[0], &r2, &r3 ); T+=step;

	      w1    -= 4;

	      r0     = (x0[1] + x1[1])>>1;
              r1     = (x0[0] - x1[0])>>1;
	      w0[0]  = r0     + r2;
	      w0[1]  = r1     + r3;
	      w1[2]  = r0     - r2;
	      w1[3]  = r3     - r1;

	      r3     = bitrev12(bit++);
              x0     = x + ((r3 ^ 0xfff)>>shift) -1;
              x1     = x + (r3>>shift);

              r0     = x0[0]  + x1[0];
              r1     = x1[1]  - x0[1];

	      XPROD32( r0, r1, T[1], T[0], &r2, &r3 ); T+=step;

              r0     = (x0[1] + x1[1])>>1;
              r1     = (x0[0] - x1[0])>>1;
	      w0[2]  = r0     + r2;
	      w0[3]  = r1     + r3;
	      w1[0]  = r0     - r2;
	      w1[1]  = r3     - r1;

	      w0    += 4;
  }while(T<Ttop);
  do{
    DATA_TYPE r3     = bitrev12(bit++);
    DATA_TYPE *x0    = x + ((r3 ^ 0xfff)>>shift) -1;
    DATA_TYPE *x1    = x + (r3>>shift);

    REG_TYPE  r0     = x0[0]  + x1[0];
    REG_TYPE  r1     = x1[1]  - x0[1];

	      T-=step; XPROD32( r0, r1, T[0], T[1], &r2, &r3 );

	      w1    -= 4;

	      r0     = (x0[1] + x1[1])>>1;
              r1     = (x0[0] - x1[0])>>1;
	      w0[0]  = r0     + r2;
	      w0[1]  = r1     + r3;
	      w1[2]  = r0     - r2;
	      w1[3]  = r3     - r1;

	      r3     = bitrev12(bit++);
              x0     = x + ((r3 ^ 0xfff)>>shift) -1;
              x1     = x + (r3>>shift);

              r0     = x0[0]  + x1[0];
              r1     = x1[1]  - x0[1];

	      T-=step; XPROD32( r0, r1, T[0], T[1], &r2, &r3 );

              r0     = (x0[1] + x1[1])>>1;
              r1     = (x0[0] - x1[0])>>1;
	      w0[2]  = r0     + r2;
	      w0[3]  = r1     + r3;
	      w1[0]  = r0     - r2;
	      w1[1]  = r3     - r1;

	      w0    += 4;
  }while(w0<w1);
}

/* last rotation for n = 4096 and 8192, that need more sines than the tables
   have */
STIN void mdct_rotate_long(DATA_TYPE *iX,DATA_TYPE *out,int n4,int step){

    DATA_TYPE *oX1=out+n4;
    DATA_TYPE *oX2=out+n4;
    LOOKUP_T *T;
    LOOKUP_T *V;

    switch(step) {
      case 1: {
        /* linear interpolation between table values: offset=0.5, step=1 */
	REG_TYPE  t0,t1,v0,v1;
        T         = sincos_lookup0;
        V         = sincos_lookup1;
	t0        = (*T++)>>1;
	t1        = (*T++)>>1;
        do{
          oX1-=4;

	  t0 += (v0 = (*V++)>>1);
	  t1 += (v1 = (*V++)>>1);
	  XPROD31( iX[0], -iX[1], t0, t1, &oX1[3], &oX2[0] );
	  v0 += (t0 = (*T++)>>1);
	  v1 += (t1 = (*T++)>>1);
	  XPROD31( iX[2], -iX[3], v0, v1, &oX1[2], &oX2[1] );
	  t0 += (v0 = (*V++)>>1);
	  t1 += (v1 = (*V++)>>1);
	  XPROD31( iX[4], -iX[5], t0, t1, &oX1[1], &oX2[2] );
	  v0 += (t0 = (*T++)>>1);
	  v1 += (t1 = (*T++)>>1);
	  XPROD31( iX[6], -iX[7], v0, v1, &oX1[0], &oX2[3] );

	  oX2+=4;
	  iX+=8;
	}while(oX1>out);
	break;
      }

      case 0: {
        /* linear interpolation between table values: offset=0.25, step=0.5 */
	REG_TYPE  t0,t1,v0,v1,q0,q1;
        T         = sincos_lookup0;
        V         = sincos_lookup1;
	t0        = *T++;
	t1        = *T++;
        do{
          oX1-=4;

	  v0  = *V++;
	  v1  = *V++;
	  t0 +=  (q0 = (v0-t0)>>2);
	  t1 +=  (q1 = (v1-t1)>>2);
	  XPROD31( iX[0], -iX[1], t0, t1, &oX1[3], &oX2[0] );
	  t0  = v0-q0;
	  t1  = v1-q1;
	  XPROD31( iX[2], -iX[3], t0, t1, &oX1[2], &oX2[1] );

	  t0  = *T++;
	  t1  = *T++;
	  v0 += (q0 = (t0-v0)>>2);
	  v1 += (q1 = (t1-v1)>>2);
	  XPROD31( iX[4], -iX[5], v0, v1, &oX1[1], &oX2[2] );
	  v0  = t0-q0;
	  v1  = t1-q1;
	  XPROD31( iX[6], -iX[7], v0, v1, &oX1[0], &oX2[3] );

	  oX2+=4;
	  iX+=8;
	}while(oX1>out);
	break;
      }
    }
}

/* Half of the output says it all: left[i] is out[i], and the opposite of
   out[n/2-1-i]; right[i] is out[n*3/4+i], and out[n*3/4-1-i] (i in [0..n/4)).
   in[] is lost, and work holds n/2 values.  left and right can lie in in[],
   but not in work[] */
void mdct_backward_half(int n, DATA_TYPE *in, int end, DATA_TYPE *work,
			DATA_TYPE *left, DATA_TYPE *right){
  int n2=n>>1;
  int n4=n>>2;
  int shift;
  int step;

  for (shift=6;!(n&(1<<shift));shift++);
  shift=13-shift;
  step=2<<shift;

  mdct_rotate_in(in,end,work,n2,step);
  mdct_butterflies(work,n2,shift);

  if(step>=8)
    mdct_rotate_out(work,n,step,shift,left,right);
  else{
    mdct_bitreverse(work,in,n,step,shift);
    mdct_rotate_long(in,work,n4,step>>2);
    memcpy(left,work,n4*sizeof(*left));
    memcpy(right,work+n4,n4*sizeof(*right));
  }
}

void mdct_backward(int n, DATA_TYPE *in, DATA_TYPE *out){
  int n2=n>>1;
  int n4=n>>2;
  int i;

  mdct_backward_half(n,in,n2,out+n2,out,out+n4);

  for(i=0;i<n4;i++)
    out[n2+n4-1-i]=out[n2+n4+i]=out[n4+i];
  for(i=0;i<n4;i++)
    out[n2-1-i]=-out[i];
}
