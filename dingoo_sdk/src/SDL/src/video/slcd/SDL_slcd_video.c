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

/* Dingoo SLCD SDL video driver implementation
 */

#include "SDL_video.h"
#include "SDL_mouse.h"
#include "../SDL_sysvideo.h"
#include "../SDL_pixels_c.h"
#include "../../events/SDL_events_c.h"

#include "SDL_slcd_video.h"
#include "SDL_slcd_events_c.h"
#include "SDL_slcd_mouse_c.h"

#include <dingoo/slcd.h>
#include <dingoo/cache.h>

#ifdef MPU_JZ4740
#include <dingoo/jz4740.h>
#endif

#define SLCDVID_DRIVER_NAME "slcd"

#ifdef MPU_JZ4740
#define EXTRA_DMA_CHANNEL 5
#define is_lcd_active() \
	((REG_LCD_CFG & LCD_CFG_LCDPIN_MASK) >> LCD_CFG_LCDPIN_BIT)

/* statics */

static uint32_t lcd_frame;
static int wait_for_dma_copy = 0;
#endif

/* Initialization/Query functions */
static int SLCD_VideoInit(_THIS, SDL_PixelFormat *vformat);
static SDL_Rect **SLCD_ListModes(_THIS, SDL_PixelFormat *format, Uint32 flags);
static SDL_Surface *SLCD_SetVideoMode(_THIS, SDL_Surface *current, int width, int height, int bpp, Uint32 flags);
static int SLCD_SetColors(_THIS, int firstcolor, int ncolors, SDL_Color *colors);
static void SLCD_VideoQuit(_THIS);

/* Hardware surface functions */
static int SLCD_AllocHWSurface(_THIS, SDL_Surface *surface);
static int SLCD_LockHWSurface(_THIS, SDL_Surface *surface);
static void SLCD_UnlockHWSurface(_THIS, SDL_Surface *surface);
static void SLCD_FreeHWSurface(_THIS, SDL_Surface *surface);
static int SLCD_FlipHWSurface(_THIS, SDL_Surface *surface);

/* etc. */
static void SLCD_UpdateRects(_THIS, int numrects, SDL_Rect *rects);

/* SLCD driver bootstrap functions */

static int SLCD_Available(void)
{
	return 1; // Always available
}

static void SLCD_DeleteDevice(SDL_VideoDevice *device)
{
	SDL_free(device->hidden);
	SDL_free(device);
}

static SDL_VideoDevice *SLCD_CreateDevice(int devindex)
{
	SDL_VideoDevice *device;
	(void)devindex;

	/* Initialize all variables that we clean on shutdown */
	device = (SDL_VideoDevice *)SDL_malloc(sizeof(SDL_VideoDevice));
	if ( device ) {
		SDL_memset(device, 0, (sizeof *device));
		device->hidden = (struct SDL_PrivateVideoData *)
				SDL_malloc((sizeof *device->hidden));
	}
	if ( (device == NULL) || (device->hidden == NULL) ) {
		SDL_OutOfMemory();
		if ( device ) {
			SDL_free(device);
		}
		return(0);
	}
	SDL_memset(device->hidden, 0, (sizeof *device->hidden));

	/* Set the function pointers */
	device->VideoInit = SLCD_VideoInit;
	device->ListModes = SLCD_ListModes;
	device->SetVideoMode = SLCD_SetVideoMode;
	device->CreateYUVOverlay = NULL;
	device->SetColors = SLCD_SetColors;
	device->UpdateRects = SLCD_UpdateRects;
	device->VideoQuit = SLCD_VideoQuit;
	device->AllocHWSurface = SLCD_AllocHWSurface;
	device->CheckHWBlit = NULL;
	device->FillHWRect = NULL;
	device->SetHWColorKey = NULL;
	device->SetHWAlpha = NULL;
	device->LockHWSurface = SLCD_LockHWSurface;
	device->UnlockHWSurface = SLCD_UnlockHWSurface;
	device->FlipHWSurface = SLCD_FlipHWSurface;
	device->FreeHWSurface = SLCD_FreeHWSurface;
	device->SetCaption = NULL;
	device->SetIcon = NULL;
	device->IconifyWindow = NULL;
	device->GrabInput = NULL;
	device->GetWMInfo = NULL;
	device->InitOSKeymap = SLCD_InitOSKeymap;
	device->PumpEvents = SLCD_PumpEvents;

	device->free = SLCD_DeleteDevice;

	return device;
}

VideoBootStrap SLCD_bootstrap = {
	SLCDVID_DRIVER_NAME, "SDL Dingoo SLCD video driver",
	SLCD_Available, SLCD_CreateDevice
};


int SLCD_VideoInit(_THIS, SDL_PixelFormat *vformat)
{
	int i;

#ifdef MPU_JZ4740
	/* get lcd memory for DMA */

	lcd_frame = ((uint32_t)(lcd_get_frame()));
#endif

	/* Initialize all variables that we clean on shutdown */
	for ( i=0; i<SDL_NUMMODES; ++i ) {
		SDL_modelist[i] = SDL_malloc(sizeof(SDL_Rect));
		SDL_modelist[i]->x = SDL_modelist[i]->y = 0;
	}

	/* Modes sorted largest to smallest */
	SDL_modelist[0]->w = 320; SDL_modelist[0]->h = 240;
	SDL_modelist[1] = NULL;

	/* Determine the screen depth */
	/* we change this during the SDL_SetVideoMode implementation... */
	vformat->BitsPerPixel = 16; // FIXME ?
	vformat->BytesPerPixel = 2;

	/* The size used by SDL_SetVideoMode(0, 0, ...), and told by SDL_GetVideoInfo() */
	this->info.current_w = 320;
	this->info.current_h = 240;

	// Clear the screen to black, but don't actually update it to the display
	// This is mostly useful for apps which does not update the whole screen,
	// better to have those parts black than still seeing the launcher...
#ifdef MPU_JZ4740
		memset(lcd_get_frame(), 0, 320 * 240 * 2);
#else
		memset(LCDGetFB(), 0, 320 * 240 * 2);
#endif

	/* We're done! */
	return(0);
}

SDL_Rect **SLCD_ListModes(_THIS, SDL_PixelFormat *format, Uint32 flags)
{
	(void)flags;

	if(format->BitsPerPixel != 16)
 		return NULL;

	/*if ( flags & SDL_FULLSCREEN ) {
		return SDL_modelist;
	} else {
		return (SDL_Rect **) -1;
	}*/
	return SDL_modelist;
}

SDL_Surface *SLCD_SetVideoMode(_THIS, SDL_Surface *current,
				int width, int height, int bpp, Uint32 flags)
{
	if (width != 320 || height != 240 || bpp != 16)
	{
		SDL_SetError("Wrong format!");
		return NULL;
	}

	/* The size never changes, so later calls keep the first buffer. It must not be freed here:
	   once swapped by SLCD_display_rects(), it is the frame buffer of the firmware. */
	if ( ! this->hidden->buffer ) {
		this->hidden->buffer = SDL_malloc(width * height * (bpp / 8));
	}
	if ( ! this->hidden->buffer ) {
		SDL_SetError("Couldn't allocate buffer for requested mode");
		return(NULL);
	}

/* 	printf("Setting mode %dx%d\n", width, height); */

	SDL_memset(this->hidden->buffer, 0, width * height * (bpp / 8));
	/* Also remove the last image of the previous mode, or it would stay around a smaller mode */
#ifdef MPU_JZ4740
	SDL_memset((void *)lcd_frame, 0, width * height * (bpp / 8));
#else
	SDL_memset(LCDGetFB(), 0, width * height * (bpp / 8));
#endif

	/* Allocate the new pixel format for the screen */
	if ( ! SDL_ReallocFormat(current, bpp, 0, 0, 0, 0) ) {
		SDL_SetError("Couldn't allocate new pixel format for requested mode");
		return(NULL);
	}

	/* Set up the new mode framebuffer */
	current->flags = flags & SDL_FULLSCREEN;
#ifdef MPU_JZ4740
	current->flags |= flags & SDL_DOUBLEBUF; /* see SLCD_FlipHWSurface() */
#endif
	this->hidden->w = current->w = width;
	this->hidden->h = current->h = height;
	current->pitch = current->w * (bpp / 8);
	current->pixels = this->hidden->buffer;
	/* We're done */
	return(current);
}

#ifdef MPU_JZ4740
static void SDLC_wait_display_done(void)
{
        if(is_lcd_active())
	{
		/* Wait for transfer terminated bit of LCD DMA */
		while(!(REG_DMAC_DCCSR(0)&DMAC_DCCSR_TT));
	}
}
#endif

/* We don't actually allow hardware surfaces other than the main one */
static int SLCD_AllocHWSurface(_THIS, SDL_Surface *surface)
{
	(void)this;
	(void)surface;
#ifdef MPU_JZ4740
	SDLC_wait_display_done();
#endif
	return(-1);
}
static void SLCD_FreeHWSurface(_THIS, SDL_Surface *surface)
{
	(void)this;
	(void)surface;
	return;
}

/* We need to wait for vertical retrace on page flipped displays */
static int SLCD_LockHWSurface(_THIS, SDL_Surface *surface)
{
	(void)this;
	(void)surface;
#ifdef MPU_JZ4740
	SDLC_wait_display_done();
#endif
	return(0);
}

static void SLCD_UnlockHWSurface(_THIS, SDL_Surface *surface)
{
	(void)this;
	(void)surface;
	return;
}

#ifdef MPU_JZ4740
static void SLCD_wait_for_dma_copy(void)
{
	if (wait_for_dma_copy)
	{
		while(!(REG_DMAC_DCCSR(EXTRA_DMA_CHANNEL)&DMAC_DCCSR_TT));
		wait_for_dma_copy = 0;
	}
}

static void SLCD_dma_copy_part(unsigned long dest, unsigned long source, int y_start, int y_size)
{
	unsigned long offset;
	unsigned long size;


	offset = 320 * 2 * y_start;
	size = 320 * 2 * y_size;

	SLCD_wait_for_dma_copy();
	/* Disable DMA channel while configuring. */
	REG_DMAC_DCCSR(EXTRA_DMA_CHANNEL)=0;

	/* DMA request source is SLCD.*/
	REG_DMAC_DRSR(EXTRA_DMA_CHANNEL)=DMAC_DRSR_RS_AUTO;

	/* Set source, target and count.*/
	REG_DMAC_DSAR(EXTRA_DMA_CHANNEL)=(source + offset)&0x1fffffff;
	REG_DMAC_DTAR(EXTRA_DMA_CHANNEL)=(dest + offset)&0x1fffffff;
	REG_DMAC_DTCR(EXTRA_DMA_CHANNEL)=size/32;

	/*
	 * Source address increment, source width 32 bit,
	 * destination width 32 bit
	 * block transfer mode, no interrupt.
	 */
	REG_DMAC_DCMD(EXTRA_DMA_CHANNEL)=DMAC_DCMD_SAI|DMAC_DCMD_SWDH_32|
	DMAC_DCMD_DWDH_32|DMAC_DCMD_DAI|DMAC_DCMD_DS_32BYTE|DMAC_DCMD_TM;

	/* No DMA descriptor used.*/
	REG_DMAC_DCCSR(EXTRA_DMA_CHANNEL)|=DMAC_DCCSR_NDES;

	/* Set enable bit to start DMA.*/
	REG_DMAC_DCCSR(EXTRA_DMA_CHANNEL)|=DMAC_DCCSR_EN;
	wait_for_dma_copy = 1;
}
#endif

/* There are two buffers: this->hidden->buffer, in which the application draws, and lcd_frame, which is sent to the
   screen. The rectangles are copied from the first one to the second one.

   If can_swap is set, a large update swaps the two buffers instead. This is much faster, but the application then
   draws on the image before last: the screen flickers if it only draws what has changed. */
static void SLCD_display_rects(_THIS, int numrects, SDL_Rect *rects, int can_swap)
{
	// Will probably crash if user provides out of boundaries rects,
	// but according to docs that's the user's responsibility to check

#ifdef MPU_JZ4740
	int lcd_active;
#endif
	int i;

	(void)can_swap; /* not used on the CC1800 */
	if (this->hidden->buffer == NULL)
		return;

#ifdef MPU_JZ4740
	lcd_active = is_lcd_active();
	
	SDLC_wait_display_done();
	
	if ((!can_swap) || (!lcd_active) || (numrects != 1) || (rects[0].w != 320) || (rects[0].h < 128))
	{
#endif
		for (i = 0; i < numrects; i++)
		{	
			int start = (rects[i].y * 320) + rects[i].x;
			int width = rects[i].w;
			int rows = rects[i].h;

#ifdef MPU_JZ4740
			uint16_t* tempDispBuff16 = (uint16_t*)lcd_frame;
#else
			uint16_t* tempDispBuff16 = (uint16_t*)LCDGetFB();
#endif

			uint16_t* tempDrawBuff16 = (uint16_t*)(this->hidden->buffer);

			tempDispBuff16 += start;
			tempDrawBuff16 += start;

			/* Whole lines follow each other in memory */
			if (width == 320)
			{
				width *= rows;
				rows = 1;
			}
			while (rows > 0)
			{
				SDL_memcpy(tempDispBuff16, tempDrawBuff16, width * 2);
				tempDispBuff16 += 320;
				tempDrawBuff16 += 320;
				rows--;
			}
		}

#ifdef MPU_JZ4740
		__dcache_writeback_all();
	}
	else
	{
		int last_line;
		uint32_t temp;

		__dcache_writeback_all();
		/* swap screen buffers */
		temp = lcd_frame;
		lcd_frame = (uint32_t)(this->hidden->buffer);
		this->screen->pixels = this->hidden->buffer = (void *)temp;
		

		if (rects[0].y > 0)
		{
			SLCD_dma_copy_part(lcd_frame, (uint32_t)(this->hidden->buffer), 0, rects[0].y);
		}
		last_line = rects[0].h  + rects[0].y;
		if (last_line < 240)
		{
			SLCD_dma_copy_part(lcd_frame, (uint32_t)(this->hidden->buffer), last_line, 240 - last_line);
		}
		SLCD_wait_for_dma_copy();
	}
		
	if(lcd_active)
	{
		/* use asynchronous DMA for displaying to LCD */

		/* Enable DMA on the SLCD.*/
		REG_SLCD_CTRL=1;

		/* Disable DMA channel while configuring. */
		REG_DMAC_DCCSR(0)=0;

		/* DMA request source is SLCD. */
		REG_DMAC_DRSR(0)=DMAC_DRSR_RS_SLCD;

		/* Set source, target and count.*/
		REG_DMAC_DSAR(0)=lcd_frame & 0x01ffffff;
		REG_DMAC_DTAR(0)=SLCD_FIFO&0x1fffffff;
		REG_DMAC_DTCR(0)=320*240*2/16;

		/*
		 * Source address increment, source width 32 bit,
		 * destination width 16 bit, data unit size 16 bytes,
		 * block transfer mode, no interrupt.
		 */
		REG_DMAC_DCMD(0)=DMAC_DCMD_SAI|DMAC_DCMD_SWDH_32|
		DMAC_DCMD_DWDH_16|DMAC_DCMD_DS_16BYTE|DMAC_DCMD_TM;
	
		/* No DMA descriptor used.*/
		REG_DMAC_DCCSR(0)|=DMAC_DCCSR_NDES;
	
		/* Set enable bit to start DMA.*/
		REG_DMAC_DCCSR(0)|=DMAC_DCCSR_EN;

		/* No need to wait for the end of the transfer: the application draws in the other buffer,
		   and the next call waits before it changes this one. */
	}
	else
	{
		/* use standard function for output via VIDEO OUT */
		lcd_set_frame();
	}
#endif

#ifdef MPU_CC1800
	FlushDCache();
	LCDFlushFB();
#endif
}

static void SLCD_UpdateRects(_THIS, int numrects, SDL_Rect *rects)
{
	/* With a shadow surface (8, 24 or 32 bits per pixel), the application does not see that buffers are swapped */
	SLCD_display_rects(this, numrects, rects, this->shadow != NULL);
}

/* SDL_Flip(), if the application asked for SDL_DOUBLEBUF: it must then redraw the entire screen on every update
   (see SDL_SetVideoMode() in SDL_video.h) */
static int SLCD_FlipHWSurface(_THIS, SDL_Surface *surface)
{
	SDL_Rect rect;

	/* A smaller mode is in the middle of the screen */
	rect.x = this->offset_x;
	rect.y = this->offset_y;
	rect.w = surface->w;
	rect.h = surface->h;
	SLCD_display_rects(this, 1, &rect, 1);
	return(0);
}

int SLCD_SetColors(_THIS, int firstcolor, int ncolors, SDL_Color *colors)
{
	(void)this;
	(void)firstcolor;
	(void)ncolors;
	(void)colors;
	/* do nothing of note. */
	return(1);
}

/* Note:  If we are terminated, this could be called in the middle of
   another SDL video routine -- notably UpdateRects.
*/
void SLCD_VideoQuit(_THIS)
{
	int i;
	uint32_t lcd_initial_frame;

	/* Free video mode lists */
	for ( i=0; i<SDL_NUMMODES; ++i ) {
		if ( SDL_modelist[i] != NULL ) {
			SDL_free(SDL_modelist[i]);
			SDL_modelist[i] = NULL;
		}
	}

#ifdef MPU_JZ4740
	lcd_initial_frame = (uint32_t)lcd_get_frame();

	if (lcd_initial_frame == lcd_frame)
	{
		if (this->screen->pixels != NULL)
		{
			SDL_free(this->screen->pixels);
		}
	}
	else
	{
		if ((void *)lcd_frame != NULL)
		{
			SDL_free((void *)lcd_frame);
		}
	}
	this->screen->pixels = NULL;
	SDLC_wait_display_done();
	REG_DMAC_DSAR(0)= lcd_initial_frame & 0x01ffffff;
	/* disable extra dma channel */
	REG_DMAC_DCCSR(EXTRA_DMA_CHANNEL)=0;
	lcd_set_frame();
#else
	if (this->screen->pixels != NULL)
	{
		SDL_free(this->screen->pixels);
		this->screen->pixels = NULL;
	}
#endif
}
