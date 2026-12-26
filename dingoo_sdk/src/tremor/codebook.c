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

 function: basic codebook pack/unpack/code/decode operations

 ********************************************************************/

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ogg.h"
#include "ivorbiscodec.h"
#include "codebook.h"
#include "misc.h"

/* unpacks a codebook from the packet buffer into the codebook struct,
   readies the codebook auxiliary structures for decode *************/
int vorbis_staticbook_unpack(oggpack_buffer *opb,static_codebook *s){
  long i,j;
  memset(s,0,sizeof(*s));

  /* make sure alignment is correct */
  if(oggpack_read(opb,24)!=0x564342)goto _eofout;

  /* first the basic parameters */
  s->dim=oggpack_read(opb,16);
  s->entries=oggpack_read(opb,24);
  if(s->entries==-1)goto _eofout;
  if(s->dim<1 || _ilog(s->dim)+_ilog(s->entries)>24)goto _errout;

  /* codeword ordering.... length ordered or unordered? */
  switch((int)oggpack_read(opb,1)){
  case 0:
    /* unordered */
    i=oggpack_read(opb,1);
    if(s->entries*(i?1:5)>oggpack_left(opb))goto _eofout;
    s->lengthlist=(long *)_ogg_malloc(sizeof(*s->lengthlist)*s->entries);
    if(!s->lengthlist)goto _errout;

    /* allocated but unused entries? */
    if(i){
      /* yes, unused entries */

      for(i=0;i<s->entries;i++){
	if(oggpack_read(opb,1)){
	  long num=oggpack_read(opb,5);
	  if(num==-1)goto _eofout;
	  s->lengthlist[i]=num+1;
	}else
	  s->lengthlist[i]=0;
      }
    }else{
      /* all entries used; no tagging */
      for(i=0;i<s->entries;i++){
	long num=oggpack_read(opb,5);
	if(num==-1)goto _eofout;
	s->lengthlist[i]=num+1;
      }
    }
    
    break;
  case 1:
    /* ordered */
    {
      long length=oggpack_read(opb,5)+1;
      s->lengthlist=(long *)_ogg_malloc(sizeof(*s->lengthlist)*s->entries);
      if(!s->lengthlist)goto _errout;

      for(i=0;i<s->entries;){
	long num=oggpack_read(opb,_ilog(s->entries-i));
	if(num==-1)goto _eofout;
	/* there are 1<<length words of this length at most */
	if(length>32 || num>s->entries-i ||
	   (num>0 && length<32 && ((num-1)>>length)))goto _errout;
	for(j=0;j<num;j++,i++)
	  s->lengthlist[i]=length;
	length++;
      }
    }
    break;
  default:
    /* EOF */
    return(-1);
  }
  
  /* Do we have a mapping to unpack? */
  switch((s->maptype=oggpack_read(opb,4))){
  case 0:
    /* no mapping */
    break;
  case 1: case 2:
    /* implicitly populated value mapping */
    /* explicitly populated value mapping */

    s->q_min=oggpack_read(opb,32);
    s->q_delta=oggpack_read(opb,32);
    s->q_quant=oggpack_read(opb,4)+1;
    s->q_sequencep=oggpack_read(opb,1);

    {
      int quantvals=0;
      switch(s->maptype){
      case 1:
	quantvals=_book_maptype1_quantvals(s);
	break;
      case 2:
	quantvals=s->entries*s->dim;
	break;
      }
      
      /* quantized values */
      if(quantvals*s->q_quant>oggpack_left(opb))goto _eofout;
      s->quantlist=(long *)_ogg_malloc(sizeof(*s->quantlist)*quantvals);
      if(!s->quantlist)goto _errout;
      for(i=0;i<quantvals;i++)
	s->quantlist[i]=oggpack_read(opb,s->q_quant);
      
      if(quantvals&&s->quantlist[quantvals-1]==-1)goto _eofout;
    }
    break;
  default:
    goto _errout;
  }

  /* all set */
  return(0);
  
 _errout:
 _eofout:
  vorbis_staticbook_clear(s);
  return(-1); 
}

/* 32 bits of the stream, from any byte */
#if defined(__GNUC__) && BYTE_ORDER==LITTLE_ENDIAN
typedef struct {
  ogg_uint32_t bits;
} __attribute__((packed,may_alias)) bits32;
#  define BITS32(ptr) (((const bits32 *)(ptr))->bits)
#else
#  define BITS32(ptr) ((ptr)[0]|((ptr)[1]<<8)|((ptr)[2]<<16)|\
		       ((ogg_uint32_t)(ptr)[3]<<24))
#endif

/* The word at the start of "bits", as dec_firsttable has it */
STIN ogg_int32_t find_word(const codebook *book,ogg_uint32_t bits){
  ogg_int32_t word=book->dec_firsttable[bits&((1<<book->dec_firsttablen)-1)];

  if(word<0){
    bits>>=book->dec_firsttablen;
    do{
      word=book->dec_tree[(bits&1)-word];
      bits>>=1;
    }while(word<0);
  }
  return(word);
}

/* a word near the end of the packet, or of a fragment of it */
static ogg_int32_t decode_last_words(const codebook *book,oggpack_buffer *b){
  int  read=book->dec_maxlength;
  long lok=oggpack_look(b,book->dec_firsttablen);
  ogg_int32_t word;

  if(lok>=0){
    word=book->dec_firsttable[lok];
    if(word>=0 && (word&63)<=book->dec_firsttablen){
      oggpack_adv(b,word&63);
      return(word);
    }
  }

  lok=oggpack_look(b,read);

  while(lok<0 && read>1)
    lok=oggpack_look(b,--read);

  if(lok<0){
    oggpack_adv(b,1); /* force eop */
    return(-1);
  }

  word=find_word(book,lok);
  if((word&63)<=read){
    oggpack_adv(b,word&63);
    return(word);
  }

  oggpack_adv(b,read+1);
  return(-1);
}

/* With 4 bytes ahead, there are at least 25 bits after headbit, and a word
   of 24 bits leaves a byte */
#define WORD_BITS 24

/* returns (n<<6)|length (see codebook.h), or -1 on eof */
STIN ogg_int32_t decode_word(const codebook *book,oggpack_buffer *b){
  if(b->headend>=4 && book->dec_maxlength<=WORD_BITS){
    ogg_int32_t word=find_word(book,BITS32(b->headptr)>>b->headbit);
    int bits=b->headbit+(word&63);

    b->headptr+=bits>>3;
    b->headend-=bits>>3;
    b->headbit=bits&7;
    return(word);
  }
  return(decode_last_words(book,b));
}

/* Decode side is specced and easier, because we don't need to find
   matches using different criteria; we simply read and map.  There are
   two things we need to do 'depending':
   
   We may need to support interleave.  We don't really, but it's
   convenient to do it here rather than rebuild the vector later.

   Cascades may be additive or multiplicitive; this is not inherent in
   the codebook, but set in the code using the codebook.  Like
   interleaving, it's easiest to do it here.  
   addmul==0 -> declarative (set the value)
   addmul==1 -> additive
   addmul==2 -> multiplicitive */

/* returns the [original, not compacted] entry number or -1 on eof *********/
long vorbis_book_decode(codebook *book, oggpack_buffer *b){
  if(book->used_entries>0){
    ogg_int32_t word=decode_word(book,b);
    if(word>=0)
      return(book->dec_index?book->dec_index[word>>6]:word>>6);
  }

  return(-1);
}

/* returns 0 on OK or -1 on eof *************************************/
long vorbis_book_decodevs_add(codebook *book,ogg_int32_t *a,
			      oggpack_buffer *b,int n,int point,long end){
  if(book->used_entries>0 && book->valuelist){
    int step=n/book->dim;
    ogg_int32_t **t = (ogg_int32_t **)alloca(sizeof(*t)*step);
    int i,j,o;
    int shift=point-book->binarypoint;
    
    for (i = 0; i < step; i++) {
      ogg_int32_t word=decode_word(book,b);
      if(word==-1)return(-1);
      t[i] = book->valuelist+(word>>6)*book->dim;
    }
    if(shift>=0){
      for(i=0,o=0;i<book->dim;i++,o+=step)
	for (j=0;j<step;j++)
	  a[o+j]+=t[j][i]>>shift;
    }else{
      for(i=0,o=0;i<book->dim;i++,o+=step)
	for (j=0;j<step;j++)
	  a[o+j]+=t[j][i]<<-shift;
    }
  }
  return(0);
}

long vorbis_book_decodev_add(codebook *book,ogg_int32_t *a,
			     oggpack_buffer *b,int n,int point,long end){
  return(vorbis_book_decodevv_add(book,&a,0,1,b,n,point,end));
}

long vorbis_book_decodev_set(codebook *book,ogg_int32_t *a,
			     oggpack_buffer *b,int n,int point){
  if(book->used_entries>0 && book->valuelist){
    int i,j;
    int shift=point-book->binarypoint;
    
    for(i=0;i<n;){
      ogg_int32_t word=decode_word(book,b);
      const ogg_int32_t *t=book->valuelist+(word>>6)*book->dim;
      if(word==-1)return(-1);
      for (j=0;j<book->dim;j++)
	a[i++]=(shift>=0?t[j]>>shift:t[j]<<-shift);
    }
  }else{

    int i,j;
    for(i=0;i<n;){
      for (j=0;j<book->dim;j++){
	a[i++]=0;
      }
    }
  }
  return(0);
}

/* The words of a partition for one or two channels, straight from the bytes
   of the fragment */
STIN long decodevv_add_fast(codebook *book,ogg_int32_t *p,ogg_int32_t *q,
			    oggpack_buffer *b,int n,int shift){
  const ogg_int32_t *values=book->valuelist;
  const ogg_int32_t *stop=p+n;
  const int dim=book->dim;
  const unsigned char *ptr=b->headptr;
  const unsigned char *last=ptr+b->headend-4; /* the last place for BITS32() */
  int bit=b->headbit;

  do{
    const ogg_int32_t *t;
    ogg_int32_t word;
    int j=dim;

    if(ptr<=last){
      word=find_word(book,BITS32(ptr)>>bit);
      bit+=word&63;
      ptr+=bit>>3;
      bit&=7;
    }else{
      b->headend=last+4-ptr;
      b->headptr=(unsigned char *)ptr;
      b->headbit=bit;
      word=decode_last_words(book,b);
      if(word==-1)return(-1);
      ptr=b->headptr;
      last=ptr+b->headend-4;
      bit=b->headbit;
    }

    t=values+(word>>6)*dim;
    if(q)
      do{
	ogg_int32_t x=p[0],y=q[0],u=t[0],v=t[1];
	*p++=x+(u>>shift);
	*q++=y+(v>>shift);
	t+=2;
      }while((j-=2)>0);
    else
      do{
	*p+++=*t++>>shift;
      }while(--j>0);
  }while(p<stop);

  b->headend=last+4-ptr;
  b->headptr=(unsigned char *)ptr;
  b->headbit=bit;
  return(0);
}

long vorbis_book_decodevv_add(codebook *book,ogg_int32_t **a,
			      long offset,int ch,
			      oggpack_buffer *b,int n,int point,long end){
  if(book->used_entries>0 && book->valuelist){
    long i,j;
    int chptr=0;
    int shift=point-book->binarypoint;
    int dim=book->dim;

    if(n>0 && shift>=0 && dim>0 && book->dec_maxlength<=WORD_BITS &&
       (offset+n+dim<=end || n*ch%dim==0)){
      if(ch==2 && !(dim&1))
	return(decodevv_add_fast(book,a[0]+offset,a[1]+offset,b,n,shift));
      if(ch==1)
	return(decodevv_add_fast(book,a[0]+offset,NULL,b,n,shift));
    }

    for(i=offset;i<offset+n;){
      const ogg_int32_t *t;
      ogg_int32_t word=decode_word(book,b);
      if(word==-1)return(-1);
      t=book->valuelist+(word>>6)*dim;
      for (j=0;j<dim;j++){
	if(i<end)
	  a[chptr][i]+=(shift>=0?t[j]>>shift:t[j]<<-shift);
	if(++chptr==ch){
	  chptr=0;
	  i++;
	}
      }
    }
  }
  return(0);
}
