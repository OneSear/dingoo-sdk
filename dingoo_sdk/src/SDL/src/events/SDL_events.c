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

/* General event handling code for SDL */

#include <dingoo/ucos2.h>

#include "SDL.h"
#include "SDL_syswm.h"
#include "SDL_sysevents.h"
#include "SDL_events_c.h"
#include "../timer/SDL_timer_c.h"
#if !SDL_JOYSTICK_DISABLED
#include "../joystick/SDL_joystick_c.h"
#endif

/* Public data -- the event filter */
SDL_EventFilter SDL_EventOK = NULL;
Uint8 SDL_ProcessEvents[SDL_NUMEVENTS];
static Uint32 SDL_eventstate = 0;

/* Private data -- event queue
   The sound callback of an application, which runs in another task, may call
   SDL_PushEvent() at any time: the queue only changes with the interrupts off. */
#define MAXEVENTS	128
#define MAXWMMSGS	8
#define NEXT(spot)	(((spot)+1)%MAXEVENTS)
#define PREVIOUS(spot)	(((spot)+MAXEVENTS-1)%MAXEVENTS)
static struct {
	int active;
	unsigned int head;
	unsigned int tail;
	SDL_Event event[MAXEVENTS];
	int wmmsg_next;
	struct SDL_SysWMmsg wmmsg[MAXWMMSGS];
} SDL_EventQ;

/* Public functions */

void SDL_StopEventLoop(void)
{
	SDL_EventQ.active = 0;

	/* Shutdown event handlers */
	SDL_AppActiveQuit();
	SDL_KeyboardQuit();
	SDL_MouseQuit();
	SDL_QuitQuit();

	/* Clean out EventQ */
	SDL_EventQ.head = 0;
	SDL_EventQ.tail = 0;
	SDL_EventQ.wmmsg_next = 0;
}

/* This function (and associated calls) may be called more than once */
int SDL_StartEventLoop(Uint32 flags)
{
	int retcode;

	/* Clean out the event queue */
	SDL_StopEventLoop();

	/* No filter to start with, process most event types */
	SDL_EventOK = NULL;
	SDL_memset(SDL_ProcessEvents,SDL_ENABLE,sizeof(SDL_ProcessEvents));
	SDL_eventstate = ~0;
	/* It's not save to call SDL_EventState() yet */
	SDL_eventstate &= ~(0x00000001 << SDL_SYSWMEVENT);
	SDL_ProcessEvents[SDL_SYSWMEVENT] = SDL_IGNORE;

	/* Initialize event handlers */
	retcode = 0;
	retcode += SDL_AppActiveInit();
	retcode += SDL_KeyboardInit();
	retcode += SDL_MouseInit();
	retcode += SDL_QuitInit();
	if ( retcode < 0 ) {
		/* We don't expect them to fail, but... */
		return(-1);
	}

	/* The events come from SDL_PumpEvents(): SDL has no threads here */
	if ( flags&SDL_INIT_EVENTTHREAD ) {
		SDL_StopEventLoop();
		SDL_SetError("SDL not configured with thread support");
		return(-1);
	}
	SDL_EventQ.active = 1;
	return(0);
}


/* Add an event to the event queue -- called with the queue locked */
static int SDL_AddEvent(SDL_Event *event)
{
	unsigned int tail = NEXT(SDL_EventQ.tail);
	SDL_Event *added = &SDL_EventQ.event[SDL_EventQ.tail];

	if ( tail == SDL_EventQ.head ) {
		/* Overflow, drop event */
		return(0);
	}
	*added = *event;
	if (event->type == SDL_SYSWMEVENT) {
		/* Note that it's possible to lose an event */
		int next = SDL_EventQ.wmmsg_next;
		SDL_EventQ.wmmsg[next] = *event->syswm.msg;
		added->syswm.msg = &SDL_EventQ.wmmsg[next];
		SDL_EventQ.wmmsg_next = (next+1)%MAXWMMSGS;
	}
	SDL_EventQ.tail = tail;
	return(1);
}

/* Give the first events of the queue that fit the mask, and take them out of it
   if they are not only looked at -- called with the queue locked */
static int SDL_FindEvents(SDL_Event *events, int numevents, int taken, Uint32 mask)
{
	const Uint8 TAKEN = 0xFF;	/* not the type of any event */
	unsigned int spot = SDL_EventQ.head;
	unsigned int head;
	int used = 0;

	while ( (used < numevents) && (spot != SDL_EventQ.tail) ) {
		SDL_Event *event = &SDL_EventQ.event[spot];
		if ( mask & SDL_EVENTMASK(event->type) ) {
			events[used++] = *event;
			if ( taken ) {
				event->type = TAKEN;
			}
		}
		spot = NEXT(spot);
	}
	if ( taken && used ) {
		/* The ones which were skipped, if any, close the gaps */
		head = spot;
		while ( spot != SDL_EventQ.head ) {
			spot = PREVIOUS(spot);
			if ( SDL_EventQ.event[spot].type != TAKEN ) {
				head = PREVIOUS(head);
				SDL_EventQ.event[head] = SDL_EventQ.event[spot];
			}
		}
		SDL_EventQ.head = head;
	}
	return(used);
}

/* Lock the event queue, take a peep at it, and unlock it */
int SDL_PeepEvents(SDL_Event *events, int numevents, SDL_eventaction action,
								Uint32 mask)
{
	SDL_Event tmpevent;
	uint32_t status;
	int i, used;

	/* Don't look after we've quit */
	if ( ! SDL_EventQ.active ) {
		return(-1);
	}
	if ( action == SDL_ADDEVENT ) {
		used = 0;
		for ( i=0; i<numevents; ++i ) {
			status = OSCPUSaveSR();
			used += SDL_AddEvent(&events[i]);
			OSCPURestoreSR(status);
		}
		return(used);
	}
	/* If 'events' is NULL, just see if they exist */
	if ( events == NULL ) {
		action = SDL_PEEKEVENT;
		numevents = 1;
		events = &tmpevent;
	}
	status = OSCPUSaveSR();
	used = SDL_FindEvents(events, numevents, (action == SDL_GETEVENT), mask);
	OSCPURestoreSR(status);
	return(used);
}

/* Run the system dependent event loops */
void SDL_PumpEvents(void)
{
	SDL_VideoDevice *video = current_video;
	SDL_VideoDevice *this  = current_video;

	/* Get events from the video subsystem */
	if ( video ) {
		video->PumpEvents(this);
	}

	/* Queue pending key-repeat events */
	SDL_CheckKeyRepeat();

#if !SDL_JOYSTICK_DISABLED
	/* Check for joystick state change */
	if ( SDL_numjoysticks && (SDL_eventstate & SDL_JOYEVENTMASK) ) {
		SDL_JoystickUpdate();
	}
#endif
	if ( SDL_timer_running ) {
		SDL_ThreadedTimerCheck();
	}
}

/* Public functions */

int SDL_PollEvent (SDL_Event *event)
{
	SDL_PumpEvents();

	/* We can't return -1, just return 0 (no event) on error */
	if ( SDL_PeepEvents(event, 1, SDL_GETEVENT, SDL_ALLEVENTS) <= 0 )
		return 0;
	return 1;
}

int SDL_WaitEvent (SDL_Event *event)
{
	while ( 1 ) {
		SDL_PumpEvents();
		switch(SDL_PeepEvents(event, 1, SDL_GETEVENT, SDL_ALLEVENTS)) {
		    case -1: return 0;
		    case 1: return 1;
		    case 0: SDL_Delay(10);
		}
	}
}

int SDL_PushEvent(SDL_Event *event)
{
	if ( SDL_PeepEvents(event, 1, SDL_ADDEVENT, 0) <= 0 )
		return -1;
	return 0;
}

void SDL_SetEventFilter (SDL_EventFilter filter)
{
	SDL_Event bitbucket;

	/* Set filter and discard pending events */
	SDL_EventOK = filter;
	while ( SDL_PollEvent(&bitbucket) > 0 )
		;
}

SDL_EventFilter SDL_GetEventFilter(void)
{
	return(SDL_EventOK);
}

Uint8 SDL_EventState (Uint8 type, int state)
{
	SDL_Event bitbucket;
	Uint8 current_state;

	/* If SDL_ALLEVENTS was specified... */
	if ( type == 0xFF ) {
		current_state = SDL_IGNORE;
		for ( type=0; type<SDL_NUMEVENTS; ++type ) {
			if ( SDL_ProcessEvents[type] != SDL_IGNORE ) {
				current_state = SDL_ENABLE;
			}
			SDL_ProcessEvents[type] = state;
			if ( state == SDL_ENABLE ) {
				SDL_eventstate |= (0x00000001 << (type));
			} else {
				SDL_eventstate &= ~(0x00000001 << (type));
			}
		}
		while ( SDL_PollEvent(&bitbucket) > 0 )
			;
		return(current_state);
	}

	/* Just set the state for one event type */
	current_state = SDL_ProcessEvents[type];
	switch (state) {
		case SDL_IGNORE:
		case SDL_ENABLE:
			/* Set state and discard pending events */
			SDL_ProcessEvents[type] = state;
			if ( state == SDL_ENABLE ) {
				SDL_eventstate |= (0x00000001 << (type));
			} else {
				SDL_eventstate &= ~(0x00000001 << (type));
			}
			while ( SDL_PollEvent(&bitbucket) > 0 )
				;
			break;
		default:
			/* Querying state? */
			break;
	}
	return(current_state);
}

/* This is a generic event handler.
 */
int SDL_PrivateSysWMEvent(SDL_SysWMmsg *message)
{
	int posted;

	posted = 0;
	if ( SDL_ProcessEvents[SDL_SYSWMEVENT] == SDL_ENABLE ) {
		SDL_Event event;
		SDL_memset(&event, 0, sizeof(event));
		event.type = SDL_SYSWMEVENT;
		event.syswm.msg = message;
		if ( (SDL_EventOK == NULL) || (*SDL_EventOK)(&event) ) {
			posted = 1;
			SDL_PushEvent(&event);
		}
	}
	/* Update internal event state */
	return(posted);
}
