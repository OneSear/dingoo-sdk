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

 function: PCM data vector blocking, windowing and dis/reassembly

 ********************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ogg.h"
#include "ivorbiscodec.h"
#include "codec_internal.h"

#include "window.h"
#include "block.h"
#include "registry.h"
#include "misc.h"

static int ilog(unsigned int v){
  int ret=0;
  if(v)--v;
  while(v){
    ret++;
    v>>=1;
  }
  return(ret);
}

/* pcm accumulator examples (not exhaustive):

 <-------------- lW ---------------->
                   <--------------- W ---------------->
:            .....|.....       _______________         |
:        .'''     |     '''_---      |       |\        |
:.....'''         |_____--- '''......|       | \_______|
:.................|__________________|_______|__|______|
                  |<------ Sl ------>|      > Sr <     |endW
                  |beginSl           |endSl  |  |endSr   
                  |beginW            |endlW  |beginSr


                      |< lW >|       
                   <--------------- W ---------------->
                  |   |  ..  ______________            |
                  |   | '  `/        |     ---_        |
                  |___.'___/`.       |         ---_____| 
                  |_______|__|_______|_________________|
                  |      >|Sl|<      |<------ Sr ----->|endW
                  |       |  |endSl  |beginSr          |endSr
                  |beginW |  |endlW                     
                  mult[0] |beginSl                     mult[n]

 <-------------- lW ----------------->
                          |<--W-->|                               
:            ..............  ___  |   |                    
:        .'''             |`/   \ |   |                       
:.....'''                 |/`....\|...|                    
:.........................|___|___|___|                  
                          |Sl |Sr |endW    
                          |   |   |endSr
                          |   |beginSr
                          |   |endSl
			  |beginSl
			  |beginW
*/

/* block abstraction setup *********************************************/

#ifndef WORD_ALIGN
#define WORD_ALIGN 8
#endif

int vorbis_block_init(vorbis_dsp_state *v, vorbis_block *vb){
  memset(vb,0,sizeof(*vb));
  vb->vd=v;
  vb->localalloc=0;
  vb->localstore=NULL;
  
  return(0);
}

void *_vorbis_block_alloc(vorbis_block *vb,long bytes){
  bytes=(bytes+(WORD_ALIGN-1)) & ~(WORD_ALIGN-1);
  if(bytes+vb->localtop>vb->localalloc){
    struct alloc_chain *link=NULL;
    void *store;
    /* can't just _ogg_realloc... there are outstanding pointers */
    if(vb->localstore){
      link=(struct alloc_chain *)_ogg_malloc(sizeof(*link));
      if(!link)return(NULL);
    }
    /* highly conservative */
    store=_ogg_malloc(bytes);
    if(!store){
      if(link)_ogg_free(link);
      return(NULL);
    }
    if(link){
      vb->totaluse+=vb->localtop;
      link->next=vb->reap;
      link->ptr=vb->localstore;
      vb->reap=link;
    }
    vb->localalloc=bytes;
    vb->localstore=store;
    vb->localtop=0;
  }
  {
    void *ret=(void *)(((char *)vb->localstore)+vb->localtop);
    vb->localtop+=bytes;
    return ret;
  }
}

/* reap the chain, pull the ripcord */
void _vorbis_block_ripcord(vorbis_block *vb){
  /* reap the chain */
  struct alloc_chain *reap=vb->reap;
  while(reap){
    struct alloc_chain *next=reap->next;
    _ogg_free(reap->ptr);
    memset(reap,0,sizeof(*reap));
    _ogg_free(reap);
    reap=next;
  }
  /* consolidate storage */
  if(vb->totaluse){
    void *store=_ogg_realloc(vb->localstore,vb->totaluse+vb->localalloc);
    if(store){
      vb->localstore=store;
      vb->localalloc+=vb->totaluse;
    }
    vb->totaluse=0;
  }

  /* pull the ripcord */
  vb->localtop=0;
  vb->reap=NULL;
}

int vorbis_block_clear(vorbis_block *vb){
  _vorbis_block_ripcord(vb);
  if(vb->localstore)_ogg_free(vb->localstore);

  memset(vb,0,sizeof(*vb));
  return(0);
}

static int _vds_init(vorbis_dsp_state *v,vorbis_info *vi,int only16){
  int i;
  codec_setup_info *ci=(codec_setup_info *)vi->codec_setup;
  private_state *b=NULL;

  memset(v,0,sizeof(*v));
  b=(private_state *)(v->backend_state=_ogg_calloc(1,sizeof(*b)));
  if(!b)return(-1);

  v->vi=vi;
  b->modebits=ilog(ci->modes);

  /* Vorbis I uses only window type 0 */
  for(i=0;i<2;i++){
    b->window[i]=_vorbis_window(0,ci->blocksizes[i]/2);
    if(!b->window[i]){
      if(i && ci->blocksizes[0]==ci->blocksizes[1])
	b->window[1]=b->window[0];
      else
	b->window[i]=b->made[i]=_vorbis_window_make(ci->blocksizes[i]/2);
      if(!b->window[i])return(-1);
    }
  }

  /* finish the codebooks */
  if(!ci->fullbooks){
    ci->fullbooks=(codebook *)_ogg_calloc(ci->books,sizeof(*ci->fullbooks));
    if(!ci->fullbooks)return(-1);
  }
  for(i=0;i<ci->books;i++)
    if(ci->book_param[i]){
      /* a damaged one stays empty: it ends the packets that use it.  Without
	 the memory, the next call goes on from this one */
      if(vorbis_book_init_decode(ci->fullbooks+i,ci->book_param[i])>0)
	return(-1);
      /* decode codebooks are now standalone after init */
      vorbis_staticbook_destroy(ci->book_param[i]);
      ci->book_param[i]=NULL;
    }

  if(only16){
    int quarter=ci->blocksizes[1]/4;
    b->work=(ogg_int32_t *)
      _ogg_calloc((3*vi->channels+max(vi->channels,2))*quarter,
		  sizeof(*b->work));
    if(!b->work)return(-1);
    b->halves=b->work+max(vi->channels,2)*quarter;
  }else{
    v->pcm_storage=ci->blocksizes[1];
    v->pcm=(ogg_int32_t **)_ogg_calloc(vi->channels,sizeof(*v->pcm));
    v->pcmret=(ogg_int32_t **)_ogg_malloc(vi->channels*sizeof(*v->pcmret));
    if(!v->pcm || !v->pcmret)return(-1);
    for(i=0;i<vi->channels;i++){
      v->pcm[i]=(ogg_int32_t *)_ogg_calloc(v->pcm_storage,sizeof(*v->pcm[i]));
      if(!v->pcm[i])return(-1);
    }
  }

  /* all 1 (large block) or 0 (small block) */
  /* explicitly set for the sake of clarity */
  v->lW=0; /* previous window size */
  v->W=0;  /* current window size */

  /* initialize all the mapping/backend lookups */
  b->mode=(vorbis_look_mapping **)_ogg_calloc(ci->modes,sizeof(*b->mode));
  if(!b->mode)return(-1);
  for(i=0;i<ci->modes;i++){
    int mapnum=ci->mode_param[i]->mapping;
    int maptype=ci->map_type[mapnum];
    b->mode[i]=_mapping_P[maptype]->look(v,ci->mode_param[i],
					 ci->map_param[mapnum]);
    if(!b->mode[i])return(-1);
  }
  return(0);
}

int vorbis_synthesis_restart(vorbis_dsp_state *v){
  vorbis_info *vi=v->vi;
  codec_setup_info *ci;

  if(!v->backend_state)return -1;
  if(!vi)return -1;
  ci=vi->codec_setup;
  if(!ci)return -1;

  v->centerW=ci->blocksizes[1]/2;
  v->pcm_current=v->centerW;
  
  v->pcm_returned=-1;
  v->granulepos=-1;
  v->sequence=-1;
  ((private_state *)(v->backend_state))->sample_count=-1;

  return(0);
}

int vorbis_synthesis_init(vorbis_dsp_state *v,vorbis_info *vi){
  if(_vds_init(v,vi,0)){
    vorbis_dsp_clear(v);
    return(1);
  }
  vorbis_synthesis_restart(v);

  return(0);
}

/* The same for a caller that decodes one block after the other and takes only
   16-bit samples, with _vorbis_synthesis_pcm_16().  v->pcm does not exist: of
   each block we keep the quarters on both sides of the center (the transform
   only mirrors them to the outer ones).  A channel has 3 quarters in
   b->halves: the left one of the last block, in the middle, and the right
   ones of the last two blocks on its sides, in turn.  A block is decoded in
   the middle and on the side that the overlap no longer needs. */
int _vorbis_synthesis_init_16(vorbis_dsp_state *v,vorbis_info *vi){
  if(_vds_init(v,vi,1)){
    vorbis_dsp_clear(v);
    return(1);
  }
  vorbis_synthesis_restart(v);

  return(0);
}

void vorbis_dsp_clear(vorbis_dsp_state *v){
  int i;
  if(v){
    vorbis_info *vi=v->vi;
    codec_setup_info *ci=(codec_setup_info *)(vi?vi->codec_setup:NULL);
    private_state *b=(private_state *)v->backend_state;

    if(v->pcm){
      for(i=0;i<vi->channels;i++)
	if(v->pcm[i])_ogg_free(v->pcm[i]);
      _ogg_free(v->pcm);
    }
    if(v->pcmret)_ogg_free(v->pcmret);

    /* free mode lookups; these are actually vorbis_look_mapping structs */
    if(ci){
      for(i=0;i<ci->modes;i++){
	int mapnum=ci->mode_param[i]->mapping;
	int maptype=ci->map_type[mapnum];
	if(b && b->mode)_mapping_P[maptype]->free_look(b->mode[i]);
      }
    }

    if(b){
      if(b->mode)_ogg_free(b->mode);    
      if(b->work)_ogg_free(b->work);
      if(b->made[0])_ogg_free(b->made[0]);
      if(b->made[1])_ogg_free(b->made[1]);
      _ogg_free(b);
    }
    
    memset(v,0,sizeof(*v));
  }
}

/* a damaged position may ask to drop more samples than there are */
static int _trimmed(vorbis_dsp_state *v,int extra){
  int samples=v->pcm_current-v->pcm_returned;
  return(extra<0 || extra>samples ? samples : extra);
}

/* Unlike in analysis, the window is only partially applied for each
   block.  The time domain envelope is not yet handled at the point of
   calling (as it relies on the previous block). */

int vorbis_synthesis_blockin(vorbis_dsp_state *v,vorbis_block *vb){
  vorbis_info *vi=v->vi;
  codec_setup_info *ci=(codec_setup_info *)vi->codec_setup;
  private_state *b=v->backend_state;
  int i,j;

  if(v->pcm_current>v->pcm_returned  && v->pcm_returned!=-1)return(OV_EINVAL);

  v->lW=v->W;
  v->W=vb->W;
  v->nW=-1;

  if((v->sequence==-1)||
     (v->sequence+1 != vb->sequence)){
    v->granulepos=-1; /* out of sequence; lose count */
    b->sample_count=-1;
  }

  v->sequence=vb->sequence;
  
  if(vb->pcm){  /* no pcm to process if vorbis_synthesis_trackonly 
                   was called on block */
    int n=ci->blocksizes[v->W]/2;
    int n0=ci->blocksizes[0]/2;
    int n1=ci->blocksizes[1]/2;
    
    int thisCenter;
    int prevCenter;
    
    if(v->centerW){
      thisCenter=n1;
      prevCenter=0;
    }else{
      thisCenter=0;
      prevCenter=n1;
    }
    
    if(b->halves){
      b->turn^=1;
      b->lW=vb->lW;
      b->rW=b->nW;
      b->nW=vb->nW;
      b->ready=0;
    }else

    /* v->pcm is now used like a two-stage double buffer.  We don't want
       to have to constantly shift *or* adjust memory usage.  Don't
       accept a new block until the old is shifted out */
    
    /* overlap/add PCM */
    
    for(j=0;j<vi->channels;j++){
      /* the overlap/add section */
      if(v->lW){
	if(v->W){
	  /* large/large */
	  ogg_int32_t *pcm=v->pcm[j]+prevCenter;
	  ogg_int32_t *p=vb->pcm[j];
	  for(i=0;i<n1;i++)
	    pcm[i]+=p[i];
	}else{
	  /* large/small */
	  ogg_int32_t *pcm=v->pcm[j]+prevCenter+n1/2-n0/2;
	  ogg_int32_t *p=vb->pcm[j];
	  for(i=0;i<n0;i++)
	    pcm[i]+=p[i];
	}
      }else{
	if(v->W){
	  /* small/large */
	  ogg_int32_t *pcm=v->pcm[j]+prevCenter;
	  ogg_int32_t *p=vb->pcm[j]+n1/2-n0/2;
	  for(i=0;i<n0;i++)
	    pcm[i]+=p[i];
	  for(;i<n1/2+n0/2;i++)
	    pcm[i]=p[i];
	}else{
	  /* small/small */
	  ogg_int32_t *pcm=v->pcm[j]+prevCenter;
	  ogg_int32_t *p=vb->pcm[j];
	  for(i=0;i<n0;i++)
	    pcm[i]+=p[i];
	}
      }
      
      /* the copy section */
      {
	ogg_int32_t *pcm=v->pcm[j]+thisCenter;
	ogg_int32_t *p=vb->pcm[j]+n;
	for(i=0;i<n;i++)
	  pcm[i]=p[i];
      }
    }
    
    if(v->centerW)
      v->centerW=0;
    else
      v->centerW=n1;
    
    /* deal with initial packet state; we do this using the explicit
       pcm_returned==-1 flag otherwise we're sensitive to first block
       being short or long */

    if(v->pcm_returned==-1){
      v->pcm_returned=thisCenter;
      v->pcm_current=thisCenter;
    }else{
      v->pcm_returned=prevCenter;
      v->pcm_current=prevCenter+
	ci->blocksizes[v->lW]/4+
	ci->blocksizes[v->W]/4;
    }

  }
    
  /* track the frame number... This is for convenience, but also
     making sure our last packet doesn't end with added padding.  If
     the last packet is partial, the number of samples we'll have to
     return will be past the vb->granulepos.
     
     This is not foolproof!  It will be confused if we begin
     decoding at the last page after a seek or hole.  In that case,
     we don't have a starting point to judge where the last frame
     is.  For this reason, vorbisfile will always try to make sure
     it reads the last two marked pages in proper sequence */
  
  if(b->sample_count==-1){
    b->sample_count=0;
  }else{
    b->sample_count+=ci->blocksizes[v->lW]/4+ci->blocksizes[v->W]/4;
  }
    
  if(v->granulepos==-1){
    if(vb->granulepos!=-1){ /* only set if we have a position to set to */
      
      v->granulepos=vb->granulepos;
      
      /* is this a short page? */
      if(b->sample_count>v->granulepos){
	/* corner case; if this is both the first and last audio page,
	   then spec says the end is cut, not beginning */
	if(vb->eofflag){
	  /* trim the end */
	  /* no preceeding granulepos; assume we started at zero (we'd
	     have to in a short single-page stream) */
	  /* granulepos could be -1 due to a seek, but that would result
	     in a long coun`t, not short count */
	  
	  v->pcm_current-=_trimmed(v,b->sample_count-v->granulepos);
	}else{
	  /* trim the beginning */
	  v->pcm_returned+=_trimmed(v,b->sample_count-v->granulepos);
	}
	
      }
      
    }
  }else{
    v->granulepos+=ci->blocksizes[v->lW]/4+ci->blocksizes[v->W]/4;
    if(vb->granulepos!=-1 && v->granulepos!=vb->granulepos){
      
      if(v->granulepos>vb->granulepos){
	long extra=v->granulepos-vb->granulepos;
	
	if(extra)
	  if(vb->eofflag){
	    /* partial last frame.  Strip the extra samples off */
	    v->pcm_current-=_trimmed(v,extra);
	  } /* else {Shouldn't happen *unless* the bitstream is out of
	       spec.  Either way, believe the bitstream } */
      } /* else {Shouldn't happen *unless* the bitstream is out of
	   spec.  Either way, believe the bitstream } */
      v->granulepos=vb->granulepos;
    }
  }
  
  /* Update, cleanup */
  
  if(vb->eofflag)v->eofflag=1;
  return(0);
}

/* pcm==NULL indicates we just want the pending samples, no more */
int vorbis_synthesis_pcmout(vorbis_dsp_state *v,ogg_int32_t ***pcm){
  vorbis_info *vi=v->vi;
  if(v->pcm_returned>-1 && v->pcm_returned<v->pcm_current){
    if(pcm){
      int i;
      for(i=0;i<vi->channels;i++)
	v->pcmret[i]=v->pcm[i]+v->pcm_returned;
      *pcm=v->pcmret;
    }
    return(v->pcm_current-v->pcm_returned);
  }
  return(0);
}

int vorbis_synthesis_read(vorbis_dsp_state *v,int bytes){
  if(bytes && v->pcm_returned+bytes>v->pcm_current)return(OV_EINVAL);
  v->pcm_returned+=bytes;
  return(0);
}

/* The part of an overlap where both blocks are heard, for one channel: n
   samples upwards from the first one, and n downwards from the last one.
   l and r start on the first samples, that the transform gives upwards for
   the new block, and downwards for the previous one.  The next cache lines of
   both are loaded in advance: b->halves has data on each side of them. */
static void _overlap_both(ogg_int16_t *out,int step,const ogg_int32_t *l,
			  const ogg_int32_t *r,LOOKUP_T *w,int n){
  ogg_int16_t *end=out+(2*n-1)*step;
  LOOKUP_T    *v=w+2*n;
  int          i;

  for(;n>0;n-=16){
#ifdef MIPS_LOOPS
    ogg_uint32_t loud=0;

    __asm__ __volatile__(".set push\n.set noreorder\n"
	  "1:\n"
#ifndef NO_PREF4
	  "pref  4,40(%[l])     ; pref  4,-36(%[r])\n"
#endif
	  "lw    $2,-4(%[v])     ; lw    $3,-4(%[r])     ; lw    $4,0(%[l])      ; addiu %[l],%[l],8\n"
	  "addu  $5,%[out],%[step]; mult  $3,$2           ; subu  $6,$0,$4        ; lw    $7,-8(%[r])\n"
	  "lw    $8,-4(%[l])     ; mfhi  $9              ; mult  $6,$2           ; lw    $2,0(%[w])\n"
	  "addiu %[w],%[w],8     ; addiu %[r],%[r],-8    ; mfhi  $6              ; mult  $4,$2\n"
	  "subu  $4,%[end],%[step]; lw    $10,-4(%[w])    ; addiu %[v],%[v],-8    ; mfhi  $11\n"
	  "mult  $3,$2           ; subu  $2,$0,$8        ; lw    $3,0(%[v])      ; addu  $9,$11,$9\n"
	  "mfhi  $11             ; mult  $8,$10          ; sra   $8,$9,8         ; sh    $8,0(%[out])\n"
	  "addu  %[out],$5,%[step]; mfhi  $8              ; mult  $2,$3           ; addu  $6,$11,$6\n"
	  "sra   $11,$6,8        ; addu  $6,$6,%[big]    ; mfhi  $2              ; mult  $7,$10\n"
	  "addu  $9,$9,%[big]    ; or    $9,%[loud],$9   ; or    $6,$9,$6        ; mfhi  $9\n"
	  "mult  $7,$3           ; sh    $11,0(%[end])   ; subu  %[end],$4,%[step]; addu  $2,$9,$2\n"
	  "mfhi  $9              ; sra   $11,$2,8        ; addu  $2,$2,%[big]    ; sh    $11,0($4)\n"
	  "addu  $9,$8,$9        ; sra   $8,$9,8         ; sh    $8,0($5)        ; addu  $9,$9,%[big]\n"
	  "or    $9,$6,$9        ; bne   %[l],%[last],1b ; or    %[loud],$9,$2\n"
	  ".set pop\n"
	  : [out]"+&r"(out), [end]"+&r"(end), [l]"+&r"(l), [r]"+&r"(r),
	    [w]"+&r"(w), [v]"+&r"(v), [loud]"+&r"(loud)
	  : [step]"r"(step*(int)sizeof(*out)), [last]"r"(l+16), [big]"r"(1<<23)
	  : "$2","$3","$4","$5","$6","$7","$8","$9","$10","$11",
	    "hi","lo","memory");

    if(loud<(1<<24))continue;
    /* some samples have to be clipped: once again */
    out-=16*step; end+=16*step;
    l-=16; r+=16;
    w-=16; v+=16;
#endif
    for(i=0;i<16;i++){
      ogg_int32_t a=*l++;
      ogg_int32_t b=*--r;

      --v;
      *out=CLIP_TO_15((MULT31(a,*w)+MULT31(b,*v))>>9);
      *end=CLIP_TO_15((MULT31(b,*w)+MULT31(-a,*v))>>9);
      w++;
      out+=step;
      end-=step;
    }
  }
}

/* all the samples between the centers of the last two blocks */
static void _overlap_16(vorbis_dsp_state *v,ogg_int16_t *out){
  codec_setup_info *ci=(codec_setup_info *)v->vi->codec_setup;
  private_state *b=(private_state *)v->backend_state;
  int ch=v->vi->channels;
  int n0=ci->blocksizes[v->lW]/4;
  int n1=ci->blocksizes[v->W]/4;
  int ln=ci->blocksizes[b->lW]/4;
  int rn=ci->blocksizes[b->rW]/4;
  int i,j;

  for(j=0;j<ch;j++){
    const ogg_int32_t *left=b->halves+(3*j+1)*(ci->blocksizes[1]/4);
    const ogg_int32_t *right=left+(b->turn?1:-1)*(ci->blocksizes[1]/4);
    ogg_int16_t *o=out+j;

    if(ln==rn && ln==min(n0,n1)){
      for(i=n0;i>ln;o+=ch)
	*o=CLIP_TO_15(right[--i]>>9);
      _overlap_both(o,ch,left+n1-ln,right+ln,b->window[b->lW],ln);
      o+=2*ln*ch;
      for(i=n1-ln;i>0;o+=ch)
	*o=CLIP_TO_15(-left[--i]>>9);
    }else{
      /* a damaged stream: the blocks have windows of different sizes */
      LOOKUP_T *lw=b->window[b->lW];
      LOOKUP_T *rw=b->window[b->rW];

      for(i=0;i<n0+n1;i++,o+=ch){
	int l=i-n0+n1;
	int k=i-n0+rn;
	ogg_int32_t x=0;

	if(k<2*rn){
	  x=right[i<n0?n0-1-i:i-n0];
	  if(k>=0)x=MULT31(x,rw[2*rn-1-k]);
	}
	k=l-n1+ln;
	if(k>=0){
	  ogg_int32_t y=(l<n1?left[l]:-left[2*n1-1-l]);
	  x+=(k<2*ln?MULT31(y,lw[k]):y);
	}
	*o=CLIP_TO_15(x>>9);
      }
    }
  }
}

/* The next samples, interleaved.  There are as many as
   vorbis_synthesis_pcmout() says */
void _vorbis_synthesis_pcm_16(vorbis_dsp_state *v,ogg_int16_t *out,
			      int samples){
  codec_setup_info *ci=(codec_setup_info *)v->vi->codec_setup;
  private_state *b=(private_state *)v->backend_state;
  int first=v->pcm_returned-v->centerW;

  if(first==0 && samples==(ci->blocksizes[v->lW]+ci->blocksizes[v->W])/4)
    _overlap_16(v,out);
  else{
    if(!b->ready)_overlap_16(v,(ogg_int16_t *)b->work);
    b->ready=1;
    memcpy(out,(ogg_int16_t *)b->work+first*v->vi->channels,
	   samples*v->vi->channels*sizeof(*out));
  }
}
