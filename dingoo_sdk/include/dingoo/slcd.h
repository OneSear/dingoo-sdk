#ifndef __slcd_h__
#define __slcd_h__

#ifdef __cplusplus
extern "C"
{
#endif

// What the firmware of the A320 does, read in its versions 1.20 and 1.22:
// - _lcd_get_frame() returns the only image of the screen, 320 x 240 pixels of 16 bits. It never changes: there is no second
//   image to draw in while the first one is shown.
// - _lcd_set_frame() writes the whole data cache back to memory, which empties it, then lets the DMA send this image to the
//   screen in the background, in 5 to 10 ms. Nothing waits for the screen to begin a new image: there is no vertical
//   synchronisation, and what is drawn in the image while it is being sent may be shown torn.
// The firmware also has lcd_get_cframe(), lcd_flip(), ap_lcd_set_frame() and LcdGetDisMode(), which the SDK doesn't declare:
// lcd_get_cframe() returns NULL as long as the TV output hasn't been used, lcd_flip() then does nothing,
// ap_lcd_set_frame() is _lcd_set_frame(), and LcdGetDisMode() is empty.
extern void  _lcd_set_frame();
extern void* _lcd_get_frame();

// From slcd.a in the lib folder of the mipsel toolchain.
//extern void  lcd_backlight_on();  // Enables the screen?
//extern void  lcd_backlight_off(); // Disables the screen.

extern void  lcd_set_frame();
extern void* lcd_get_frame();

#ifdef __cplusplus
}
#endif

#endif
