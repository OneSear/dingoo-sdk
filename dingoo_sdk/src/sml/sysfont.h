#ifndef __sml_sysfont_h__
#define __sml_sysfont_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>
#include <sml/graphics.h>

/*!
	\file sysfont.h
	\brief Writes texts with the fonts that the console has in its own memory.

	These fonts have the letters of most languages, in 16 and 20 points. A program can show names of files with accents, or in
	Russian, Greek, Japanese, Korean or Chinese, and carries no font for it. It only reads them from the console: their licence
	is unknown, so they must not be given away with a program.

	Each character of a text takes one or two bytes, and what they mean depends on the code page:
	- one byte: 1250 for Central Europe, 1251 for Cyrillic, 1252 for Western Europe, 1253 for Greek, 1254 for Turkish, 1256 for
	  Arabic, whose letters are written from left to right without being joined
	- two bytes, or one for the characters of ASCII: 932 for Japanese, 936 for simplified Chinese, 949 for Korean, 950 for
	  traditional Chinese

	The names of files that the console gives, to readdir() as well as to fsys_findfirst(), are in the code page of the language
	which was chosen in its settings. This is the one that sysfont_open() takes with 0:

		sysfont* font = sysfont_open(0, 16);
		if(font != NULL)
			sysfont_print(4, 20, font, name, COLOR_WHITE);

	A font of the first kind is read at once, and takes 6.5 KB of memory in 16 points, or 13 KB in 20 points. One of the second
	kind is far larger. It stays on the console, which has to read each character the first time it is written. The last 255 of
	them are kept, which is about a full screen, and the font takes 12 KB of memory in 16 points, or 22 KB in 20 points.
*/

typedef struct sysfont sysfont;

/*! Opens a font of the console. Several ones may be open at the same time.
	\param inPage code page of the texts, or 0 for the one of the language of the console
	\param inHeight height of the characters: 16 or 20 pixels
	\return the font. NULL if the console does not have it, or if there is not enough memory: the program then needs a font of its
	own, as with gfx_font_load()
*/
extern sysfont* sysfont_open(uint16_t inPage, uint16_t inHeight);

/*! Gives back the memory of a font. */
extern void sysfont_close(sysfont* inFont);

/*! Tells the code page of a font, which sysfont_open() has chosen if it was given 0. */
extern uint16_t sysfont_page(const sysfont* inFont);

/*! Gives the height of the characters, which is also the distance between two lines. */
extern uint16_t sysfont_height(const sysfont* inFont);

/*! Gives the width of a text in pixels, or the one of its longest line. */
extern uint32_t sysfont_width(sysfont* inFont, const char* inString);

/*! Writes a text on the render target, as gfx_font_print() does: the background stays as it is, what goes past the edges is not
	drawn, and '\n', '\r' and '\t' have the same effect.
	\param inX, inY top left corner of the text
	\return the position where the last line ends, to go on writing with another color. The characters that are not on the screen are
	skipped, so this is not the way to measure a text: sysfont_width() is.
*/
extern int32_t sysfont_print(int16_t inX, int16_t inY, sysfont* inFont, const char* inString, gfx_color inColor);

/*! Writes a text in any image, such as an SDL surface of 16 bits, or a part of the screen that the text must not leave.
	\param outDest first pixel of the image
	\param inDestPitch bytes from a line of the image to the next one
	\param inDestWidth pixels in each line of the image
	\param inDestHeight lines of the image

	The other parameters are those of sysfont_print().
*/
extern int32_t sysfont_draw(gfx_color* outDest, int32_t inDestPitch, int32_t inDestWidth, int32_t inDestHeight, int32_t inX, int32_t inY, sysfont* inFont, const char* inString, gfx_color inColor);

#ifdef __cplusplus
}
#endif

#endif
