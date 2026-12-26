/*
 * Copyright (c) 2002, 2003, 2004, 2005, 2007 by Christian Nowak <chnowak@web.de>
 * Last update: 20th October, 2007
 */

#include "mixer.h"

#define DO_LOOPING \
				if (forward) \
					{ \
						playpos += incval; \
						if (playpos >= loop_end) \
							{ \
								if (looped) \
									{ \
										if (pingpong) \
											{ \
												forward = !forward; \
												playpos -= incval; \
											} else \
											do playpos -= loop_end - loop_start; \
											while (playpos >= loop_end); \
									} else \
									{ \
										playpos = loop_end; \
										vinfo->playing = FALSE; \
										break; \
									} \
							} \
					} else \
					{ \
						playpos -= incval; \
						if ((s32)(playpos - loop_start) <= (s32)incval) \
							{ \
								if (looped) \
									{ \
										if (pingpong) \
											{ \
												forward = !forward; \
												playpos += incval; \
											} else \
											playpos += loop_end - loop_start; \
									} else \
									{ \
										playpos = loop_start; \
										vinfo->playing = FALSE; \
										break; \
									} \
							} \
					}

#define DO_LOOPING_OLD \
        playpos += incval; \
        if (playpos >= loop_end) \
          { \
            if (looped) \
              { \
                playpos -= loop_end-loop_start; \
              } else \
              { \
                playpos = loop_end; \
                vinfo->playing = FALSE; \
                break; \
              } \
          }

#define DO_LOOPING_PINGPONG \
				playpos += incval; \
				if (forward && playpos >= loop_end) \
					{ \
						if (looped) \
							{ \
								incval = -incval; \
								forward = FALSE; \
							} else \
							{ \
								playpos = loop_end; \
								vinfo->playing = FALSE; \
								break; \
							} \
					} else \
				if (!forward && playpos <= loop_start) \
					{ \
						if (looped) \
							{ \
								incval = -incval; \
								forward = TRUE; \
							} else \
							{ \
								playpos = loop_start; \
								vinfo->playing = FALSE; \
								break; \
							} \
					}

int mix_destbufsize(int flags) {

  int size = 1;

  if (flags & MIXER_DEST_STEREO)
    size *= 2;
  if (flags & MIXER_DEST_16BIT)
    size *= 2;

  return size;
}

int clearbuf_final(int flags, void *dest, int nSamples) {

  if (flags & MIXER_USE_S32) {

    if (flags & MIXER_DEST_STEREO) {

      clearbuf_s32((s32*)dest, 2, nSamples);
    } else {

      clearbuf_s32((s32*)dest, 1, nSamples);
    }
  }

  return nSamples;
}

int mix_final_1616bit(int flags, void *dest, int nSamples, MOD_VOICEINFO16 *vinfo, u8 mainvol) {

  if (flags & MIXER_USE_S32) {

    if (flags & MIXER_DEST_STEREO) {

      if (vinfo->sampleInfo->bit_16) {

	mix_s16m_to_s32s_1616bit((s32*)dest, nSamples, vinfo, mainvol);
      } else {

	mix_s8m_to_s32s_1616bit((s32*)dest, nSamples, vinfo, mainvol);
      }
    } else {

      if (vinfo->sampleInfo->bit_16) {

	mix_s16m_to_s32m_1616bit((s32*)dest, nSamples, vinfo, mainvol);
      } else {

	mix_s8m_to_s32m_1616bit((s32*)dest, nSamples, vinfo, mainvol);
      }
    }
  }

  return nSamples;
}

int copybuf_final(int flags, void *dest, void *src, int nSamples) {

  if (flags & MIXER_USE_S32) {

    if (flags & MIXER_DEST_SIGNED) {

      if (flags & MIXER_DEST_16BIT) {

	if (flags & MIXER_DEST_STEREO) {

	  copybuf_s32_to_s16((s16*)dest, (s32*)src, 2, nSamples);
	} else {

	  copybuf_s32_to_s16((s16*)dest, (s32*)src, 1, nSamples);
	}
      } else {

	if (flags & MIXER_DEST_STEREO) {

	  copybuf_s32_to_s8((s8*)dest, (s32*)src, 2, nSamples);
	} else {

	  copybuf_s32_to_s8((s8*)dest, (s32*)src, 1, nSamples);
	}
      }
    } else {

      if (flags & MIXER_DEST_16BIT) {

	if (flags & MIXER_DEST_STEREO) {

	  copybuf_s32_to_u16((u16*)dest, (s32*)src, 2, nSamples);
	} else {

	  copybuf_s32_to_u16((u16*)dest, (s32*)src, 1, nSamples);
	}
      } else {

	if (flags & MIXER_DEST_STEREO) {

	  copybuf_s32_to_u8((u8*)dest, (s32*)src, 2, nSamples);
	} else {

	  copybuf_s32_to_u8((u8*)dest, (s32*)src, 1, nSamples);
	}
      }
    }
  }

  return nSamples;
}

#ifdef __mips__

/* See mixer_mips.S */
u32 modplay_add_mono8(s32 *dest, const void *data, u32 playpos, u32 step, int pairs, s32 lvolume, s32 rvolume);
u32 modplay_add_mono16(s32 *dest, const void *data, u32 playpos, u32 step, int pairs, s32 lvolume, s32 rvolume);
u32 modplay_add_stereo8(s32 *dest, const void *data, u32 playpos, u32 step, int pairs, s32 lvolume, s32 rvolume);
u32 modplay_add_stereo16(s32 *dest, const void *data, u32 playpos, u32 step, int pairs, s32 lvolume, s32 rvolume);

#else

#define ADD_SAMPLES(name, type, channels) \
static u32 name(s32 *dest, const void *data, u32 playpos, u32 step, int pairs, s32 lvolume, s32 rvolume) { \
  int k; \
  for (k = 0; k < 2 * pairs; k++, playpos += step) { \
    s32 value = ((type*)data)[playpos >> MIXER_SHIFT]; \
    *dest++ += value * lvolume; \
    if (channels == 2) \
      *dest++ += value * rvolume; \
  } \
  return playpos; \
}
ADD_SAMPLES(modplay_add_mono8, s8, 1)
ADD_SAMPLES(modplay_add_mono16, s16, 1)
ADD_SAMPLES(modplay_add_stereo8, s8, 2)
ADD_SAMPLES(modplay_add_stereo16, s16, 2)

#endif

/* Adds a voice to a buffer of 1 or 2 channels. Returns the number of samples
   that are left when the voice ends before. */
static int mix_voice(s32 *dest, int channels, int nSamples, MOD_VOICEINFO16 *vinfo, s32 lvolume, s32 rvolume) {

  MIXER_TYPE playpos = vinfo->playpos;
  MIXER_TYPE incval = vinfo->incval;
  MIXER_TYPE loop_end = ((MIXER_TYPE)vinfo->sampleInfo->loop_end) << MIXER_SHIFT;
  MIXER_TYPE loop_start = ((MIXER_TYPE)vinfo->sampleInfo->loop_start) << MIXER_SHIFT;
  BOOL looped = vinfo->sampleInfo->looped && loop_start < loop_end;
  BOOL forward = vinfo->forward;
  BOOL pingpong = vinfo->sampleInfo->pingpong;
  BOOL bit_16 = vinfo->sampleInfo->bit_16;
  void *sampledata = vinfo->sampleInfo->sampledata;

  if (!bit_16) {

    lvolume <<= 8;
    rvolume <<= 8;
  }

  while (nSamples > 0 && vinfo->playing) {

    u32 count = 0;
    int k;

    /* How many samples can be read before DO_LOOPING has something to do? */
    if (forward) {

      if (playpos < loop_end && incval != 0)
        count = (loop_end - 1 - playpos) / incval;
    } else if ((s32)incval > 0 && (s32)(playpos - loop_start) > (s32)incval)
      count = (playpos - loop_start - 1) / incval - 1;

    if (count > (u32)nSamples)
      count = nSamples;
    count &= ~1;

    if (count > 0) {

      MIXER_TYPE step = forward ? incval : -incval;

      if ((lvolume | rvolume) == 0)
        playpos += count * step;
      else
        playpos = (channels == 1 ? (bit_16 ? modplay_add_mono16 : modplay_add_mono8) :
                                   (bit_16 ? modplay_add_stereo16 : modplay_add_stereo8))
                  (dest, sampledata, playpos, step, count >> 1, lvolume, rvolume);
      dest += count * channels;
      nSamples -= count;
    }

    for (k = 0; k < 2 && nSamples > 0; k++) {

      s32 value = bit_16 ? ((s16*)sampledata)[playpos >> MIXER_SHIFT] :
                           ((s8*)sampledata)[playpos >> MIXER_SHIFT];
      *dest++ += value * lvolume;
      if (channels == 2)
        *dest++ += value * rvolume;
      nSamples--;
      DO_LOOPING;
    }
  }

  vinfo->playpos = playpos;
  vinfo->forward = forward;

  return nSamples;
}

/* Mix s8 mono -> s32 mono, 16.16bit fixed point */
int mix_s8m_to_s32m_1616bit(s32 *dest, int nSamples, MOD_VOICEINFO16 *vinfo, u8 mainvol) {

  s32 volume = ((s32)vinfo->volume * (s32)mainvol * (s32)vinfo->envVolume) >> 12;

  mix_voice(dest, 1, nSamples, vinfo, volume, 0);

  return nSamples;
}

/* Mix s16 mono -> s32 mono, 16.16bit fixed point */
int mix_s16m_to_s32m_1616bit(s32 *dest, int nSamples, MOD_VOICEINFO16 *vinfo, u8 mainvol) {

  return mix_s8m_to_s32m_1616bit(dest, nSamples, vinfo, mainvol);
}

/* Mix s8 mono -> s32 stereo, 16.16bit fixed point */
int mix_s8m_to_s32s_1616bit(s32 *dest, int nSamples, MOD_VOICEINFO16 *vinfo, u8 mainvol) {

  int rest = nSamples & 7;
  int left;
  s32 volume;
  u8 lvolume, rvolume;
  s32 panning;

  if (!vinfo->playing)
    return nSamples;

  volume = ((s32)vinfo->volume * (s32)mainvol * (s32)vinfo->envVolume) >> 12;

  panning = ((s32)(vinfo->panning >> 2) - 32) + ((s32)vinfo->envPanning - 32);
  if (panning > 32)
    panning = 32;
  if (panning < -32)
    panning = -32;
  panning += 32;

  lvolume = (((u32)64 - panning) * volume) >> 6;
  rvolume = (((u32)panning) * volume) >> 6;

  left = mix_voice(dest, 2, nSamples, vinfo, lvolume, rvolume);

  /* The value where the sample ends is only heard in this case */
  if (!vinfo->playing && rest != 0 && left >= rest) {

    s32 value = ((s8*)vinfo->sampleInfo->sampledata)[vinfo->playpos >> MIXER_SHIFT] << 8;
    dest += 2 * (nSamples - left);
    dest[0] += value * lvolume;
    dest[1] += value * rvolume;
  }

  return nSamples;
}

/* Mix s16 mono -> s32 stereo, 16.16bit fixed point */
int mix_s16m_to_s32s_1616bit(s32 *dest, int nSamples, MOD_VOICEINFO16 *vinfo, u8 mainvol) {

  s32 volume;
  u8 lvolume, rvolume;

  volume = ((s32)vinfo->volume * (s32)mainvol * (s32)vinfo->envVolume) >> 12;

  lvolume = (((u32)64-(vinfo->panning >> 2))*volume) >> 6;
  rvolume = (((u32)(vinfo->panning >> 2))*volume) >> 6;

  mix_voice(dest, 2, nSamples, vinfo, lvolume, rvolume);

  return nSamples;
}

void clearbuf_s32(s32 *dest, int channels, int nSamples) {

  int k;
  int mxamount;
  int mxrest;

  mxamount = (nSamples * channels) >> 3;
  mxrest   = (nSamples * channels) & ((1 << 3) - 1);

  for (k = 0; k < mxamount; k++) {

    (*(dest++)) = 0;
    (*(dest++)) = 0;
    (*(dest++)) = 0;
    (*(dest++)) = 0;
    (*(dest++)) = 0;
    (*(dest++)) = 0;
    (*(dest++)) = 0;
    (*(dest++)) = 0;
  }

  for (k = 0; k < mxrest; k++) {

    (*(dest++)) = 0;
  }

/*    for (k = 0; k < nSamples * channels; k++)
      dest[k] = 0;*/
}

static void clip_s32_to_s16(s16 *dest, s32 *src, int count) {

  int k;

  for (k = 0; k < count; k++) {

    s32 value = src[k] >> 8;

    if (value < -32768)
      value = -32768;
    else if (value > 32767)
      value = 32767;

    dest[k] = (s16)value;
  }
}

void copybuf_s32_to_s16(s16 *dest, s32 *src, int channels, int nSamples) {

  const u32 bias = 32768 << 8;
  int count = nSamples * channels;

  for (; count >= 8; count -= 8, dest += 8, src += 8) {

    s32 a = src[0], b = src[1], c = src[2], d = src[3];
    s32 e = src[4], f = src[5], g = src[6], h = src[7];

    /* Most of the time, there is nothing to clip */
    if (((a + bias) | (b + bias) | (c + bias) | (d + bias) |
         (e + bias) | (f + bias) | (g + bias) | (h + bias)) >> 24)
      clip_s32_to_s16(dest, src, 8);
    else {

      dest[0] = a >> 8;
      dest[1] = b >> 8;
      dest[2] = c >> 8;
      dest[3] = d >> 8;
      dest[4] = e >> 8;
      dest[5] = f >> 8;
      dest[6] = g >> 8;
      dest[7] = h >> 8;
    }
  }

  clip_s32_to_s16(dest, src, count);
}

#define CLIP_S32(a) \
  if (a < -32768) a = 32768; else if (a > 32767) a = 32767;

void copybuf_s32_to_u16(u16 *dest, s32 *src, int channels, int nSamples) {

  int k;
  int mxamount;
  int mxrest;

  mxamount = (nSamples * channels) >> 3;
  mxrest   = (nSamples * channels) & ((1 << 3) - 1);

  for (k = 0; k < mxamount; k++) {

    s32 value;

    value = (*(src++)) >> 7;
    CLIP_S32(value);
    (*(dest++)) = ((u16)(s16)value) ^ 0x8000;

    value = (*(src++)) >> 7;
    CLIP_S32(value);
    (*(dest++)) = ((u16)(s16)value) ^ 0x8000;

    value = (*(src++)) >> 7;
    CLIP_S32(value);
    (*(dest++)) = ((u16)(s16)value) ^ 0x8000;

    value = (*(src++)) >> 7;
    CLIP_S32(value);
    (*(dest++)) = ((u16)(s16)value) ^ 0x8000;

    value = (*(src++)) >> 7;
    CLIP_S32(value);
    (*(dest++)) = ((u16)(s16)value) ^ 0x8000;

    value = (*(src++)) >> 7;
    CLIP_S32(value);
    (*(dest++)) = ((u16)(s16)value) ^ 0x8000;

    value = (*(src++)) >> 7;
    CLIP_S32(value);
    (*(dest++)) = ((u16)(s16)value) ^ 0x8000;

    value = (*(src++)) >> 7;
    CLIP_S32(value);
    (*(dest++)) = ((u16)(s16)value) ^ 0x8000;
  }

  for (k = 0; k < mxrest; k++) {

    s32 value;

    value = (*(src++)) >> 7;
    CLIP_S32(value);
    (*(dest++)) = ((u16)(s16)value) ^ 0x8000;
  }

/*    for (k=0; k<nSamples*channels; k++)
      {
        s32 value = src[k]>>7;
        if (value<-32768)
          value = -32768;
        else
        if (value>32767)
          value = 32767;
        dest[k] = ((u16)(s16)value)^0x8000;
      }*/
}

void copybuf_s32_to_s8(s8 *dest, s32 *src, int channels, int nSamples) {

  int k;

  for (k = 0; k < nSamples * channels; k++) {

    s32 value = src[k] >> 16;

    if (value < -128)
      value = -128;
    else if (value > 127)
      value = 127;
    dest[k] = (s8)value;
  }
}

void copybuf_s32_to_u8(u8 *dest, s32 *src, int channels, int nSamples) {

  int k;

  for (k = 0; k < nSamples * channels; k++) {

    s32 value = src[k] >> 16;

    if (value < -128)
      value = -128;
    else if (value > 127)
      value = 127;
    dest[k] = ((u8)(s8)value) ^ 0x80;
  }
}
