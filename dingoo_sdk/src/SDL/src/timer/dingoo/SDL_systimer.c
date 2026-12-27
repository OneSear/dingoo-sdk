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

/* _ticks_get() counts in hundredths of a second. There is no floating point unit, so stay with integers. */
static uint32_t current_ms(void)
{
	uint32_t fraction;
	uint32_t ticks = _ticks_get(&fraction);
	return ticks * 10 + (uint32_t)(((uint64_t)fraction * 10) >> 32);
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

/* Sleeps for some ticks of the system. There is no thread for the timers: they run here and in SDL_PumpEvents() */
static void wait_ticks(uint32_t ticks)
{
	while (SDL_timer_running && ticks > 1)
	{
		OSTimeDly(1);
		SDL_ThreadedTimerCheck();
		ticks--;
	}
	OSTimeDly(ticks);
	if (SDL_timer_running)
	{
		SDL_ThreadedTimerCheck();
	}
}

void SDL_Delay(Uint32 ms)
{
	/* Times in hundredths of a second, with 32 bits after the point */
	uint32_t fraction, ticks = _ticks_get(&fraction);
	int64_t left = (int64_t)(((uint64_t)ms << 32) / 10);
	uint64_t end = (((uint64_t)ticks << 32) | fraction) + left;

	if (SDL_timer_running)
	{
		SDL_ThreadedTimerCheck();
	}
	while (left > 0)
	{
		uint32_t whole, parts;
		int more;

		/* The system can only sleep until one of its ticks: OSTimeDly() ends with the last one it is given, and the first
		   one is already on its way. The rest is waited awake, on the clock. A tick lasts 1025 / 1024 hundredths of a
		   second: the time left is counted in 1024ths of a hundredth. */
		whole = (uint32_t)(left >> 32);
		more = whole >= 60000;
		parts = more ? 0 : (uint32_t)(left >> 22);
		ticks = more ? 59000 : parts / 1025;
#ifdef MPU_JZ4740
		if (!_ticks_fine() && !more)
		{
			/* Without the timer, the clock only moves with the ticks, and nothing tells how much of the current one is
			   left: one more, so that the delay is never too short, then the loop of the firmware for the rest */
			if (ticks > 0)
			{
				wait_ticks(ticks + 1);
			}
			if (parts % 1025 > 0)
			{
				delay_ms((parts % 1025 * 10 + 1023) / 1024);
			}
			break;
		}
#endif
		if (ticks > 0)
		{
			wait_ticks(SDL_timer_running ? 1 : ticks);
		}
		ticks = _ticks_get(&fraction);
		left = (int64_t)(end - (((uint64_t)ticks << 32) | fraction));
	}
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
