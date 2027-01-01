/*	MikMod sound library
	(c) 1998, 1999, 2000, 2001 Miodrag Vallat and others - see file AUTHORS
	for complete list.

	This library is free software; you can redistribute it and/or modify
	it under the terms of the GNU Library General Public License as
	published by the Free Software Foundation; either version 2 of
	the License, or (at your option) any later version.
 
	This program is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU Library General Public License for more details.
 
	You should have received a copy of the GNU Library General Public
	License along with this library; if not, write to the Free Software
	Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
	02111-1307, USA.
*/

/*==============================================================================

  $Id: virtch_common.c,v 1.1.1.1 2004/06/01 12:16:18 raph Exp $

  Common source parts between the two software mixers.
  Compiled alone, it has the functions that call the mixer in use.

==============================================================================*/

#ifndef _IN_VIRTCH_

#include "mikmod_internals.h"

#include <stdlib.h>

/* The one in use: VC_Init() chooses it */
static const VC_MIXER *mixer=&VC1_Mixer;

/* VC_Exit() gives back the samples of all the modules, and the next ones get the
   same numbers.  A module older than that must neither play them nor free them:
   the high bits of a handle tell which VC_Init() it comes after. */
#define HANDLEBITS 9	/* more than MAXSAMPLEHANDLES */
#define MAXSESSION (0x7fff>>HANDLEBITS)
static SWORD session=0;

BOOL VC_Init(void)
{
	const VC_MIXER *hq=(md_mode&DMODE_HQMIXER)?VC_HQMixer():NULL;

	mixer=hq?hq:&VC1_Mixer;
	session=(session+1)&MAXSESSION;
	return mixer->Init();
}

void VC_Exit(void)
{ mixer->Exit(); }

BOOL VC_SetNumVoices(void)
{ return mixer->SetNumVoices(); }

ULONG VC_SampleSpace(int type)
{ return mixer->SampleSpace(type); }

ULONG VC_SampleLength(int type,SAMPLE* s)
{ return mixer->SampleLength(type,s); }

BOOL VC_PlayStart(void)
{ return mixer->PlayStart(); }

void VC_PlayStop(void)
{ mixer->PlayStop(); }

SWORD VC_SampleLoad(struct SAMPLOAD* sload,int type)
{
	SWORD handle=mixer->SampleLoad(sload,type);

	return (handle<0)?handle:(SWORD)((session<<HANDLEBITS)|handle);
}

void VC_SampleUnload(SWORD handle)
{
	if((handle>>HANDLEBITS)==session)
		mixer->SampleUnload(handle&((1<<HANDLEBITS)-1));
}

ULONG VC_WriteBytes(SBYTE* buf,ULONG todo)
{ return mixer->WriteBytes(buf,todo); }

ULONG VC_SilenceBytes(SBYTE* buf,ULONG todo)
{ return mixer->SilenceBytes(buf,todo); }

void VC_VoiceSetVolume(UBYTE voice,UWORD vol)
{ mixer->VoiceSetVolume(voice,vol); }

UWORD VC_VoiceGetVolume(UBYTE voice)
{ return mixer->VoiceGetVolume(voice); }

void VC_VoiceSetFrequency(UBYTE voice,ULONG frq)
{ mixer->VoiceSetFrequency(voice,frq); }

ULONG VC_VoiceGetFrequency(UBYTE voice)
{ return mixer->VoiceGetFrequency(voice); }

void VC_VoiceSetPanning(UBYTE voice,ULONG pan)
{ mixer->VoiceSetPanning(voice,pan); }

ULONG VC_VoiceGetPanning(UBYTE voice)
{ return mixer->VoiceGetPanning(voice); }

void VC_VoicePlay(UBYTE voice,SWORD handle,ULONG start,ULONG size,ULONG reppos,ULONG repend,UWORD flags)
{
	if((handle>>HANDLEBITS)==session)
		mixer->VoicePlay(voice,handle&((1<<HANDLEBITS)-1),start,size,reppos,repend,flags);
}

void VC_VoiceStop(UBYTE voice)
{ mixer->VoiceStop(voice); }

BOOL VC_VoiceStopped(UBYTE voice)
{ return mixer->VoiceStopped(voice); }

SLONG VC_VoiceGetPosition(UBYTE voice)
{ return mixer->VoiceGetPosition(voice); }

ULONG VC_VoiceRealVolume(UBYTE voice)
{ return mixer->VoiceRealVolume(voice); }

/* The echo (md_reverb), for both mixers: eight delay lines for each voice, all
   in one block of memory.  It is large (about 80 Kb for each voice at 44100 Hz),
   and is allocated when md_reverb is first used.  Larger values of REVERBERATION
   make the delays shorter; smaller ones sound more like a crappy echo. */
#define ECHO_LINES 8
#define ECHO_BLOCK 64
#define REVERBERATION 110000L

static const UWORD echo_delay[ECHO_LINES]=
	{5000,5078,5313,5703,6250,6953,7813,8828};
static SLONG *echo_mem=NULL;
static SLONG *echo_start[2][ECHO_LINES],*echo_at[2][ECHO_LINES];
static ULONG echo_length[ECHO_LINES];

static BOOL EchoStart(int voices)
{
	ULONG total=0;
	int t;

	for(t=0;t<ECHO_LINES;t++) {
		echo_length[t]=(echo_delay[t]*(ULONG)md_mixfreq)/REVERBERATION;
		if(!echo_length[t]) echo_length[t]=1;
		total+=echo_length[t];
	}
	if(!(echo_mem=(SLONG*)_mm_calloc(total*voices,sizeof(SLONG)))) return 1;

	echo_start[0][0]=echo_mem;
	echo_start[1][0]=echo_mem+total;
	for(t=0;t<ECHO_LINES;t++) {
		if(t) {
			echo_start[0][t]=echo_start[0][t-1]+echo_length[t-1];
			echo_start[1][t]=echo_start[1][t-1]+echo_length[t-1];
		}
		echo_at[0][t]=echo_start[0][t];
		echo_at[1][t]=echo_start[1][t];
	}
	return 0;
}

void VC_EchoStop(void)
{
	free(echo_mem);
	echo_mem=NULL;
}

/* Two lines of a voice: what comes out of the first is added to the sound, what
   comes out of the second is subtracted.  A value x of a line comes back as
   (percent*x)>>7, computed here as x+(((percent-128)*x)>>7): the product remains
   within 32 bits with more voices. */
static void EchoLines(int voice,int line,const SLONG* in,SLONG* srce,int voices,int todo,int percent)
{
	SLONG *a=echo_at[voice][line],*b=echo_at[voice][line+1];
	SLONG *const a0=echo_start[voice][line],*const b0=echo_start[voice][line+1];
	SLONG *const a1=a0+echo_length[line],*const b1=b0+echo_length[line+1];
	SLONG x=*a,y=*b;

	percent-=128;
	do {
		const SLONG sample=*in++;

		*a++=sample+x+((percent*x)>>7);
		if(a==a1) a=a0;
		x=*a;
		*b++=sample+y+((percent*y)>>7);
		if(b==b1) b=b0;
		y=*b;
		*srce+=x-y;
		srce+=voices;
	} while(--todo);
	echo_at[voice][line]=a;
	echo_at[voice][line+1]=b;
}

void VC_Echo(SLONG* srce,ULONG count,int voices,int percent)
{
	SLONG in[ECHO_BLOCK];
	int t,todo,voice;

	if((!echo_mem)&&(EchoStart(voices))) {
		md_reverb=0;	/* not enough memory: no echo */
		return;
	}
	for(;count;count-=todo,srce+=todo*voices) {
		todo=(count<ECHO_BLOCK)?count:ECHO_BLOCK;
		for(voice=0;voice<voices;voice++) {
			for(t=0;t<todo;t++) in[t]=srce[voice+t*voices]>>3;
			for(t=0;t<ECHO_LINES;t+=2)
				EchoLines(voice,t,in,srce+voice,voices,todo,percent);
		}
	}
}

#else

#ifndef _VIRTCH_COMMON_
#define _VIRTCH_COMMON_

static ULONG samples2bytes(ULONG samples)
{
	if(vc_mode & DMODE_16BITS) samples <<= 1;
	if(vc_mode & DMODE_STEREO) samples <<= 1;
	return samples;
}

static ULONG bytes2samples(ULONG bytes)
{
	if(vc_mode & DMODE_16BITS) bytes >>= 1;
	if(vc_mode & DMODE_STEREO) bytes >>= 1;
	return bytes;
}

/* Fill the buffer with 'todo' bytes of silence (it depends on the mixing mode
   how the buffer is filled) */
ULONG VC1_SilenceBytes(SBYTE* buf,ULONG todo)
{
	todo=samples2bytes(bytes2samples(todo));

	/* clear the buffer to zero (16 bits signed) or 0x80 (8 bits unsigned) */
	if(vc_mode & DMODE_16BITS)
		memset(buf,0,todo);
	else
		memset(buf,0x80,todo);

	return todo;
}

void VC1_WriteSamples(SBYTE*,ULONG);

/* Writes 'todo' mixed SBYTES (!!) to 'buf'. It returns the number of SBYTES
   actually written to 'buf' (which is rounded to number of samples that fit
   into 'todo' bytes). */
ULONG VC1_WriteBytes(SBYTE* buf,ULONG todo)
{
	if(!vc_softchn)
		return VC1_SilenceBytes(buf,todo);

	todo = bytes2samples(todo);
	VC1_WriteSamples(buf,todo);

	return samples2bytes(todo);
}

void VC1_Exit(void)
{
	if(vc_tickbuf) free(vc_tickbuf);
	if(vinf) free(vinf);
	if(Samples) {
		int t;

		/* the ones of the modules that are still loaded */
		for(t=0;t<MAXSAMPLEHANDLES;t++)
			if(Samples[t]) free(Samples[t]);
		free(Samples);
	}

	vc_tickbuf = NULL;
	vinf = NULL;
	Samples = NULL;
}

UWORD VC1_VoiceGetVolume(UBYTE voice)
{
	return vinf[voice].vol;
}

ULONG VC1_VoiceGetPanning(UBYTE voice)
{
	return vinf[voice].pan;
}

void VC1_VoiceSetFrequency(UBYTE voice,ULONG frq)
{
	vinf[voice].frq=frq;
}

ULONG VC1_VoiceGetFrequency(UBYTE voice)
{
	return vinf[voice].frq;
}

void VC1_VoicePlay(UBYTE voice,SWORD handle,ULONG start,ULONG size,ULONG reppos,ULONG repend,UWORD flags)
{
	vinf[voice].flags    = flags;
	vinf[voice].handle   = handle;
	vinf[voice].start    = start;
	vinf[voice].size     = size;
	vinf[voice].reppos   = reppos;
	vinf[voice].repend   = repend;
	vinf[voice].kick     = 1;
	if(voice>=vc_used) vc_used=voice+1;
}

void VC1_VoiceStop(UBYTE voice)
{
	vinf[voice].active = 0;
}  

BOOL VC1_VoiceStopped(UBYTE voice)
{
	return(vinf[voice].active==0);
}

SLONG VC1_VoiceGetPosition(UBYTE voice)
{
	return(vinf[voice].current>>FRACBITS);
}

void VC1_VoiceSetVolume(UBYTE voice,UWORD vol)
{    
	/* protect against clicks if volume variation is too high */
	if(abs((int)vinf[voice].vol-(int)vol)>32)
		vinf[voice].rampvol=CLICK_BUFFER;
	vinf[voice].vol=vol;
}

void VC1_VoiceSetPanning(UBYTE voice,ULONG pan)
{
	/* protect against clicks if panning variation is too high */
	if(abs((int)vinf[voice].pan-(int)pan)>48)
		vinf[voice].rampvol=CLICK_BUFFER;
	vinf[voice].pan=pan;
}

/*========== External mixer interface */

void VC1_SampleUnload(SWORD handle)
{
	if (Samples && handle<MAXSAMPLEHANDLES) {
		if (Samples[handle])
			free(Samples[handle]);
		Samples[handle]=NULL;
	}
}

SWORD VC1_SampleLoad(struct SAMPLOAD* sload,int type)
{
	SAMPLE *s = sload->sample;
	int handle;
	ULONG t, length,loopstart,loopend;

	if(type==MD_HARDWARE) return -1;

	/* Find empty slot to put sample address in */
	for(handle=0;handle<MAXSAMPLEHANDLES;handle++)
		if(!Samples[handle]) break;

	if(handle==MAXSAMPLEHANDLES) {
		_mm_errno = MMERR_OUT_OF_HANDLES;
		return -1;
	}
	
	/* Reality check for loop settings */
	if (s->loopend > s->length)
		s->loopend = s->length;
	if (s->loopstart >= s->loopend)
		s->flags &= ~SF_LOOP;

	length    = s->length;
	loopstart = s->loopstart;
	loopend   = s->loopend;

	SL_SampleSigned(sload);
	SL_Sample8to16(sload);

	if((length>0x3fffffff)||
	   (!(Samples[handle]=(SWORD*)_mm_malloc((length+20)<<1)))) {
		_mm_errno = MMERR_SAMPLE_TOO_BIG;
		return -1;
	}

	/* read sample into buffer */
	if (SL_Load(Samples[handle],sload,length)) {
		VC1_SampleUnload(handle);
		return -1;
	}

	/* Unclick sample */
	if(s->flags & SF_LOOP) {
		if(s->flags & SF_BIDI)
			for(t=0;(t<16)&&(t<loopend);t++)
				Samples[handle][loopend+t]=Samples[handle][(loopend-t)-1];
		else
			for(t=0;t<16;t++)
				Samples[handle][loopend+t]=Samples[handle][t+loopstart];
	} else
		for(t=0;t<16;t++)
			Samples[handle][t+length]=0;

	return handle;
}

ULONG VC1_SampleSpace(int type)
{
	return vc_memory;
}

ULONG VC1_SampleLength(int type,SAMPLE* s)
{
	if (!s) return 0;

	return (s->length*((s->flags&SF_16BITS)?2:1))+16;
}

ULONG VC1_VoiceRealVolume(UBYTE voice)
{
	ULONG i,s,size;
	int k,j;
	SWORD *smp;
	SLONG t;

	t = vinf[voice].current>>FRACBITS;
	if(!vinf[voice].active) return 0;

	s = vinf[voice].handle;
	size = vinf[voice].size;

	i=64; t-=64; k=0; j=0;
	if(i>size) i = size;
	if(t<0) t = 0;
	if(t+i > size) t = size-i;

	i &= ~1;  /* make sure it's EVEN. */

	smp = &Samples[s][t];
	for(;i;i--,smp++) {
		if(k<*smp) k = *smp;
		if(j>*smp) j = *smp;
	}
	return abs(k-j);
}

#endif

#endif

/* ex:set ts=4: */
