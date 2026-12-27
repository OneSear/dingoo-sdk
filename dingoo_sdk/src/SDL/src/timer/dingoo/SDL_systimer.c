/*
    SDL - Simple DirectMedia Layer
    Copyright (C) 1997-2009 Sam Lantinga

    This library is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

    This library is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
    Lesser General Public License for more details.

    You should have received a copy of the GNU Lesser General Public
    License along with this library; if not, write to the Free Software
    Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA

    Sam Lantinga
    slouken@libsdl.org
*/

#include "SDL_config.h"

#ifdef SDL_TIMER_DINGOO

#include <dingoo/ucos2.h>
#include <dingoo/time.h>

#include "SDL_thread.h"
#include "SDL_timer.h"
#include "../SDL_timer_c.h"

static uint32_t start;

/* A tick lasts 10.01 ms. There is no floating point unit, so stay with integers. */
static uint32_t current_ms(void)
{
	uint32_t fraction;
	uint32_t ticks = _ticks_get(&fraction);
	return ticks * 10 + ticks / 100 + (uint32_t)(((uint64_t)fraction * 10) >> 32);
}

void SDL_StartTicks(void)
{
	/* Set first ticks value. */
	start = current_ms();
}

Uint32 SDL_GetTicks(void)
{
	return(current_ms() - start);
}

void SDL_Delay(Uint32 ms)
{
	Uint32 begin = SDL_GetTicks(), left = ms;

	/* There is no thread for the timers: they run here and in SDL_PumpEvents() */
	if (SDL_timer_running)
	{
		SDL_ThreadedTimerCheck();
	}
	while (left >= 10)
	{
		Uint32 ticks = left / 1001 * 100 + left % 1001 * 100 / 1001, passed;
		if (SDL_timer_running || ticks < 1)
		{
			ticks = 1;
		}
		/* This may last up to one tick less, as it began in the middle of a tick: look at the clock again */
		OSTimeDly(ticks < 65535 ? ticks : 65535);
		if (SDL_timer_running)
		{
			SDL_ThreadedTimerCheck();
		}
		passed = SDL_GetTicks() - begin;
		left = passed < ms ? ms - passed : 0;
	}
#ifdef MPU_JZ4740
	if (left > 0)
	{
		delay_ms(left);
	}
#endif
}

/* This is only called if the event thread is not running */
int SDL_SYS_TimerInit(void)
{
	return(SDL_SetTimerThreaded(1));
}

void SDL_SYS_TimerQuit(void)
{
}

int SDL_SYS_StartTimer(void)
{
	SDL_SetError("You must call SDL_Init(SDL_INIT_TIMER) first");
	return -1;
}

void SDL_SYS_StopTimer(void)
{
}

#endif
