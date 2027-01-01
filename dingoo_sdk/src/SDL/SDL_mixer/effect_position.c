/*
    SDL_mixer:  An audio mixer library based on the SDL library
    Copyright (C) 1997-2009 Sam Lantinga

    This library is free software; you can redistribute it and/or
    modify it under the terms of the GNU Library General Public
    License as published by the Free Software Foundation; either
    version 2 of the License, or (at your option) any later version.

    This library is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
    Library General Public License for more details.

    You should have received a copy of the GNU Library General Public
    License along with this library; if not, write to the Free
    Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

    This file by Ryan C. Gordon (icculus@icculus.org)

    These are some internally supported special effects that use SDL_mixer's
    effect callback API. They are meant for speed over quality.  :)
*/

/* $Id: effect_position.c 5045 2009-10-11 02:59:12Z icculus $ */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "SDL.h"
#include "SDL_mixer.h"
#include "SDL_endian.h"

#define __MIX_INTERNAL_EFFECT__
#include "effects_internal.h"

#include <dingoo/cache.h>

/*
 * Positional effects...panning, distance attenuation, etc.
 *
 * The console plays 16 signed bits (lsb), one or two channels: the mixer never
 * works with anything else, whatever Mix_OpenAudio() is asked for.
 */

typedef struct _Eff_positionargs
{
    Uint8 speaker[2];   /* volumes: left, right */
    Uint8 distance;     /* the one of both of them */
    Uint8 swap;         /* exchange left and right channels */
    int in_use;
} position_args;

static position_args **pos_args_array = NULL;
static position_args *pos_args_global = NULL;
static int position_channels = 0;

void _Eff_PositionDeinit(void)
{
    int i;
    for (i = 0; i < position_channels; i++) {
        free(pos_args_array[i]);
    }

    position_channels = 0;

    free(pos_args_global);
    pos_args_global = NULL;
    free(pos_args_array);
    pos_args_array = NULL;
}


/* This just frees up the callback-specific data. */
static void _Eff_PositionDone(int channel, void *udata)
{
    if (channel < 0) {
        if (pos_args_global != NULL) {
            free(pos_args_global);
            pos_args_global = NULL;
        }
    }

    else if (pos_args_array[channel] != NULL) {
        free(pos_args_array[channel]);
        pos_args_array[channel] = NULL;
    }
}


/* volume * distance, 65536 for 255 * 255. There is no floating point unit. */
#define VOLUME(args, i) \
    (((args)->speaker[i] * (args)->distance * 65536u + 65024) / 65025)

/* A sample of 16 bits * volume / 65536, rounded towards zero: ROUNDING is what
   to add before the division, as the upper half of a negative sample is 65535.
   SCALE_NEXT starts p = s * volume, and ends the previous product (p0, r0).
   On MIPS, these are the 4 cycles before the multiplier can start again. */
#define ROUNDING(s) ((int) ((Uint32) (s) >> 16))
#if defined(__mips__) && defined(__GNUC__)
#define SCALE_NEXT(p, s, volume, p0, r0)                       \
    __asm__ __volatile__(                                      \
        "mul    %0, %1, %3\n\t"                                \
        "srl    %1, %1, 16\n\t"                                \
        "addu   %2, %2, %4\n\t"                                \
        "sra    %2, %2, 16"                                    \
        : "=&r" (p), "+r" (s), "+r" (p0)                       \
        : "r" (volume), "r" (r0) : "hi", "lo")
#else
#define SCALE_NEXT(p, s, volume, p0, r0)                       \
    ((p) = (s) * (volume), (s) = ROUNDING(s), (p0) = ((p0) + (r0)) >> 16)
#endif

void _Eff_position_copy_s16lsb(void *dst, const void *src, int len, void *udata)
{
    const position_args *args = (const position_args *) udata;
    const Sint16 *in = (const Sint16 *) src;
    int swap = args->swap;
    int left = VOLUME(args, swap);
    int right = VOLUME(args, !swap);
    Sint16 *outl = (Sint16 *) dst + swap;
    Sint16 *outr = (Sint16 *) dst + !swap;
    int l0, r0, l1, r1, p0, p1, p2, p3;

    for (; len >= 8; len -= 8) {
        if (len >= 72) {
            __dcache_line_fetch(&in[32]);
        }
        l0 = (Sint16) SDL_SwapLE16(in[0]);
        r0 = (Sint16) SDL_SwapLE16(in[1]);
        l1 = (Sint16) SDL_SwapLE16(in[2]);
        r1 = (Sint16) SDL_SwapLE16(in[3]);
        in += 4;
        p0 = l0 * left;
        l0 = ROUNDING(l0);
        SCALE_NEXT(p1, r0, right, p0, l0);
        SCALE_NEXT(p2, l1, left, p1, r0);
        SCALE_NEXT(p3, r1, right, p2, l1);
        p3 = (p3 + r1) >> 16;
        outl[0] = (Sint16) SDL_SwapLE16(p0);
        outr[0] = (Sint16) SDL_SwapLE16(p1);
        outl[2] = (Sint16) SDL_SwapLE16(p2);
        outr[2] = (Sint16) SDL_SwapLE16(p3);
        outl += 4;
        outr += 4;
    }

    /* the end: a pair of samples, the last one of a mono sound, half of one */
    if (len & 4) {
        l0 = (Sint16) SDL_SwapLE16(in[0]);
        r0 = (Sint16) SDL_SwapLE16(in[1]);
        in += 2;
        *outl = (Sint16) SDL_SwapLE16(l0 * left / 65536);
        *outr = (Sint16) SDL_SwapLE16(r0 * right / 65536);
        outl += 2;
        outr += 2;
    }
    outl -= swap;
    if (len & 2) {
        *outl++ = (Sint16) SDL_SwapLE16((Sint16) SDL_SwapLE16(*in++) * left / 65536);
    }
    if (len & 1) {
        *(Uint8 *) outl = *(const Uint8 *) in;
    }
}
void _Eff_position_s16lsb(int chan, void *stream, int len, void *udata)
{
    _Eff_position_copy_s16lsb(stream, stream, len, udata);
}


static void init_position_args(position_args *args)
{
    memset(args, '\0', sizeof (position_args));
    memset(args->speaker, 255, sizeof (args->speaker));
    args->distance = 255;
}


static position_args *get_position_arg(int channel)
{
    void *rc;
    int i;

    if (channel < 0) {
        if (pos_args_global == NULL) {
            pos_args_global = malloc(sizeof (position_args));
            if (pos_args_global == NULL) {
                Mix_SetError("Out of memory");
                return(NULL);
            }
            init_position_args(pos_args_global);
        }

        return(pos_args_global);
    }

    if (channel >= position_channels) {
        rc = realloc(pos_args_array, (channel + 1) * sizeof (position_args *));
        if (rc == NULL) {
            Mix_SetError("Out of memory");
            return(NULL);
        }
        pos_args_array = (position_args **) rc;
        for (i = position_channels; i <= channel; i++) {
            pos_args_array[i] = NULL;
        }
        position_channels = channel + 1;
    }

    if (pos_args_array[channel] == NULL) {
        pos_args_array[channel] = (position_args *)malloc(sizeof(position_args));
        if (pos_args_array[channel] == NULL) {
            Mix_SetError("Out of memory");
            return(NULL);
        }
        init_position_args(pos_args_array[channel]);
    }

    return(pos_args_array[channel]);
}


/* How many channels the mixer plays, 0 if it is not open */
static int get_channels(void)
{
    int channels = 0;

    if (Mix_QuerySpec(NULL, NULL, &channels) == 0) {
        Mix_SetError("Audio device hasn't been opened");
        return(0);
    }
    return(channels);
}


/* The effect of args for a channel: registered if it was not, or removed, with
   args, if it changes nothing any more */
static int set_position_effect(int channel, position_args *args, int useful)
{
    int retval = 1;

    if (!useful) {
        if (args->in_use) {
            retval = _Mix_UnregisterEffect_locked(channel, _Eff_position_s16lsb);
        }
    } else if (!args->in_use) {
        args->in_use = 1;
        retval = _Mix_RegisterEffect_locked(channel, _Eff_position_s16lsb,
                                            _Eff_PositionDone, (void *) args);
        if (!retval) {
            args->in_use = 0;
        }
    }
    return(retval);
}

static int fade(int part, int whole)
{
    int volume = 255 * part / whole;
    return((volume > 255) ? 255 : volume);
}

/* The volume of a speaker for a sound that comes from an angle, 0 to 539 from
   the front for the left one, from the back for the right one.

   We only attenuate if the angle falls on the far side of center; that is, a
   sound at the front or at the back does not attenuate either speaker, due west
   silences the right one and due east the left one. I think of this as
   occlusion by one's own head.  :) */
static int amplitude(int angle)
{
    if (angle >= 360) {
        angle -= 360;
    }
    return((angle < 90) ? 255 - fade(angle, 89) :
           (angle < 180) ? fade(angle - 90, 89) : 255);
}

int Mix_SetPanning(int channel, Uint8 left, Uint8 right)
{
    position_args *args;
    int retval = 0;
    int useful;

    if (get_channels() != 2)    /* it's a no-op; we call that successful. */
        return(1);

    SDL_LockAudio();
    args = get_position_arg(channel);
    if (args) {
        useful = (args->distance != 255) || (left != 255) || (right != 255);
        args->speaker[0] = left;
        args->speaker[1] = right;
        args->swap = 0;
        retval = set_position_effect(channel, args, useful);
    }
    SDL_UnlockAudio();
    return(retval);
}


int Mix_SetDistance(int channel, Uint8 distance)
{
    position_args *args;
    int retval = 0;
    int useful;

    if (get_channels() == 0)
        return(0);

    SDL_LockAudio();
    args = get_position_arg(channel);
    if (args) {
        useful = distance || (args->speaker[0] != 255) || (args->speaker[1] != 255);
        args->distance = 255 - distance;  /* flip it to our scale. */
        retval = set_position_effect(channel, args, useful);
    }
    SDL_UnlockAudio();
    return(retval);
}


int Mix_SetPosition(int channel, Sint16 angle, Uint8 distance)
{
    int channels = get_channels();
    position_args *args;
    int retval = 0;

    if (channels == 0)
        return(0);

    angle %= 360;  /* make angle between 0 and 359. */
    if (angle < 0)
        angle += 360;
    if (channels == 1)
        angle = 0;  /* it does not change anything */

    SDL_LockAudio();
    args = get_position_arg(channel);
    if (args) {
        args->distance = 255 - distance;  /* flip it to scale Mix_SetDistance() uses. */
        args->swap = (angle > 180);  /* exchange left and right channels */
        args->speaker[0] = amplitude(angle);
        args->speaker[1] = amplitude(angle + 180);
        retval = set_position_effect(channel, args, distance || angle);
    }
    SDL_UnlockAudio();
    return(retval);
}


/* end of effects_position.c ... */

