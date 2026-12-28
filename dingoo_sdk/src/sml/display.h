#ifndef __sml_display_h__
#define __sml_display_h__

#ifdef __cplusplus
extern "C"
{
#endif

/*!
	\file display.h
	\brief Defines flags and functions to manage the LCD display.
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
#define DISPLAY_FORMAT_LAST     DISPLAY_FORMAT_RGBA8888 /*!< use RGBA8888 format */

#define DISPLAY_HFLIP          (1 << 4) /*!< Flip the display horizontally */
#define DISPLAY_VFLIP          (1 << 5) /*!< Flip the display vertically */
#define DISPLAY_ROTATE         (1 << 6) /*!< Rotate the display by 90 degrees clockwise, before it is flipped. The image is then up to 240 pixels wide and 320 pixels high */
#define DISPLAY_STRETCH        (1 << 7) /*!< Stretch the display to the size of the screen. Without this flag, a smaller display is centered on a black screen. A RGB565 or 8-bit display that is 256 pixels wide, as many emulators need, is stretched nearly as fast as it would be copied, if it is neither flipped nor rotated: see scale.h */
#define DISPLAY_FILTER_NEAREST (0 << 8) /*!< Resize the display using nearest-neighbor algorithm (usually ugly but fast) */
#define DISPLAY_FILTER_LINEAR  (1 << 8) /*!< Resize the display using linear algorithm (usually nice but slower). A display that is 256 pixels wide, neither flipped nor rotated, is smoothed by scale_256_linear() instead, whose fixed weights make it several times as fast (see scale.h): from 120 to 240 pixels high, or up to 240 with DISPLAY_KEEP_HEIGHT */
#define DISPLAY_BUFFER_STATIC  (1 << 9) /*!< The buffer was given by the application, so it won't be freed from memory when the display is freed. display_create() sets this flag itself */
#define DISPLAY_PALETTE_STATIC (1 << 10) /*!< Use a preallocated palette, so it won't be freed from memory when the display is freed */
#define DISPLAY_DIRECT         (1 << 11) /*!< Draw straight into the memory of the screen, which spares display_flip() a copy. Each call to display_flip() changes the address of the buffer (gfx_render_target_swap() takes care of it) and leaves an older image there: draw the whole screen again for each frame. Only for a 320x240 RGB565 display that is not flipped nor rotated, without a buffer of your own */
#define DISPLAY_KEEP_HEIGHT    (1 << 12) /*!< With DISPLAY_STRETCH, only stretch the width of the display: its lines are shown as they are, centered between two black bands, which suits the 224 lines of many emulators. Its height must fit on the screen. Unless the display is rotated, the bands are drawn once and not for each image, until display_flip() shows something else or a display is created or deleted: a program that also writes into the memory of the screen by itself has to clear them */

/*! Stores information about the display.
*/
typedef struct {
	uint16_t width; /*!< width of the display */
	uint16_t height; /*!< height of the display */
	uint16_t stride; /*!< the number of pixels between one scan line and the next scan line in that block of memory */
	uint32_t flags; /*!< formatting flags to apply to this display */
	void*    buffer; /*!< the location of the display buffer */
	void*    palette; /*!< the location of the palette buffer */
} display;

/*! Creates a display with the specified attributes.
	Displays that are rotated, or stretched with DISPLAY_FILTER_LINEAR, share 14 KB of memory, freed with the last of them.
	Those that scale_256_linear() smoothes do not need it (see DISPLAY_FILTER_LINEAR).
	\param inWidth the width of the display
	\param inHeight the height of the dislpay
	\param inStride the number of pixels between one scan line and the next scan line in that block of memory, 0 for the width
	\param inFlags flags to apply to the display
	\param inBuffer the address of the display buffer to use, NULL to allocate one filled with zeros
	\param inPalette the address of the pallete to use
	\return a configured display
*/
extern display* display_create(uint16_t inWidth, uint16_t inHeight, uint16_t inStride, uint32_t inFlags, void* inBuffer, void* inPalette);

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
	\return the address of the buffer for the next image, or NULL if nothing could be displayed
*/
extern void*    display_flip(display* inDisplay);

// TODO - Support non-native palette formats.

#ifdef __cplusplus
}
#endif

#endif
