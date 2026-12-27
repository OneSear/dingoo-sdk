/* Essais de vitesse, pour comparer deux versions du SDK sur la console. Le même programme est compilé avec chacune et ne se sert que
 * de ce qu'elles ont en commun : la différence vient donc du SDK. Chaque essai est répété pendant une seconde environ.
 * Les durées sont écrites dans vitesse_<version>.txt, à côté du programme. Si le fichier de l'autre version est déjà là, ses durées et
 * le gain sont aussi affichés. Haut et bas : faire défiler. START : quitter.
 * Dans le simulateur, STEPS, STEP_TIME, FIRST et LAST raccourcissent les essais et les répartissent en plusieurs parties. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <dingoo/entry.h>
#include <dingoo/ucos2.h>
#include <sml/control.h>
#include <sml/display.h>
#include <sml/graphics.h>
#include <sml/sprite.h>
#include <fgl/fgl.h>
#include <mad/mad.h>
#include <tremor/ivorbiscodec.h>
#include <tremor/ivorbisfile.h>
#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>

#ifndef STEPS
#define STEPS     100     /* durée de chaque essai, en pas d'horloge */
#define STEP_TIME 1001000 /* un pas, en centièmes de microseconde : la console en fait 99,9 par seconde */
#endif
#ifndef FIRST /* essais à faire : du premier à celui d'avant LAST */
#define FIRST 0
#define LAST  TESTS
#endif
#define MINE  "vitesse_" VERSION
#define OTHER "vitesse_" OTHER_VERSION

extern uint8_t font_tga[], font_tga_end[], sprite_tga[], sprite_tga_end[], image_png[], image_png_end[], police_ttf[],
    police_ttf_end[], son_mp3[], son_mp3_end[], son_ogg[], son_ogg_end[];

static display* screen;
static gfx_font* font;
static gfx_texture* background;
static sprite* ball;
static uint16_t depth[320 * 240];
static uint8_t from[65536] __attribute__((aligned(32))), to[65536] __attribute__((aligned(32)));
static uint8_t* tga;
static size_t tga_size;
static SDL_Surface *target, *veil, *halo;
static TTF_Font* letters;
static bool can_run = true; /* faux si un essai n'a pas pu se faire : fichier absent, mémoire pleine */

/* Témoins : le même code machine dans les deux programmes, sans rien du SDK. Ces deux durées doivent être les mêmes. */
static void run_cpu(void) { /* 100 000 instructions */
	uint32_t x = 1, n = 1000;
	__asm__ __volatile__(".set push\n.set noreorder\n.balign 32\n1:\n.rept 97\n\taddu %0, %0, %1\n.endr\n"
	                     "\taddiu %1, %1, -1\n\tbnez %1, 1b\n\taddu %0, %0, %1\n.set pop" : "+r"(x), "+r"(n));
}
static void run_ram(void) { /* 2 048 lignes de 32 octets, relues en mémoire vive car le cache ne fait que 16 Ko */
	uint32_t x, n = 256;
	const uint8_t* p = from;
	__asm__ __volatile__(".set push\n.set noreorder\n.balign 32\n1:\n\tlw %0, 0(%1)\n\tlw %0, 32(%1)\n\tlw %0, 64(%1)\n"
	                     "\tlw %0, 96(%1)\n\tlw %0, 128(%1)\n\tlw %0, 160(%1)\n\tlw %0, 192(%1)\n\tlw %0, 224(%1)\n"
	                     "\taddiu %2, %2, -1\n\tbnez %2, 1b\n\taddiu %1, %1, 256\n.set pop" : "=&r"(x), "+r"(p), "+r"(n));
}

/* Affichage et dessin */
static void run_flip(void) { display_flip(screen); }
static void run_clear(void) { gfx_render_target_clear(COLOR_BLUE); }
static void run_background(void) { gfx_tex_draw(0, 0, background); }
static void draw_sprites(uint32_t count) {
	uint32_t i;
	for(i = 0; i < count; i++)
		sprite_draw(ball, i * 37 % 288, i * 53 % 208, 0);
}
static void run_sprites(void) { draw_sprites(100); }
static void run_text(void) {
	uint32_t i;
	for(i = 0; i < 10; i++)
		gfx_font_print(8, 20 + i * 20, font, "Score 012345 Vies 3");
}
static void run_rectangles(void) {
	uint32_t i;
	for(i = 0; i < 100; i++)
		gfx_rect_fill_draw(i * 37 % 280, i * 53 % 210, 40, 30, (gfx_color)(i * 1234));
}
static void run_lines(void) {
	uint32_t i;
	for(i = 0; i < 100; i++)
		gfx_line_draw(i * 3, 0, 319 - i * 3, 239, (gfx_color)(i * 1234));
}
static void run_triangles(void) {
	uint32_t i;
	for(i = 0; i < 50; i++)
		gfx_tri_fill_draw(i * 37 % 200, i * 53 % 160, i * 37 % 200 + 80, i * 53 % 160 + 20, i * 37 % 200 + 30, i * 53 % 160 + 70,
		    (gfx_color)(i * 1234));
}
static void run_game(void) { /* une image d'un jeu : décor, 40 sprites, cadre, textes, affichage */
	uint32_t i;
	gfx_tex_draw(0, 0, background);
	draw_sprites(40);
	gfx_rect_fill_draw(0, 0, 320, 12, COLOR_BLACK);
	for(i = 0; i < 4; i++)
		gfx_font_print(4, 1 + i * 60, font, "Score 012345 Vies 3");
	display_flip(screen);
}
static void run_sphere(void) { /* une image de la démonstration fgl_sphere_demo */
	fgl_clear(FGL_COLOR_BUFFER_BIT | FGL_DEPTH_BUFFER_BIT);
	fgl_draw_sphere(16);
	fgl_rotate_y(500);
	display_flip(screen);
}

/* Mémoire, textes, calculs */
static void run_malloc(void) { /* 1 000 blocs de 16 à 515 octets, libérés dans un autre ordre */
	static void* block[1000];
	uint32_t i;
	for(i = 0; i < 1000; i++)
		if(!(block[i] = malloc(16 + i * 137 % 500)))
			can_run = false;
	for(i = 0; i < 1000; i++)
		free(block[i * 617 % 1000]);
}
static void run_memcpy(void) { memcpy(to, from, sizeof to); }
static void run_memset(void) { memset(to, 0, sizeof to); }
static void run_small_copies(void) {
	uint32_t i;
	for(i = 0; i < 100; i++)
		memcpy(to + i * 64 + (i & 3), from + i * 64, i % 40 + 1);
}
static void run_sprintf(void) {
	static char text[64];
	uint32_t i;
	for(i = 0; i < 20; i++)
		sprintf(text, "Score %06lu Vies %d %s", (unsigned long)(i * 1234), 3, "niveau");
}
static float fa[256], fb[256], fc[256];
static double da[16], db[16];
static void run_float(void) {
	uint32_t i;
	for(i = 0; i < 256; i++)
		fc[i] = fa[i] * fb[i] + fc[i] * 0.5f;
}
static void run_divide(void) {
	uint32_t i;
	for(i = 0; i < 256; i++)
		fc[i] = fa[i] / fb[i];
}
static void run_maths(void) {
	uint32_t i;
	for(i = 0; i < 16; i++)
		db[i] = sin(da[i]) + sqrt(da[i]);
}

/* Musique, sons, images */
static void run_mp3(void) {
	static struct mad_stream stream;
	static struct mad_frame frame;
	static struct mad_synth synth;
	mad_stream_init(&stream);
	mad_frame_init(&frame);
	mad_synth_init(&synth);
	mad_stream_buffer(&stream, son_mp3, son_mp3_end - son_mp3);
	for(;;) {
		if(!mad_frame_decode(&frame, &stream))
			mad_synth_frame(&synth, &frame);
		else if(!MAD_RECOVERABLE(stream.error))
			break;
	}
	mad_synth_finish(&synth);
	mad_frame_finish(&frame);
	mad_stream_finish(&stream);
}
static uint32_t ogg_at;
static size_t ogg_read(void* p, size_t size, size_t count, void* f) {
	size_t n = size * count, left = son_ogg_end - son_ogg - ogg_at;
	(void)f;
	if(n > left)
		n = left;
	memcpy(p, son_ogg + ogg_at, n);
	ogg_at += n;
	return n / size;
}
static int ogg_seek(void* f, ogg_int64_t offset, int origin) {
	(void)f;
	ogg_at = (uint32_t)offset + (origin == SEEK_SET ? 0 : origin == SEEK_CUR ? ogg_at : (uint32_t)(son_ogg_end - son_ogg));
	return 0;
}
static int ogg_close(void* f) {
	(void)f;
	return 0;
}
static long ogg_tell(void* f) {
	(void)f;
	return ogg_at;
}
static void run_ogg(void) {
	static OggVorbis_File file;
	static const ov_callbacks calls = {ogg_read, ogg_seek, ogg_close, ogg_tell};
	int part;
	ogg_at = 0;
	if(ov_open_callbacks((void*)from, &file, NULL, 0, calls) < 0) {
		can_run = false;
		return;
	}
	while(ov_read(&file, (char*)to, 4096, &part) > 0) {
	}
	ov_clear(&file);
}
static void run_png(void) {
	SDL_Surface* image = IMG_Load_RW(SDL_RWFromMem(image_png, image_png_end - image_png), 1);
	if(image)
		SDL_FreeSurface(image);
	else
		can_run = false;
}
static void run_tga(void) {
	gfx_texture* image = gfx_tex_load_tga_from_buffer(tga, tga_size);
	if(image)
		gfx_tex_delete(image);
	else
		can_run = false;
}
static void run_alpha(void) {
	SDL_Rect at = {40, 40, 0, 0};
	SDL_BlitSurface(veil, NULL, target, &at);
}
static void run_alpha32(void) {
	SDL_Rect at = {40, 40, 0, 0};
	SDL_BlitSurface(halo, NULL, target, &at);
}
static void run_ttf(void) {
	static const SDL_Color white = {255, 255, 255, 0};
	SDL_Surface* text = TTF_RenderText_Blended(letters, "Meilleurs scores", white);
	if(text)
		SDL_FreeSurface(text);
	else
		can_run = false;
}
static void run_mix(void) {
	uint32_t i;
	for(i = 0; i < 4; i++)
		SDL_MixAudio(to, from + i * 8192, 4096, 100);
}

/* Fichiers : le programme lit son propre .app */
static void read_file(size_t size, uint32_t count) {
	FILE* file = fopen(MINE ".app", "rb");
	uint32_t i;
	if(!file) {
		can_run = false;
		return;
	}
	for(i = 0; i < count; i++)
		if((size_t)fread(to, 1, size, file) != size)
			can_run = false;
	fclose(file);
}
static void run_big_read(void) { read_file(65536, 4); }
static void run_small_reads(void) { read_file(16, 1000); }

static const struct {
	const char* name;
	void (*run)(void);
} tests[] = {
    {"Temoin processeur", run_cpu}, {"Temoin memoire", run_ram}, {"Affichage", run_flip}, {"Ecran d'une couleur", run_clear},
    {"Decor 320x240", run_background}, {"100 sprites 32x32", run_sprites}, {"10 textes", run_text},
    {"100 rectangles", run_rectangles}, {"100 lignes", run_lines}, {"50 triangles", run_triangles},
    {"Jeu 2D, 1 image", run_game}, {"Sphere 3D, 1 image", run_sphere}, {"1000 malloc et free", run_malloc},
    {"memcpy 64 Ko", run_memcpy}, {"memset 64 Ko", run_memset}, {"100 petits memcpy", run_small_copies},
    {"20 sprintf", run_sprintf}, {"768 calculs float", run_float}, {"256 divisions float", run_divide},
    {"16 sin et sqrt", run_maths}, {"MP3, 2 s de son", run_mp3}, {"OGG, 2 s de son", run_ogg}, {"Image PNG 320x240", run_png},
    {"Image TGA 320x240", run_tga}, {"SDL, voile 128x128", run_alpha}, {"SDL, halo 128x128", run_alpha32},
    {"SDL, un texte TTF", run_ttf}, {"SDL, 4 sons melanges", run_mix}, {"Lire 256 Ko", run_big_read},
    {"Lire 1000 x 16 octets", run_small_reads},
};
#define TESTS (sizeof tests / sizeof tests[0])
#define LINES 21 /* essais visibles à l'écran */
static uint32_t mine[TESTS], runs[TESTS], other[TESTS]; /* durées en centièmes de microseconde, 0 : pas d'essai */

static uint32_t next_step(void) { /* attend un changement de l'horloge, pour partir au début d'un pas */
	uint32_t t = OSTimeGet(), n;
	while((n = OSTimeGet()) == t) { /* rien */
	}
	return n;
}
static void measure(uint32_t test) {
	void (*run)(void) = tests[test].run;
	uint32_t batch = 1, total = 0, start, t, i;
	can_run = true;
	run();
	if(!can_run)
		return;
	/* Combien de tours entre deux regards sur l'heure ? Moins de deux millisecondes, si l'essai est court. */
	for(;; batch *= 2) {
		start = next_step();
		for(i = 0; i < batch; i++)
			run();
		if(OSTimeGet() != start)
			break;
	}
	batch = batch < 16 ? 1 : batch / 16;
	start = next_step();
	do {
		for(i = 0; i < batch; i++)
			run();
		total += batch;
		t = OSTimeGet() - start;
	} while(t < STEPS);
	mine[test] = (uint32_t)((uint64_t)t * STEP_TIME / total);
	runs[test] = total;
}

/* Résultats : une ligne par essai, « durée tours nom » */
static void save(void) {
	char line[80];
	uint32_t i;
	FILE* file = fopen(MINE ".txt", "wb");
	if(!file)
		return;
	for(i = 0; i < TESTS; i++) {
		sprintf(line, "%lu %lu %s\n", (unsigned long)mine[i], (unsigned long)runs[i], tests[i].name);
		fwrite(line, 1, strlen(line), file);
	}
	fclose(file);
}
static void load_other(void) {
	static char text[4096];
	FILE* file = fopen(OTHER ".txt", "rb");
	const char* s = text;
	uint32_t i;
	if(!file)
		return;
	text[fread(text, 1, sizeof text - 1, file)] = 0;
	fclose(file);
	for(i = 0; i < TESTS && *s; i++) {
		uint32_t t = 0;
		while(*s >= '0' && *s <= '9')
			t = 10 * t + *s++ - '0';
		other[i] = t;
		while(*s && *s++ != '\n') {
		}
	}
}
static void show_time(uint32_t x, uint32_t y, uint32_t t) {
	char text[32];
	if(t)
		sprintf(text, "%8lu.%lu", (unsigned long)(t / 100), (unsigned long)(t / 10 % 10));
	else
		strcpy(text, "         -");
	gfx_font_print(x, y, font, text);
}
static void show(uint32_t first, uint32_t count, const char* message) {
	uint32_t i;
	char text[64];
	gfx_render_target_clear(COLOR_BLACK);
	gfx_font_print(4, 0, font, "Microsecondes");
	gfx_font_print(200 - 6 * (sizeof VERSION - 1), 0, font, VERSION);
	gfx_font_print(266 - 6 * (sizeof OTHER_VERSION - 1), 0, font, OTHER_VERSION);
	for(i = first; i < count && i < first + LINES; i++) {
		uint32_t y = 12 + (i - first) * 10;
		gfx_font_print(4, y, font, (char*)tests[i].name);
		show_time(140, y, mine[i]);
		show_time(206, y, other[i]);
		if(mine[i] && other[i]) {
			uint32_t gain = (uint32_t)((uint64_t)other[i] * 100 / mine[i]);
			sprintf(text, "x%lu.%02lu", (unsigned long)(gain / 100), (unsigned long)(gain % 100));
			gfx_font_print(276, y, font, text);
		}
	}
	gfx_font_print(4, 229, font, (char*)message);
	display_flip(screen);
}

static bool prepare(void) {
	uint32_t i, x, y;
	fgl_texture *image = fgl_texture_create(320, 240), *planet = fgl_texture_create(256, 256);
	if(!image || !planet)
		return false;
	screen = display_create(320, 240, 320, DISPLAY_FILTER_NEAREST | DISPLAY_FORMAT_RGB565, image->data, NULL);
	if(!screen || !gfx_init(screen))
		return false;
	font = gfx_font_load_from_buffer(font_tga, font_tga_end - font_tga, COLOR_BLACK);
	ball = sprite_load_from_tga_buffer(sprite_tga, sprite_tga_end - sprite_tga, gfx_color_rgb(255, 0, 255));
	background = gfx_tex_allocate(320, 240);
	tga_size = 18 + 320 * 240 * 3;
	tga = malloc(tga_size);
	if(!font || !ball || !background || !tga)
		return false;
	gfx_font_color_set(font, COLOR_WHITE);
	show(0, 0, "Preparation...");
	memset(tga, 0, 18);
	tga[2] = 2, tga[12] = 320 & 255, tga[13] = 320 >> 8, tga[14] = 240, tga[16] = 24, tga[17] = 0x20;
	for(i = 0, y = 0; y < 240; y++)
		for(x = 0; x < 320; x++, i++) {
			((uint16_t*)background->address)[i] = gfx_color_rgb(x * 3 / 4, y, (x ^ y) & 255);
			tga[18 + 3 * i] = x ^ y, tga[19 + 3 * i] = y, tga[20 + 3 * i] = x * 3 / 4;
		}
	for(i = 0; i < 65536; i++) {
		planet->data[i] = gfx_color_rgb((i ^ i >> 8) & 255, i >> 8, i & 255);
		from[i] = i * 7;
	}
	for(i = 0; i < 256; i++)
		fa[i] = 1.5f + i, fb[i] = 0.75f + i * 0.01f;
	for(i = 0; i < 16; i++)
		da[i] = 0.1 + i * 0.35;

	fgl_draw_buffer_set(image);
	fgl_depth_buffer_set(depth);
	fgl_enable(FGL_DEPTH_TEST);
	fgl_matrix_mode_set(FGL_MATRIX_VIEWPORT);
	fgl_matrix_identity();
	fgl_viewport(0, 0, fgl_fix16_from_int(320), fgl_fix16_from_int(240));
	fgl_matrix_mode_set(FGL_MATRIX_PROJECTION);
	fgl_matrix_identity();
	fgl_perspective(fgl_fix16_pi >> 3, fgl_fix16_div(fgl_fix16_from_int(320), fgl_fix16_from_int(240)), fgl_fix16_one,
	    fgl_fix16_from_int(1024));
	fgl_matrix_mode_set(FGL_MATRIX_VIEW);
	fgl_matrix_identity();
	fgl_translate(0, 0, fgl_fix16_from_int(10));
	fgl_matrix_mode_set(FGL_MATRIX_MODEL);
	fgl_matrix_identity();
	fgl_scale(fgl_fix16_from_int(2), fgl_fix16_from_int(2), fgl_fix16_from_int(2));
	fgl_texture_bind(planet);
	fgl_enable(FGL_TEXTURE_2D);

	target = SDL_CreateRGBSurface(SDL_SWSURFACE, 320, 240, 16, 0xF800, 0x07E0, 0x001F, 0);
	veil = SDL_CreateRGBSurface(SDL_SWSURFACE, 128, 128, 16, 0xF800, 0x07E0, 0x001F, 0);
	halo = SDL_CreateRGBSurface(SDL_SWSURFACE, 128, 128, 32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000);
	if(!target || !veil || !halo || TTF_Init() < 0)
		return false;
	SDL_FillRect(target, NULL, 0x1234);
	SDL_FillRect(veil, NULL, 0xF81F);
	SDL_SetAlpha(veil, SDL_SRCALPHA, 100);
	for(y = 0; y < 128; y++)
		for(x = 0; x < 128; x++)
			((uint32_t*)((uint8_t*)halo->pixels + y * halo->pitch))[x] = (x * 2) << 24 | (y * 2) << 16 | (x ^ y);
	letters = TTF_OpenFontRW(SDL_RWFromMem(police_ttf, police_ttf_end - police_ttf), 1, 20);
	return letters != NULL;
}

int main(void) {
	uint32_t i, first = 0;
	control_init();
	if(!prepare())
		return EXIT_FAILURE;
	load_other();
	for(i = FIRST; i < LAST; i++) {
		show(i < LINES ? 0 : i + 1 - LINES, i + 1, "Essais en cours, ne rien toucher...");
		if(_sys_judge_event(NULL) < 0)
			break;
		measure(i);
	}
	save();
	first = TESTS > LINES ? TESTS - LINES : 0;
	show(first, TESTS, "Fini. Haut/bas : defiler. START : quitter");
	for(;;) {
		uint32_t was = first;
		OSTimeDly(2);
		if(_sys_judge_event(NULL) < 0)
			break;
		control_poll();
		if(control_check(CONTROL_BUTTON_START).pressed)
			break;
		if(control_just_pressed(CONTROL_DPAD_UP) && first)
			first--;
		if(control_just_pressed(CONTROL_DPAD_DOWN) && first + LINES < TESTS)
			first++;
		if(first != was)
			show(first, TESTS, "Fini. Haut/bas : defiler. START : quitter");
	}
	TTF_CloseFont(letters);
	TTF_Quit();
	SDL_FreeSurface(target);
	SDL_FreeSurface(veil);
	SDL_FreeSurface(halo);
	gfx_font_delete(font);
	gfx_term();
	display_delete(screen);
	control_term();
	return EXIT_SUCCESS;
}
