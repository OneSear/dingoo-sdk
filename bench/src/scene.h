/* Textures, police et sprite des tests de dessin */
#include <sml/display.h>
#include <sml/graphics.h>
#include <sml/sprite.h>
#ifndef DISPLAY_DIRECT
#define DISPLAY_DIRECT 0 /* n'existe pas dans le SDK d'origine, qui recopie toujours l'image */
#endif
#define KEY 0xF81F /* couleur transparente */
static gfx_color fontpix[128 * 128], big[320 * 240] __attribute__((aligned(32))), tile[32 * 32];
static u16 spb[32 * 32];
static gfx_texture rt = {0, 320, 240}, tx = {tile, 32, 32}, bg = {big, 320, 240}, ft = {fontpix, 128, 128};
static gfx_font font = {&ft, KEY, false, 0};
static sprite* sp;
static void scene(void) {
	u32 i;
	for(i = 0; i < 128 * 128; i++)
		fontpix[i] = (rnd() % 100) < 35 ? 0x0000 : KEY;
	for(i = 0; i < 320 * 240; i++)
		big[i] = rnd();
	for(i = 0; i < 1024; i++)
		tile[i] = rnd();
	for(i = 0; i < 1024; i++) { /* disque, coins transparents */
		int dx = (int)(i & 31) * 2 - 31, dy = (int)(i >> 5) * 2 - 31;
		spb[i] = dx * dx + dy * dy < 31 * 31 ? (rnd() | 1) & 0xF7FF : KEY;
	}
	sp = sprite_create(32, 32);
	sp = sprite_frame_add_bitmap(sp, spb, KEY);
}
