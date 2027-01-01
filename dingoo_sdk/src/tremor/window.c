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

 function: window functions

 ********************************************************************/

#include <stdlib.h>
#include <math.h>
#include "misc.h"
#include "window.h"
#include "window_lookup.h"

const void *_vorbis_window(int type, int left){

  switch(type){
  case 0:

    switch(left){
    case 32:
      return vwin64;
    case 64:
      return vwin128;
    case 128:
      return vwin256;
    case 256:
      return vwin512;
    case 512:
      return vwin1024;
    case 1024:
      return vwin2048;
    default:
      return(0);
    }
    break;
  default:
    return(0);
  }
}

/* the high half of a product, or up to 2 less */
static unsigned long long _mulh(unsigned long long a,unsigned long long b){
  ogg_uint32_t ah=(ogg_uint32_t)(a>>32),al=(ogg_uint32_t)a;
  ogg_uint32_t bh=(ogg_uint32_t)(b>>32),bl=(ogg_uint32_t)b;

  return((unsigned long long)ah*bh+(((unsigned long long)ah*bl)>>32)+
	 (((unsigned long long)al*bh)>>32));
}

/* The windows of the blocks of 4096 and 8192 samples, left being 2048 or 4096,
   are calculated: their tables would take 24 KB of every program, for streams
   that are rare.  These are the same numbers, to the last bit:
   sin(PI/2*sin((i+.5)*PI/2/left)^2).  The caller frees the result. */
ogg_int32_t *_vorbis_window_make(int left){
  /* {cos, sin} of PI/16384, PI/8192 and PI/4096 */
  static const unsigned long long angle[3][2]={
    {0x7fffffd885866e8bULL,0x0006487ed46bad5fULL},
    {0x7fffff621619d286ULL,0x000c90fda4f72753ULL},
    {0x7ffffd885868cfbbULL,0x001921fb2aecb360ULL}};
  /* (PI/2)^(2k+1)/(2k+1)!, for the sine */
  static const unsigned long long term[10]={
    0x6487ed5110b4611aULL,0x295779cc4b7ca57dULL,0x0519af19dd6ab875ULL,
    0x004cb4b3398af617ULL,0x0002a0f0690fdcf0ULL,0x00000f183a7ef444ULL,
    0x0000003d1e869a03ULL,0x00000000b7d6dcf9ULL,0x0000000001aaec33ULL,
    0x0000000000031481ULL};
  const unsigned long long *a=angle[left==2048];
  unsigned long long c=a[0],s=a[1],t,t2,r;
  ogg_int32_t *window=(ogg_int32_t *)_ogg_malloc(left*sizeof(*window));
  int i,k;

  if(!window)return(0);

  for(i=0;i<left;i++){
    t=_mulh(s<<1,s<<1);
    t2=_mulh(t,t);
    r=term[9];
    for(k=8;k>=0;k--)r=term[k]-_mulh(r,t2);
    r=(_mulh(r,t)+(1UL<<30))>>31;
    window[i]=r<0x7fffffff?(ogg_int32_t)r:0x7fffffff;

    /* the next angle */
    t=_mulh(c,a[2])-_mulh(s,a[3]);
    s=(_mulh(s,a[2])+_mulh(c,a[3]))<<1;
    c=t<<1;
  }
  return(window);
}

void _vorbis_apply_window(ogg_int32_t *d,const void *window_p[2],
			  long *blocksizes,
			  int lW,int W,int nW){
  
  LOOKUP_T *window[2]={window_p[0],window_p[1]};
  long n=blocksizes[W];
  long ln=blocksizes[lW];
  long rn=blocksizes[nW];

  long leftbegin=n/4-ln/4;
  long leftend=leftbegin+ln/2;

  long rightbegin=n/2+n/4-rn/4;
  long rightend=rightbegin+rn/2;
  
  int i,p;

  for(i=0;i<leftbegin;i++)
    d[i]=0;

  for(p=0;i<leftend;i++,p++)
    d[i]=MULT31(d[i],window[lW][p]);

  for(i=rightbegin,p=rn/2-1;i<rightend;i++,p--)
    d[i]=MULT31(d[i],window[nW][p]);

  for(;i<n;i++)
    d[i]=0;
}
