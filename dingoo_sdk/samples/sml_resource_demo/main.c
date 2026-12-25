// Shows how to store files in the application itself, and what SML can do with an image: flip, zoom and transparency.
// The files are given to elf2app in the Makefile, then opened as "res:name".
#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

#include <dingoo/ucos2.h>
#include <dingoo/entry.h>

#include <sml/graphics.h>
#include <sml/sprite.h>
#include <sml/display.h>
#include <sml/control.h>
#include <sml/timer.h>
#include <sml/sound.h>
#include <sml/wav.h>



display*  gameDisplay = NULL;
gfx_font* gameFont    = NULL;
sprite*   gameSprite  = NULL;
sound_t*  gameSound   = NULL;



// Goes from 0 to inMax, then back to 0, and so on.
int32_t swing(uint32_t inTime, int32_t inMax) {
	int32_t tempPos = (inTime % (2 * inMax));
	return (tempPos < inMax ? tempPos : ((2 * inMax) - tempPos));
}

void draw(uint32_t inTime) {
	int32_t tempWidth  = gameDisplay->width;
	int32_t tempHeight = gameDisplay->height;

	// Sky, ground and sun.
	gfx_color tempYellow = gfx_color_rgb(0xFF, 0xE0, 0x40);
	gfx_rect_fill_draw(0, 0, tempWidth, 180, gfx_color_rgb(0x40, 0x80, 0xE0));
	gfx_rect_fill_draw(0, 180, tempWidth, (tempHeight - 180), gfx_color_rgb(0x30, 0x70, 0x30));
	gfx_circle_fill_draw(260, 60, 24, tempYellow);
	gfx_circle_draw(260, 60, (28 + swing((inTime >> 2), 8)), tempYellow);

	// Zoom, from 8 to 96 pixels.
	int32_t tempSize = (8 + swing(inTime, 88));
	sprite_draw_scaled(gameSprite, (64 - (tempSize >> 1)), (84 - (tempSize >> 1)), tempSize, tempSize, 0);

	// Transparency, from 0 to 255.
	sprite_draw_alpha(gameSprite, 150, 68, 0, swing((inTime << 2), 255));

	// The sprite looks to the right: it is flipped when it goes to the left.
	int32_t tempMax  = (tempWidth - gameSprite->width);
	bool    tempBack = (((inTime << 1) % (2 * tempMax)) >= (uint32_t)tempMax);
	sprite_draw_flip(gameSprite, swing((inTime << 1), tempMax), (190 - gameSprite->height), 0, (tempBack ? GFX_FLIP_X : 0));

	gfx_rect_fill_draw_alpha(0, 204, tempWidth, (tempHeight - 204), COLOR_BLACK, 128);
	gfx_font_print_center(208, gameFont, "These files are in the .app");
	gfx_font_print_center(224, gameFont, "A: sound   START: quit");
}



int main(int argc, char** argv) {
	control_init();
	control_lock(timer_resolution / 4);
	gameDisplay = display_create(320, 240, 320, (DISPLAY_FORMAT_RGB565 | DISPLAY_BUFFER_STATIC), NULL, NULL);
	if(gameDisplay == NULL) {
		control_term();
		return EXIT_FAILURE;
	}
	gfx_init(gameDisplay);
	sound_init();

	gameFont   = gfx_font_load("res:font.tga", COLOR_BLACK);
	gameSprite = sprite_load_from_tga("res:sprite1.tga", gfx_color_rgb(0xFF, 0x00, 0xFF));
	gameSound  = wav_load("res:bounce.wav");

	uint32_t tempTime = 0;
	while(_sys_judge_event(NULL) >= 0) {
		control_poll();
		if(control_just_pressed(CONTROL_BUTTON_START))
			break;

		if((gameFont == NULL) || (gameSprite == NULL) || (gameSound == NULL)) {
			gfx_render_target_clear(gfx_color_rgb(0xFF, 0x00, 0x00)); // A file could not be read.
		} else {
			if(control_just_pressed(CONTROL_BUTTON_A))
				sound_play(*gameSound, false);
			draw(tempTime++);
		}
		display_flip(gameDisplay);
		OSTimeDly(OS_TICKS_PER_SEC / 30);
	}

	sound_term();
	if(gameSound != NULL)
		wav_delete(gameSound);
	if(gameSprite != NULL)
		sprite_delete(gameSprite);
	if(gameFont != NULL)
		gfx_font_delete(gameFont);
	gfx_term();
	display_delete(gameDisplay);
	control_term();
	return EXIT_SUCCESS;
}
