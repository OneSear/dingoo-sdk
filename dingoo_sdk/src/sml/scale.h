#ifndef __sml_scale_h__
#define __sml_scale_h__

#ifdef __cplusplus
extern "C"
{
#endif

/*!
	\file scale.h
	\brief Shows the images of emulators, 160 to 640 pixels wide, on the 320 pixels of the screen.

	display_flip() and display_lines() do this by themselves for a display with DISPLAY_STRETCH and DISPLAY_FILTER_LINEAR, see
	display.h. These functions are for programs that write into the memory of the screen by themselves, or that draw with SDL.
	All of the pixels are RGB565.

	These are the widths they know, with what the pixels s0, s1, s2... of the image make. Each pixel of the destination is
	made from the part of the image it covers, red, green and blue apart:
	- the same width: the pixels stay as they are, only the height may change
	- 2 for 1, when the image is a multiple of 32 pixels wide (160 makes 320): s0, 1/2 s0 + 1/2 s1. The last pixel of a line
	  is made twice
	- 3 for 2, when it is a multiple of 32 (160 makes 240): s0, 1/2 s0 + 1/2 s1, s1
	- 4 for 3, when it is a multiple of 48 (240 makes 320): s0, 1/4 s0 + 3/4 s1, 3/4 s1 + 1/4 s2, s2
	- 5 for 4, when it is a multiple of 64 (256 makes 320): s0, 1/4 s0 + 3/4 s1, 1/2 s1 + 1/2 s2, 3/4 s2 + 1/4 s3, s3
	- 10 for 9, when it is a multiple of 72 (288 makes 320): s0, s1, 1/4 s1 + 3/4 s2, 1/4 s2 + 3/4 s3, 1/2 s3 + 1/2 s4,
	  1/2 s4 + 1/2 s5, 3/4 s5 + 1/4 s6, 3/4 s6 + 1/4 s7, s7, s8
	- 20 for 19, when it is a multiple of 76 (304 makes 320): s0, s1, then pixel n is 1/4 s(n - 1) + 3/4 s(n) up to n = 7, the half
	  of both up to n = 11 and 3/4 s(n - 1) + 1/4 s(n) up to n = 17, then s17, s18
	- 20 for 21, when it is a multiple of 84 (336 makes 320): s0, s1, then pixel n is 3/4 s(n) + 1/4 s(n + 1) up to n = 7, the half
	  of both up to n = 11 and 1/4 s(n) + 3/4 s(n + 1) up to n = 17, then s19, s20
	- 10 for 11, when it is a multiple of 88 (352 makes 320): pixel n is 3/4 s(n) + 1/4 s(n + 1) up to n = 3, the half of both up to
	  n = 5 and 1/4 s(n) + 3/4 s(n + 1) up to n = 9
	- 5 for 6, when it is a multiple of 96 (384 makes 320): 3/4 s0 + 1/4 s1, 3/4 s1 + 1/4 s2, 1/2 s2 + 1/2 s3, 1/4 s3 + 3/4 s4,
	  1/4 s4 + 3/4 s5
	- 6 for 7, when it is a multiple of 112 (224 makes 192): 3/4 s0 + 1/4 s1, 3/4 s1 + 1/4 s2, 1/2 s2 + 1/2 s3, 1/2 s3 + 1/2 s4,
	  1/4 s4 + 3/4 s5, 1/4 s5 + 3/4 s6
	- 4 for 5, when it is a multiple of 80 (240 makes 192, 320 makes 256): 3/4 s0 + 1/4 s1, 1/2 s1 + 1/2 s2, 1/2 s2 + 1/2 s3,
	  1/4 s3 + 3/4 s4
	- 20 for 23, when it is a multiple of 92 (368 makes 320): s0, s1, 1/2 s2 + 1/2 s3, 1/2 s3 + 1/2 s4, 1/4 s4 + 3/4 s5,
	  1/4 s5 + 3/4 s6, s7, s8, 3/4 s9 + 1/4 s10, 3/4 s10 + 1/4 s11, then the same ones backwards, from s22 to s11
	- 5 for 7, when it is a multiple of 112 (448 makes 320): 3/4 s0 + 1/4 s1, 1/2 s1 + 1/2 s2, s3, 1/2 s4 + 1/2 s5,
	  1/4 s5 + 3/4 s6
	- 5 for 8, when it is a multiple of 128 (512 makes 320): 3/4 s0 + 1/4 s1, 1/4 s1 + 3/4 s2, 1/2 s3 + 1/2 s4, 3/4 s5 + 1/4 s6,
	  1/4 s6 + 3/4 s7
	- 1 for 2, when it is a multiple of 64 (640 makes 320): 1/2 s0 + 1/2 s1

	6 for 7 and 4 for 5 are for the arcade games whose screen is vertical: their 224x288, 224x256 or 240x320 pixels are shown upright,
	on 192x240 pixels. The others are 256, 288, 304, 320, 336, 352, 384 or 448 pixels wide. The images of a PlayStation are 256, 320,
	368, 384, 512 or 640 pixels wide.

	Halves are rounded up. The quarter of one pixel is rounded down and the three quarters of the other one are rounded up: the
	result is at most 3/4 of a level away from the exact one, above as often as below. The weights always add up to 1: a plain
	color stays as it is, and no pixel is darker or brighter than all of the pixels that make it.

	The height may change as well. Line y of the destination shows line (((step - 1) >> 1) + (y * step)) >> 16 of the image, where
	step is (inSrcLines << 16) / inDestLines:
	- when a line of the image makes several lines, the last of them is the average of the lines before and after it. With 224
	  lines for 240, one line is added between lines 6 and 7, 20 and 21, 34 and 35... of the image
	- when a line of the image is not shown, because the image is higher than the destination, the line before it is mixed with
	  it: up to twice the height of the destination, every line counts

	The lines of the image and of the destination may start at any even address, and be any even number of bytes apart, even
	a negative one. This is quickest when each line of the destination starts on a line of the cache (a multiple of 32 bytes),
	as those of the screen do: none of the lines of the cache that it covers is then read from memory before it is written.
	Both take longer when they do not start at a multiple of 4 bytes.

	For instance, an image of 240x160 pixels in the middle of a 320x240 SDL surface, as large as it can be without changing its
	shape; the 13 lines above it and the 14 lines below are cleared once:
	\code
	scale_linear((uint16_t*)((uint8_t*)screen->pixels + (13 * screen->pitch)), screen->pitch, 320, 213, image, (240 * 2), 240, 160);
	\endcode
*/
#include <stdbool.h>
#include <stdint.h>

/*! Smoothes an image and changes its size.
	\param outDest first pixel of the destination, which must not overlap the image
	\param inDestPitch bytes from a line of the destination to the next one
	\param inDestWidth pixels to write in each line of the destination, 320 at most
	\param inDestLines lines to write, 65535 at most: the same as inSrcLines to keep the height of the image
	\param inSrc first pixel of the image
	\param inSrcPitch bytes from a line of the image to the next one
	\param inSrcWidth pixels in each line of the image
	\param inSrcLines lines of the image, 65535 at most
	\return false if nothing was written, because these widths are not in the list above or there is no line
*/
extern bool scale_linear(uint16_t* outDest, int32_t inDestPitch, uint32_t inDestWidth, uint32_t inDestLines, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inSrcWidth, uint32_t inSrcLines);

/*! An image that is given some lines at a time, see scale_begin(). */
typedef struct {
	uint8_t*  dest;      /*!< line of the destination to be written next */
	int32_t   destPitch; /*!< bytes from a line of the destination to the next one */
	uint32_t  destWidth; /*!< pixels in each line of the destination */
	uint32_t  destLines; /*!< lines of the destination that are still to be written */
	uint32_t  srcWidth;  /*!< pixels in each line of the image */
	uint32_t  srcLines;  /*!< lines of the image */
	uint32_t  line;      /*!< line of the image to be given next */
	uint32_t  pos;       /*!< position in the image of the line at dest, as 16.16 fixed point */
	uint32_t  step;      /*!< distance between two of these positions */
	uint8_t   linear;    /*!< is it smoothed? */
	uint8_t   state;     /*!< for scale_lines() only */
	uint8_t   aligned;   /*!< for scale_lines() only */
	uint8_t   far;       /*!< for scale_lines() only */
	const struct _scale_loop_t* loop; /*!< for scale_lines() only */
} scale_image;

/*! Starts an image that is then given to scale_lines(), some lines at a time. An emulator which gives each line as soon as it
	has drawn it needs no memory for the whole image. It saves time above all: the line is still in the cache, while a whole
	image has to be written to memory, then read again.
	\param outImage what the other functions need to know
	\param inLinear true to smooth the image as scale_linear() does. With false, each pixel is the nearest one: a multiple of 64
	pixels may make 5 for 4 (256 makes 320), s0 s1 s2 s3 becomes s0 s1 s1 s2 s3, any other width has to stay the same, and lines
	are repeated or skipped as they are
	\return false if these widths are not known or there is no line: scale_lines() must not be called

	The other parameters are those of scale_linear().
*/
extern bool scale_begin(scale_image* outImage, uint16_t* outDest, int32_t inDestPitch, uint32_t inDestWidth, uint32_t inDestLines, uint32_t inSrcWidth, uint32_t inSrcLines, bool inLinear);

/*! Gives the next lines of the image: all of them have to be given, from the first one to the last one, unless scale_seek() is used.
	\param ioImage the image, from scale_begin()
	\param inSrc first pixel of the first of these lines. NULL if the program has already written it, where scale_place() told
	\param inSrcPitch bytes from one of these lines to the next one
	\param inCount number of lines
*/
extern void scale_lines(scale_image* ioImage, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inCount);

/*! Tells where the next line of the image goes in the destination, for a program which makes it there by itself: it has to be as
	wide as the destination. scale_lines() is then called for this line, with NULL.
	\param inImage the image, from scale_begin()
	\return the first pixel of this line, or NULL if it is not shown as it is: it has to be given to scale_lines()
*/
extern uint16_t* scale_place(const scale_image* inImage);

/*! Goes to another line of the image, for a program that leaves some of them out, or gives some again. The destination keeps what it
	holds for the lines in between.

	Each line that is given again takes the place of the former one, but for the lines of a smoothed image that is higher than the
	destination: some are mixed with the line before them, and would be twice. Such an image has to be given again from line 0.
	\param ioImage the image, from scale_begin()
	\param inLine line that scale_lines() is given next
*/
extern void scale_seek(scale_image* ioImage, uint32_t inLine);

#define SCALE_256_SRC  256 /*!< Pixels read in each line of the image */
#define SCALE_256_DEST 320 /*!< Pixels written in each line of the destination */

/*! Widens an image of 256 pixels per line to 320 pixels per line, with the nearest pixels: s0 s1 s2 s3 makes s0 s1 s1 s2 s3,
	which is what display_flip() shows with DISPLAY_STRETCH.

	The height may be stretched as well, as display_flip() does: lines are repeated, or skipped. With 224 lines for 240, lines 6,
	20, 34... of the image are shown twice. The parameters are those of scale_linear().
*/
extern void scale_256_nearest(uint16_t* outDest, int32_t inDestPitch, uint32_t inDestLines, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inSrcLines);

/*! Widens an image of 256 pixels per line to 320 pixels per line, and smoothes it: this is scale_linear() for these widths. */
extern void scale_256_linear(uint16_t* outDest, int32_t inDestPitch, uint32_t inDestLines, const uint16_t* inSrc, int32_t inSrcPitch, uint32_t inSrcLines);

#ifdef __cplusplus
}
#endif

#endif
