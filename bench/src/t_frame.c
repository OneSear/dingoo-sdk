/* Image de jeu type : fond, 30 sprites, 40 tuiles, 6 rectangles, 4 lignes de texte et affichage (parties 1, 5 et A.2).
 * PROFILE : une seule image, pour savoir quelles fonctions prennent le plus de temps. */
#include "bench.h"
#include "scene.h"
static u16 image[320 * 240] __attribute__((aligned(32)));
static display disp = {320, 240, 320, DISPLAY_FORMAT_RGB565, image, 0};
static void frame(void) {
	int j;
	gfx_tex_draw(0, 0, &bg);
	for(j = 0; j < 30; j++)
		sprite_draw(sp, (j * 37) % 290, (j * 53) % 210, 0);
	for(j = 0; j < 40; j++)
		gfx_tex_draw((j * 41) % 288, (j * 29) % 208, &tx);
	for(j = 0; j < 6; j++)
		gfx_rect_fill_draw(j * 50, 220, 40, 12, j * 999);
	for(j = 0; j < 4; j++)
		gfx_font_print(8, 8 + j * 10, &font, "SCORE 0012345");
	display_flip(&disp);
}
int main(void) {
	u32 a;
	scene();
	rt.address = image;
	gfx_render_target = &rt;
#ifdef PROFILE
	sc(9006, 0, 0, 0);
	COLD();
	frame();
#else
	COLDRUN(a, frame());
	row("image type, affichage par copie", a);
	disp.flags |= DISPLAY_DIRECT;
	COLDRUN(a, frame());
	row("image type, affichage direct", a);
	out(1, "image : ");
	outx(1, crc(image, sizeof image));
	out(1, "\n");
#endif
	return 0;
}
