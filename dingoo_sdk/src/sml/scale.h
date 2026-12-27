#ifndef __sml_scale_h__
#define __sml_scale_h__

#ifdef __cplusplus
extern "C"
{
#endif

/*!
	\file scale.h
	\brief Shows images that are 256 pixels wide, as many emulators draw them, on the 320 pixels of the screen.

	Each group of 4 RGB565 pixels of a line makes 5 pixels. display_flip() does the same for a display that is 256 pixels
	wide, with DISPLAY_STRETCH: these functions are for programs that write into the memory of the screen by themselves, or
	that draw with SDL.

	The lines of the image and of the destination may start at any even address, and be any even number of bytes apart,
	even a negative one. Both functions are quickest when each line of the destination starts on a line of the cache (a multiple of
	32 bytes), as those of the screen do: none of the lines of the cache that it covers is then read from memory before it is
	written. scale_256_linear() takes twice as long when these lines do not start at a multiple of 4 bytes.

	For instance, an image of 256x224 pixels in the middle of a 320x240 SDL surface, whose 8 lines above and below are
	cleared once:
	\code
	scale_256_linear((uint16_t*)((uint8_t*)screen->pixels + (8 * screen->pitch)), screen->pitch, 224, image, (256 * 2), 224);
	\endcode
*/
#include <stdint.h>

#define SCALE_256_SRC  256 /*!< Pixels read in each line of the image */
#define SCALE_256_DEST 320 /*!< Pixels written in each line of the destination */

/*! Widens an image of 256 pixels per line to 320 pixels per line, with the nearest pixels: s0 s1 s2 s3 makes s0 s1 s1 s2 s3,
	which is what display_flip() shows with DISPLAY_STRETCH.

	The height may be stretched as well, as display_flip() does: line y of the destination is line
	((step >> 1) + (y * step)) >> 16 of the image, where step is (inSrcLines << 16) / inDestLines. With 224 lines for 240,
	lines 6, 20, 34... of the image are shown twice.
	\param outDest first pixel of the destination, which must not overlap the image
	\param inDestPitch bytes from a line of the destination to the next one
	\param inDestLines lines to write, 65535 at most: the same as inSrcLines to keep the height of the image
	\param inSrc first pixel of the image
	\param inSrcPitch bytes from a line of the image to the next one
	\param inSrcLines lines of the image, 65535 at most
*/
extern void scale_256_nearest(uint16_t* outDest, int32_t inDestPitch, uint32_t inDestLines, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inSrcLines);

/*! Widens an image of 256 pixels per line to 320 pixels per line, and smoothes it. Each pixel of the destination covers 4/5
	of a pixel of the image. Red, green and blue are computed apart, and s0 s1 s2 s3 makes:
	- s0
	- 1/4 of s0 and 3/4 of s1: s1 - (s1 >> 2) + (s0 >> 2)
	- 1/2 of s1 and 1/2 of s2: (s1 + s2 + 1) >> 1
	- 3/4 of s2 and 1/4 of s3: s2 - (s2 >> 2) + (s3 >> 2)
	- s3

	The two weights of a pixel always add up to 1: a plain color stays as it is, and no pixel is darker or brighter than both
	of the pixels that make it. The quarter of one pixel is rounded down and the three quarters of the other one are rounded
	up: the result is at most 3/4 of a level away from the exact one, above as often as below.

	The height may be stretched as well. The lines are those of scale_256_nearest(), but when a line of the image makes
	several lines, the last of them is the average of the lines before and after it, rounded up, if the line after it is the
	next line of the image. With 224 lines for 240, one line is added between lines 6 and 7, 20 and 21, 34 and 35... of the
	image.
	\param outDest first pixel of the destination, which must not overlap the image
	\param inDestPitch bytes from a line of the destination to the next one
	\param inDestLines lines to write, 65535 at most: the same as inSrcLines to keep the height of the image
	\param inSrc first pixel of the image
	\param inSrcPitch bytes from a line of the image to the next one
	\param inSrcLines lines of the image, 65535 at most
*/
extern void scale_256_linear(uint16_t* outDest, int32_t inDestPitch, uint32_t inDestLines, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inSrcLines);

#ifdef __cplusplus
}
#endif

#endif
