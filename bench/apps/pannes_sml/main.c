/* Mémoire, sémaphore, tâche, son ou fichier refusé, un à la fois : SML, polices de la console, clavier à l'écran et 3D. */
#include "pannes.h"
#include <stdio.h>
#include <string.h>
#include <sml/display.h>
#include <sml/graphics.h>
#include <sml/sprite.h>
#include <sml/sound.h>
#include <sml/wav.h>
#include <sml/mtaudio.h>
#include <sml/sysfont.h>
#include <smlgui/vrtkey.h>
#include <fgl/fgl.h>

static int un_affichage(int l, int h, u32 options) {
	display* d = display_create(l, h, l, options, NULL, NULL);
	if(!d)
		return 0;
	display_clear(d);
	display_flip(d);
	display_delete(d);
	return 1;
}
static int affichages(void) {
	return un_affichage(320, 240, DISPLAY_FORMAT_RGB565) & un_affichage(256, 224, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH) &
	       un_affichage(160, 144, DISPLAY_FORMAT_RGB888 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR) &
	       un_affichage(240, 320, DISPLAY_FORMAT_ABGR1555 | DISPLAY_ROTATE);
}
static int images(void) {
	gfx_texture *a = gfx_tex_load_tga("sprite0.tga"), *b = NULL;
	gfx_font* f = gfx_font_load("font.tga", COLOR_BLACK);
	int bon = a && f && gfx_tex_save_tga("muet.tga", a) && (b = gfx_tex_load_tga("muet.tga")) && b->width == a->width;
	if(bon) {
		charge(a->address, a->width * a->height * 2);
		charge(b->address, b->width * b->height * 2);
		charge(f->texture->address, f->texture->width * f->texture->height * 2);
	}
	if(a)
		gfx_tex_delete(a);
	if(b)
		gfx_tex_delete(b);
	if(f)
		gfx_font_delete(f);
	remove("muet.tga");
	return bon;
}
static int texte(int page) {
	static u16 pixels[320 * 20];
	sysfont* f = sysfont_open(page, 20);
	if(!f)
		return 0;
	memset(pixels, 0, sizeof pixels);
	sysfont_draw(pixels, 640, 320, 20, 0, 0, f, "ab\260\241\260\242", COLOR_WHITE);
	charge(pixels, sizeof pixels);
	sysfont_close(f);
	return 1;
}
static int francais(void) { return texte(1252); }
static int chinois(void) { return texte(936); } /* caractères lus à mesure : si c'est refusé, le texte a un blanc à leur place */
static int sprites(void) {
	static u16 pixels[64 * 64];
	gfx_texture dessin = {pixels, 64, 64};
	sprite *a = sprite_load_from_tga("sprite0.tga", COLOR_BLACK), *b = NULL;
	int bon = a && sprite_save(a, "muet.spr") && (b = sprite_load("muet.spr"));
	if(bon) {
		gfx_render_target_set(&dessin);
		gfx_render_target_clear(COLOR_BLUE);
		sprite_draw(b, 32, 32, 0);
		gfx_render_target_set(NULL);
		charge(pixels, sizeof(pixels));
	}
	if(a)
		sprite_delete(a);
	if(b)
		sprite_delete(b);
	remove("muet.spr");
	return bon;
}
static int sons(void) {
	sound_t *a = wav_load("bounce.wav"), *b = wav_load("ffmpeg.wav");
	int bon = sound_init();
	if(a)
		charge(a->sample_data, a->sample_count * a->channels * a->sample_bits / 8);
	if(b)
		charge(b->sample_data, b->sample_count * b->channels * b->sample_bits / 8);
	if(bon) {
		if(a)
			sound_play(*a, false);
		if(b)
			sound_play(*b, true);
		OSTimeDly(2);
	}
	sound_term();
	bon &= a && b;
	if(a)
		wav_delete(a);
	if(b)
		wav_delete(b);
	return bon;
}
static int flux(void) {
	static int16_t rien[2000];
	int bon = mtaudio_stream_init(44100, 2, 2);
	if(bon)
		mtaudio_stream_write(rien, 1000);
	mtaudio_stream_term();
	return bon;
}
static int clavier(void) {
	display* d = display_create(320, 240, 320, DISPLAY_FORMAT_RGB565, NULL, NULL);
	int bon = d && gfx_init(d);
	if(bon) {
		bon = vrtkey_init(VRTKEY_MODE_WITHTEXTFIELD);
		vrtkey_term();
		gfx_term();
	}
	if(d)
		display_delete(d);
	return bon;
}
static int trois_d(void) {
	static u16 profondeur[320 * 240];
	fgl_texture *a = fgl_texture_create(320, 240), *b = fgl_texture_load_tga("skin.tga");
	fgl_model* m = fgl_model_load_md2("model.md2");
	int i = 0, bon = a && b && m;
	fgl_depth_buffer_set(profondeur);
	if(a) {
		fgl_draw_buffer_set(a);
		fgl_clear(FGL_COLOR_BUFFER_BIT | FGL_DEPTH_BUFFER_BIT);
	}
	if(b) {
		bon &= fgl_texture_mipmap(b);
		fgl_texture_bind(b);
	}
	if(a && b && m) {
		fgl_model_draw(m, 0);
		while(i < 320 * 240 && !a->data[i])
			i++;
		bon &= i < 320 * 240; /* faute de mémoire, le modèle n'est pas dessiné */
		charge(a->data, 320 * 240 * 2);
		charge(b->data, b->width * b->height * 2);
	}
	fgl_texture_bind(NULL);
	fgl_draw_buffer_set(NULL);
	if(m)
		fgl_model_delete(m);
	if(b)
		fgl_texture_delete(b);
	if(a)
		fgl_texture_delete(a);
	return bon;
}

int main(int argc, char** argv) {
	pannes("affichages", affichages, 1);
	pannes("images et police", images, 1);
	pannes("police de la console", francais, 1);
	pannes_sans = 1;
	pannes("police chinoise de la console", chinois, 1);
	pannes_sans = 0;
	pannes("sprites", sprites, 1);
	pannes("sons", sons, 1);
	pannes("son en continu", flux, 1);
	pannes("clavier", clavier, 1);
	pannes("3D", trois_d, 1);
	return 0;
}
