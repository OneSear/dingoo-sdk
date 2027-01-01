#ifndef __sml_display_h__
#define __sml_display_h__

#ifdef __cplusplus
extern "C"
{
#endif

/*!
	\file display.h
	\brief Defines flags and functions to manage the LCD display.

	An emulator whose console has a palette should not make RGB565 pixels by itself. It gives its pixels of 8 bits as they are, with
	DISPLAY_FORMAT_CLUT8 and this palette in RGB565: display_flip() and display_lines() find the colors while they copy the image or
	change its size, which takes no longer than with RGB565 pixels. Measured on 16 games, it spares 5% of the processor to an emulator
	of Game Boy, 10% to those of NES, Master System and Game Gear, and 17% to one of Mega Drive, at 60 images per second.

	When some of the 8 bits are not for the color, such as a priority, the palette repeats its colors for each of their values. When a
	color changes in the middle of an image, see display_palette_update().
*/
#include <stdbool.h>
#include <stdint.h>

#define DISPLAY_FORMAT_NONE     0 /*!< Native display format */
#define DISPLAY_FORMAT_GRAY4    1 /*!< 4-bit grayscale */
#define DISPLAY_FORMAT_GRAY8    2 /*!< 8-bit grayscale */
#define DISPLAY_FORMAT_CLUT4    3 /*!< 4-bit color look-up table */
#define DISPLAY_FORMAT_CLUT8    4 /*!< 8-bit color look-up table */
#define DISPLAY_FORMAT_RGB332   5 /*!< 8 bpp, 3 in red, 3 in green, and 2 in blue */
#define DISPLAY_FORMAT_RGB565   6 /*!< 16 bpp, 5 in red, 6 in green, and 5 in blue */
#define DISPLAY_FORMAT_RGB888   7 /*!< 24 bpp, 8 in red, 8 in green, and 8 in blue */
#define DISPLAY_FORMAT_RGBA2222 8 /*!< 8 bpp, 2 in red, 2 in green, and 2 in blue, ignore 2 bits */
#define DISPLAY_FORMAT_RGBA5551 9 /*!< 16 bpp, 5 in red, 5 in green, and 5 in blue, ignore one bit */
#define DISPLAY_FORMAT_RGBA4444 10 /*!< 16 bpp, 4 in red, 4 in green, and 4 in blue, ignore 4 bits */ 
#define DISPLAY_FORMAT_RGBA8888 11 /*!< 32 bpp, 8 in red, 8 in green, and 8 in blue, ignore 8 bits */ 
#define DISPLAY_FORMAT_ABGR1555 12 /*!< 16 bpp, ignore one bit, 5 in blue, 5 in green, and 5 in red: the pixels that a PlayStation has in its video memory. White has no lowest bit in green: it is 0xFFDF in RGB565 */
#define DISPLAY_FORMAT_LAST     DISPLAY_FORMAT_ABGR1555 /*!< last of these formats */

#define DISPLAY_HFLIP          (1 << 4) /*!< Flip the display horizontally */
#define DISPLAY_VFLIP          (1 << 5) /*!< Flip the display vertically */
#define DISPLAY_ROTATE         (1 << 6) /*!< Rotate the display by 90 degrees clockwise, before it is flipped. The image is then up to 240 pixels wide and 320 pixels high */
#define DISPLAY_STRETCH        (1 << 7) /*!< Stretch the display to the size of the screen, or to the one of DISPLAY_SIZE(). Without this flag, a smaller display is centered on a black screen. A RGB565 or 8-bit display that is 256 pixels wide is stretched nearly as fast as it would be copied, if it is neither flipped nor rotated: see scale.h */
#define DISPLAY_FILTER_NEAREST (0 << 8) /*!< Resize the display using nearest-neighbor algorithm (usually ugly but fast) */
#define DISPLAY_FILTER_LINEAR  (1 << 8) /*!< Resize the display using linear algorithm (usually nice but slower). A display that is 160, 240, 256, 288, 304, 320, 336, 352, 368, 384, 448, 512 or 640 pixels wide, as those of the emulators, is smoothed by the functions of scale.h instead when it is neither flipped nor rotated. Their fixed weights make them 2 to 4 times as fast: an image that is wider than the screen is even shown sooner than without this flag. This is for the widths that scale.h lists, on the whole screen or on the area that DISPLAY_SIZE() gives, whose height has to be between half and twice the one of the display. An image of 8 bits (GRAY8, CLUT8, RGB332 or RGBA2222) is smoothed right from its colors, for which such displays share 1.5 to 4.5 KB of memory. The halves of two colors are then rounded apart: they may be one level darker than those of a RGB565 image */
#define DISPLAY_BUFFER_STATIC  (1 << 9) /*!< The buffer was given by the application, so it won't be freed from memory when the display is freed. display_create() sets this flag itself */
#define DISPLAY_PALETTE_STATIC (1 << 10) /*!< Use a preallocated palette, so it won't be freed from memory when the display is freed */
#define DISPLAY_DIRECT         (1 << 11) /*!< Draw straight into the memory of the screen, which spares display_flip() a copy. Each call to display_flip() changes the address of the buffer (gfx_render_target_swap() takes care of it) and leaves an older image there: draw the whole screen again for each frame. Only for a 320x240 RGB565 display that is not flipped nor rotated, without a buffer of your own */
#define DISPLAY_KEEP_HEIGHT    (1 << 12) /*!< With DISPLAY_STRETCH, only stretch the width of the display: its lines are shown as they are, centered between two black bands, which suits the 224 lines of many emulators. Its height must fit on the screen. What is black around the image is drawn once and not for each image, until display_flip() shows something else or a display is created or deleted: a program that also writes into the memory of the screen by itself has to clear it */
#define DISPLAY_LINES          (1 << 13) /*!< The display has no image in memory: the program gives its lines to display_lines() instead, some at a time, as soon as they are drawn. It spares the memory of the image, and time when it is 320 pixels wide. What is black around the image is drawn once, as with DISPLAY_KEEP_HEIGHT */

/*! Stretch the display to an area of the screen, in its middle, instead of the whole screen: this is DISPLAY_STRETCH with a
	size. For instance, DISPLAY_SIZE(240, 216) keeps the shape of the 160x144 pixels of a Game Boy, and DISPLAY_SIZE(320, 213)
	the one of the 240x160 pixels of a Game Boy Advance. DISPLAY_SIZE(192, 240) shows upright an arcade game whose screen is
	vertical, 224x288, 224x256 or 240x320 pixels, which is quick with DISPLAY_FILTER_LINEAR: with DISPLAY_ROTATE, it is larger but
	the console has to be turned. With the size of the display itself, it is only centered. The rest of the screen is black, and
	is drawn once and not for each image, as with DISPLAY_KEEP_HEIGHT.
	\param inWidth width of this area, a multiple of 16 from 16 to 320
	\param inHeight height of this area, from 1 to 240. For a display that is rotated, it has to be a multiple of 16 too
*/
#define DISPLAY_SIZE(inWidth, inHeight) (DISPLAY_STRETCH | ((((uint32_t)(inWidth) >> 1) & 0xFF) << 16) | (((uint32_t)(inHeight) & 0xFF) << 24))
#define _DISPLAY_SIZE_MASK              0xFFFF0000
#define _DISPLAY_SIZE_WIDTH(inFlags)    (((inFlags) >> 15) & 0x1FE)
#define _DISPLAY_SIZE_HEIGHT(inFlags)   ((inFlags) >> 24)

/*! Stores information about the display.
*/
typedef struct {
	uint16_t width; /*!< width of the display */
	uint16_t height; /*!< height of the display */
	uint16_t stride; /*!< the number of pixels between one scan line and the next scan line in that block of memory */
	uint32_t flags; /*!< formatting flags to apply to this display */
	void*    buffer; /*!< the location of the display buffer. With DISPLAY_LINES, it is not for the program */
	void*    palette; /*!< the location of the palette buffer */
} display;

/*! Creates a display with the specified attributes.
	Displays that are rotated, or stretched with DISPLAY_FILTER_LINEAR, share 14 KB of memory, freed with the last of them.
	Those that the functions of scale.h smooth do not need it (see DISPLAY_FILTER_LINEAR).
	\param inWidth the width of the display
	\param inHeight the height of the dislpay
	\param inStride the number of pixels between one scan line and the next scan line in that block of memory, 0 for the width
	\param inFlags flags to apply to the display
	\param inBuffer the address of the display buffer to use, NULL to allocate one filled with zeros. Always NULL with DISPLAY_LINES
	\param inPalette the address of the pallete to use
	\return a configured display, or NULL if these attributes are not possible or there is not enough memory
*/
extern display* display_create(uint16_t inWidth, uint16_t inHeight, uint16_t inStride, uint32_t inFlags, void* inBuffer, void* inPalette);

/*! display_create() brings the functions of scale.h into the program, 42 KB, for display_flip() and display_lines(). When the compiler
	sees that inFlags has none of DISPLAY_STRETCH, DISPLAY_SIZE() and DISPLAY_LINES, it calls this function instead: it does the
	same thing, and leaves them out.

	A program where no display has these flags from the start, but which sets them afterwards or makes its displays by itself, still
	shows its images, but takes two to five times longer. To have the functions of scale.h, it only has to write
	(display_create)(...) once, with its name between parentheses.
*/
extern display* _display_create_plain(uint16_t inWidth, uint16_t inHeight, uint16_t inStride, uint32_t inFlags, void* inBuffer, void* inPalette);
#define display_create(inWidth, inHeight, inStride, inFlags, inBuffer, inPalette) \
	((__builtin_constant_p(inFlags) && (((inFlags) & (DISPLAY_STRETCH | DISPLAY_LINES)) == 0)) ? _display_create_plain : display_create) \
		((inWidth), (inHeight), (inStride), (inFlags), (inBuffer), (inPalette))

/*! Creates a display with Dingoo defaults: 320x240 screen and RGB565 (16-bit color).
	\return a default configured display
*/
extern display* display_create_fastest();

/*! Frees the specified display from memory.
	\param inDisplay the display to remove from memory (does not free the display buffer or palette if they are set to static)
*/
extern void     display_delete(display* inDisplay);

/*! Blanks the specified display with black.
	\param inDisplay the display to flush with black
*/
extern void     display_clear(display* inDisplay);

/*! Prints the specified display to the LCD for viewing.
	\param inDisplay the display to display
	\return the address of the buffer for the next image, or NULL if nothing could be displayed. With DISPLAY_LINES, this address is
	not for the program
*/
extern void*    display_flip(display* inDisplay);

/*! Gives some lines of an image to a display that was created with DISPLAY_LINES, then display_flip() shows the image. Their size is
	changed at once, and they go straight to the memory of the screen: the program needs no memory for the whole image, which is 45 to
	150 KB.

	It may save time too, since these lines are still in the cache: a whole image has to be written to memory, then read again. An
	image that is 320 pixels wide only has to be copied: it takes a third to a half of the time, which spares 3 to 5% of the processor
	to a Mega Drive emulator, at 60 images per second. The pixels of a narrower one are computed while the memory reads the next ones,
	and there is little left to spare: 1% with a Game Boy emulator, nothing with those of a Master System and of a Game Boy Advance.

	Giving 4 to 8 lines at a time is best. The more lines, the less room for the data of the program in the cache, and the fewer
	lines, the more often its code leaves the cache for the one of this function, and comes back.

	A display that is flipped or rotated, or smoothed without the functions of scale.h (see DISPLAY_FILTER_LINEAR), is kept in memory
	until display_flip() shows it: the program does the same thing, but nothing is saved.

	This function also shows an image whose lines are not a whole number of pixels apart, if they are given one by one: the movies of a
	PlayStation are pixels of 24 bits (DISPLAY_FORMAT_RGB888) in lines of 2048 bytes.

	There is only one memory for the screen, and display_flip() returns while the screen is still reading it, for 5 to 10 ms: an
	emulator that waits for the time of the next image should do so after display_flip(), before it draws the first lines.
	\code
	display* screen = display_create(320, 224, 0, (DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR | DISPLAY_LINES), NULL, NULL);
	static uint16_t lines[8 * 320];
	for(y = 0; y < 224; y++) {
		draw_line(y, &lines[(y % 8) * 320]);
		if((y % 8) == 7)
			display_lines(screen, (y - 7), 8, lines);
	}
	display_flip(screen);
	\endcode
	\param inDisplay the display
	\param inLine number of the first of these lines, 0 being the top one. Lines come from the top to the bottom. Those that are left
	out keep what the screen had there. The program may go back, for some lines or for a new image: lines that are given again take the
	place of the former ones, but an image that is smoothed and higher than its place on the screen has to be given again from line 0,
	since some of its lines are mixed with the one before them
	\param inCount number of lines
	\param inPixels pixels of these lines, in the format of the display, as many pixels apart as the stride given to display_create().
	They can be anywhere, and are not needed afterwards
*/
extern void     display_lines(display* inDisplay, uint32_t inLine, uint32_t inCount, const void* inPixels);

/*! Tells that the program has changed the palette of a display since it gave the first line of an image to display_lines(). The next
	lines will have the new colors, while those already given keep theirs. Between two images, there is no need to call it.

	Many games change a color while the screen of the console draws the image. The emulator gives the lines it has drawn so far to
	display_lines(), changes the palette, then calls this function. It takes about 750 cycles. When the image is smoothed, it takes
	1,200 to 1,900 cycles, and 60 to 130 more for each color that has changed: a game may do it several times for each image.
	\param inDisplay the display, whose format is DISPLAY_FORMAT_CLUT8
*/
extern void     display_palette_update(display* inDisplay);

// TODO - Support non-native palette formats.

#ifdef __cplusplus
}
#endif

#endif
