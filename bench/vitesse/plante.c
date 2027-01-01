/* Deux applications qui plantent exprès, pour essayer l'écran d'erreur du SDK sur la console (dingoo_sdk/src/libc/crash.c) :
 * - plante.app lit par un pointeur nul dès son lancement ;
 * - plante_en_jeu.app divise par zéro au bout de trois secondes, pendant qu'une image bouge et qu'un accord joue. Le processeur
 *   s'arrête alors au milieu d'envois vers l'écran et vers le son, et d'autres tâches tournent. */
#include "rapport.h"
#include <dingoo/slcd.h>
#include <sml/sound.h>

struct enemy {
	int x, y, speed;
	struct enemy* next;
};
static struct enemy* first;

static void __attribute__((noinline)) enemies_move(int count) {
	struct enemy* one = first;
	while(count-- > 0) {
		one->x += one->speed;
		one = one->next;
	}
}

#ifdef PLAYING
#define IMAGES 180
static int16_t tone[2 * 1200];
static bool play(void) {
	sound_t s = {tone, 1200, 48000, 16, 2};
	uint32_t i;
	for(i = 0; i < 1200; i++) {
		tone[2 * i] = (i % 200 < 100 ? 1 : -1) * 3000;
		tone[2 * i + 1] = (i % 150 < 75 ? 1 : -1) * 3000;
	}
	if(!sound_init())
		return false;
	sound_volume_set(60);
	return sound_play(s, true) != 0;
}
static int __attribute__((noinline)) speed(int distance, int images) { return distance / images; }
static void __attribute__((noinline)) game(void) {
	int image, x = 0;
	for(image = 0;; image++) {
		x = (x + speed(400, IMAGES - image)) % WIDTH;
		enemies_move(1);
		gfx_render_target_clear(gfx_color_rgb(0, 0, 96));
		gfx_rect_fill_draw(x, 100 + (image & 31), 24, 24, COLOR_YELLOW);
		gfx_font_print(8, 8, font, "Ce programme plante expres, dans 3 secondes");
		display_flip(screen);
		mdelay(16);
	}
}
#endif

int main(void) {
	first = calloc(1, sizeof(struct enemy));
#ifdef PLAYING
	if(!report_begin() || !play())
		return EXIT_FAILURE;
	game();
#else
	enemies_move(2);
#endif
	free(first);
	return EXIT_SUCCESS;
}
