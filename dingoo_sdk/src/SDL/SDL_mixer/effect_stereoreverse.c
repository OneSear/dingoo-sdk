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

/* $Id: effect_stereoreverse.c 4211 2008-12-08 00:27:32Z slouken $ */

#include <stdio.h>
#include <stdlib.h>

#include "SDL.h"
#include "SDL_mixer.h"

#define __MIX_INTERNAL_EFFECT__
#include "effects_internal.h"

/* profile code:
    #include <sys/time.h>
    #include <unistd.h>
    struct timeval tv1;
    struct timeval tv2;
    
    gettimeofday(&tv1, NULL);

        ... do your thing here ...

    gettimeofday(&tv2, NULL);
    printf("%ld\n", tv2.tv_usec - tv1.tv_usec);
*/



/*
 * Stereo reversal effect...this one's pretty straightforward...
 */

static void _Eff_reversestereo16(int chan, void *stream, int len, void *udata)
{
    /* 16 bits * 2 channels. */
    Uint32 *ptr = (Uint32 *) stream;

    for (; len >= (int) sizeof (Uint32); len -= sizeof (Uint32), ptr++) {
        *ptr = (*ptr >> 16) | (*ptr << 16);
    }
}


int Mix_SetReverseStereo(int channel, int flip)
{
    int channels = 0;

    Mix_QuerySpec(NULL, NULL, &channels);

    if (channels == 2) {    /* the console always plays 16 bits */
        if (!flip) {
            return(Mix_UnregisterEffect(channel, _Eff_reversestereo16));
        } else {
            return(Mix_RegisterEffect(channel, _Eff_reversestereo16, NULL, NULL));
        }
    }

    return(1);
}


/* end of effect_stereoreverse.c ... */

