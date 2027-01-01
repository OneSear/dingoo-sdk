/* essai_images.app : des images à juger à l'œil, puis les touches. Chaque image montre les mêmes choses, dans un format, une taille ou
 * une façon de l'afficher qui n'a servi que dans le simulateur : un cadre blanc, trois bandes de couleur et leurs noms, quatre
 * dégradés, un rond ou un ovale, des traits penchés et un carré qui glisse. A : l'image est juste. B : elle est fausse, et le programme
 * demande ce qui ne va pas. START : quitter. Il note aussi le temps que prend chaque sorte d'image. */
#include "rapport.h"
#include <zlib.h>
#include <dingoo/keyboard.h>
#include <SDL.h>
#include <SDL_image.h>

static int good, bad;
static bool leaving;

/* ---- L'image d'essai, dessinée en RGB565 ---- */
#define SQUARE 16
static int band_y(int height) { return height - SQUARE - 4; } /* la bande où le carré glisse */
static void paint(const char* name, int number) {
	static const gfx_color colors[3] = {0xF800, 0x07E0, 0x001F};
	static char* const names[3] = {"ROUGE", "VERT", "BLEU"};
	int w = gfx_render_target->width, h = gfx_render_target->height, i, x, top, r;
	char title[64];
	gfx_render_target_clear(COLOR_BLACK);
	gfx_rect_draw(0, 0, w, h, COLOR_WHITE);
	snprintf(title, sizeof title, "%d. %s", number, name);
	gfx_font_color_set(font, COLOR_WHITE);
	gfx_font_print_center(4, font, title);
	gfx_font_print_center(14, font, "A:juste  B:faux");
	for(i = 0; i < 3; i++) {
		x = 4 + i * (w - 8) / 3;
		gfx_rect_fill_draw(x, 26, (w - 8) / 3 - 2, 12, colors[i]);
		gfx_font_color_set(font, i == 1 ? COLOR_BLACK : COLOR_WHITE);
		gfx_font_print(x + 4, 28, font, names[i]);
	}
	gfx_font_color_set(font, COLOR_WHITE);
	for(x = 4; x < w - 4; x++) {
		i = (x - 4) * 32 / (w - 8);
		gfx_line_draw(x, 42, x, 48, i << 11 | i << 6 | i);
		gfx_line_draw(x, 49, x, 55, i << 11);
		gfx_line_draw(x, 56, x, 62, i << 6);
		gfx_line_draw(x, 63, x, 69, i);
	}
	top = 74;
	r = (band_y(h) - 4 - top) / 2;
	if(r > w / 4 - 8)
		r = w / 4 - 8;
	if(r > 2)
		gfx_circle_draw(w / 4, top + r, r, COLOR_WHITE);
	for(i = 0; i < 5 && r > 2; i++)
		gfx_line_draw(w / 2, top, w - 8, top + i * (2 * r) / 4, i & 1 ? COLOR_YELLOW : COLOR_WHITE);
}

/* ---- La même dans le format de chaque image ---- */
enum { FIXED, LINES, FADE };
static const struct {
	const char* name;
	uint16_t width, height;
	uint32_t flags;
	int kind;
} images[] = {
    {"320x240", 320, 240, DISPLAY_FORMAT_RGB565, FIXED},
    {"320x224 lissee", 320, 224, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, FIXED},
    {"256x224 etiree", 256, 224, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH, FIXED},
    {"256x224 lissee", 256, 224, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, FIXED},
    {"256x224 palette", 256, 224, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, FADE},
    {"224x288 palette", 224, 288, DISPLAY_FORMAT_CLUT8 | DISPLAY_SIZE(192, 240) | DISPLAY_FILTER_LINEAR, FIXED},
    {"224x288 tournee", 224, 288, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH | DISPLAY_ROTATE | DISPLAY_FILTER_LINEAR, FIXED},
    {"PlayStation 512x240", 512, 240, DISPLAY_FORMAT_ABGR1555 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, FIXED},
    {"PlayStation 368x240", 368, 240, DISPLAY_FORMAT_ABGR1555 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, FIXED},
    {"Neo Geo 304x224", 304, 224, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR, FIXED},
    {"GBA 240x160", 240, 160, DISPLAY_FORMAT_ABGR1555 | DISPLAY_SIZE(320, 213) | DISPLAY_FILTER_LINEAR, FIXED},
    {"Game Boy 160x144", 160, 144, DISPLAY_FORMAT_RGB565 | DISPLAY_SIZE(240, 216) | DISPLAY_FILTER_LINEAR, FIXED},
    {"320x224 par lignes", 320, 224, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR | DISPLAY_LINES, LINES},
};
#define IMAGES ((int)(sizeof images / sizeof *images))

static uint8_t number_of[65536]; /* la place de chaque couleur dans la palette */
static uint16_t colors[256], palette[256] __attribute__((aligned(4)));
static int used;
static uint32_t convert(uint32_t color, uint32_t format) {
	int i;
	if(format == DISPLAY_FORMAT_ABGR1555)
		return color >> 11 | (color >> 1 & 0x3E0) | (color & 31) << 10;
	if(format != DISPLAY_FORMAT_CLUT8)
		return color;
	i = number_of[color];
	if(i < used && colors[i] == color)
		return i;
	if(used == 256)
		return 0;
	colors[used] = color;
	number_of[color] = used;
	return used++;
}
static void put(void* pixels, uint32_t format, uint32_t at, uint32_t value) {
	if(format == DISPLAY_FORMAT_CLUT8)
		((uint8_t*)pixels)[at] = value;
	else
		((uint16_t*)pixels)[at] = value;
}

/* A, B ou START. Renvoie 0 tant que rien n'est appuyé. */
static int answer(void) {
	control_poll();
	if(_sys_judge_event(NULL) < 0)
		leaving = true;
	if(control_check(CONTROL_BUTTON_START).pressed)
		leaving = true;
	if(leaving)
		return 'S';
	if(control_check(CONTROL_BUTTON_A).pressed && control_check(CONTROL_BUTTON_A).changed)
		return 'A';
	if(control_check(CONTROL_BUTTON_B).pressed && control_check(CONTROL_BUTTON_B).changed)
		return 'B';
	return 0;
}
static const char* const faults[] = {"Le cadre blanc est coupe ou absent", "Les couleurs sont fausses", "Des points ou des lignes en trop",
                                     "Elle scintille, se dechire ou laisse une trace", "Elle est deformee ou mal placee",
                                     "Ecran noir ou illisible", "Autre chose"};
#define FAULTS ((int)(sizeof faults / sizeof *faults))
static const char* ask(void) {
	int chosen = 0, i;
	while(!leaving) {
		gfx_render_target_clear(COLOR_BLACK);
		gfx_font_print(8, 20, font, "Qu'est-ce qui ne va pas ?");
		gfx_font_print(8, 200, font, "Haut et bas : choisir. A : valider.");
		for(i = 0; i < FAULTS; i++) {
			if(i == chosen)
				gfx_rect_fill_draw(4, 46 + i * 16, 312, 13, gfx_color_rgb(0, 0, 160));
			gfx_font_print(8, 48 + i * 16, font, (char*)faults[i]);
		}
		display_flip(screen);
		OSTimeDly(2);
		i = answer();
		if(i == 'A')
			break;
		if(control_check(CONTROL_DPAD_DOWN).pressed && control_check(CONTROL_DPAD_DOWN).changed)
			chosen = (chosen + 1) % FAULTS;
		if(control_check(CONTROL_DPAD_UP).pressed && control_check(CONTROL_DPAD_UP).changed)
			chosen = (chosen + FAULTS - 1) % FAULTS;
	}
	return faults[chosen];
}
static void judge(int key, const char* name, uint32_t us) {
	if(key == 'S')
		return;
	if(key == 'A') {
		good++;
		say("ok   %s : %lu us", name, (unsigned long)us);
		return;
	}
	bad++;
	say("FAUX %s : %lu us. %s", name, (unsigned long)us, ask());
}

static void show_image(int n) {
	int w = images[n].width, h = images[n].height, x, y, from, key = 0, last = 4;
	uint32_t format = images[n].flags & 15, size = format == DISPLAY_FORMAT_CLUT8 ? 1 : 2, i, spent = 0, count = 0, white, black;
	gfx_texture *master = gfx_tex_allocate(w, h), *target = gfx_render_target;
	uint8_t* pixels;
	display* d;
	if(!master) {
		say("FAUX %s : pas assez de memoire", images[n].name);
		bad++;
		return;
	}
	gfx_render_target_set(master);
	paint(images[n].name, n + 1);
	gfx_render_target_set(target);
	used = 0;
	black = convert(COLOR_BLACK, format);
	white = convert(COLOR_YELLOW, format);
	d = display_create(w, h, 0, images[n].flags, NULL, format == DISPLAY_FORMAT_CLUT8 ? palette : NULL);
	pixels = images[n].kind == LINES ? malloc(w * h * size) : d ? d->buffer : NULL;
	if(!d || !pixels) {
		say("FAUX %s : display_create() refuse", images[n].name);
		bad++;
		gfx_tex_delete(master);
		return;
	}
	for(i = 0; i < (uint32_t)(w * h); i++)
		put(pixels, format, i, convert(((uint16_t*)master->address)[i], format));
	gfx_tex_delete(master);
	for(i = 0; i < 256; i++)
		palette[i] = colors[i];
	while(!key) {
		uint32_t since, step = clock_us() / 16667;
		from = 4 + step * 2 % (w - 8 - SQUARE);
		for(y = band_y(h); y < band_y(h) + SQUARE; y++) { /* le carré : sa place d'avant redevient noire */
			for(x = last; x < last + SQUARE; x++)
				put(pixels, format, y * w + x, black);
			for(x = from; x < from + SQUARE; x++)
				put(pixels, format, y * w + x, white);
		}
		last = from;
		if(images[n].kind == FADE) { /* toutes les couleurs s'assombrissent, puis s'éclaircissent */
			uint32_t k = step / 4 % 32;
			k = k < 16 ? 32 - k : k;
			for(i = 0; i < 256; i++)
				palette[i] = (colors[i] >> 11) * k >> 5 << 11 | ((colors[i] >> 5 & 63) * k >> 5) << 5 | (colors[i] & 31) * k >> 5;
		}
		since = clock_us();
		for(y = 0; images[n].kind == LINES && y < h; y += 8)
			display_lines(d, y, 8, pixels + y * w * size);
		display_flip(d);
		spent += clock_us() - since;
		count++;
		OSTimeDly(1);
		key = answer();
	}
	if(images[n].kind == LINES)
		free(pixels);
	display_delete(d);
	judge(key, images[n].name, spent / count);
}

/* ---- DISPLAY_DIRECT : tout est redessiné à chaque image, dans la mémoire que l'écran lit ---- */
static void show_direct(void) {
	display* d = display_create(WIDTH, HEIGHT, 0, DISPLAY_FORMAT_RGB565 | DISPLAY_DIRECT, NULL, NULL);
	uint32_t spent = 0, count = 0;
	int key = 0;
	if(!d) {
		say("FAUX DISPLAY_DIRECT refuse");
		bad++;
		return;
	}
	gfx_term();
	gfx_init(d);
	while(!key) {
		uint32_t since = clock_us();
		paint("DISPLAY_DIRECT", IMAGES + 1);
		gfx_rect_fill_draw(4 + since / 16667 * 2 % (WIDTH - 8 - SQUARE), band_y(HEIGHT), SQUARE, SQUARE, COLOR_YELLOW);
		display_flip(d);
		gfx_render_target_swap();
		spent += clock_us() - since;
		count++;
		OSTimeDly(1);
		key = answer();
	}
	gfx_term();
	display_delete(d);
	gfx_init(screen);
	judge(key, "DISPLAY_DIRECT, dessin compris", spent / count);
}

/* ---- SDL ---- */
static int wait_answer(void) {
	int key = 0;
	while(!key) {
		OSTimeDly(2);
		key = answer();
	}
	return key;
}
/* Ouvre SDL, montre l'image avec deux tampons, et ferme tout : la console se figeait à la deuxième ouverture */
static void show_sdl(int w, int h, int number, const char* name) {
	gfx_texture *master = gfx_tex_allocate(w, h), *target = gfx_render_target;
	SDL_Surface* s;
	int key = 0, y;
	uint32_t spent = 0, count = 0;
	if(!master)
		return;
	gfx_render_target_set(master);
	paint(name, number);
	gfx_render_target_set(target);
	if(SDL_Init(SDL_INIT_VIDEO) < 0 || !(s = SDL_SetVideoMode(w, h, 16, SDL_HWSURFACE | SDL_DOUBLEBUF))) {
		say("FAUX %s : %s", name, SDL_GetError());
		bad++;
		gfx_tex_delete(master);
		return;
	}
	while(!key) {
		uint32_t since;
		SDL_Rect square = {4 + clock_us() / 16667 * 2 % (w - 8 - SQUARE), band_y(h), SQUARE, SQUARE};
		SDL_LockSurface(s);
		for(y = 0; y < h; y++)
			memcpy((uint8_t*)s->pixels + y * s->pitch, (uint16_t*)master->address + y * w, w * 2);
		SDL_UnlockSurface(s);
		SDL_FillRect(s, &square, 0xFFE0);
		since = clock_us();
		SDL_Flip(s);
		spent += clock_us() - since;
		count++;
		OSTimeDly(1);
		key = answer();
	}
	SDL_Quit();
	gfx_tex_delete(master);
	judge(key, name, spent / count);
}

/* Un PNG transparent : un disque orange au bord lisse, entouré d'un anneau à moitié transparent */
#define PNG 128
static uint8_t png[PNG * PNG * 4 + 1000];
static uint32_t png_size;
static void bytes(const void* p, uint32_t n) {
	memcpy(png + png_size, p, n);
	png_size += n;
}
static void be32(uint32_t v) {
	uint8_t b[4] = {v >> 24, v >> 16, v >> 8, v};
	bytes(b, 4);
}
static void chunk(const char* type, const void* data, uint32_t n) {
	uint32_t from;
	be32(n);
	from = png_size;
	bytes(type, 4);
	bytes(data, n);
	be32(crc32(0, png + from, n + 4));
}
static bool make_png(void) {
	uint8_t header[13] = {0, 0, 0, PNG, 0, 0, 0, PNG, 8, 6, 0, 0, 0};
	uint32_t raw_size = PNG * (PNG * 4 + 1);
	uLongf packed_size = PNG * PNG * 4;
	uint8_t *raw = malloc(raw_size), *packed = malloc(packed_size), *p = raw;
	int x, y;
	bool done = false;
	if(raw && packed) {
		for(y = 0; y < PNG; y++) {
			*p++ = 0;
			for(x = 0; x < PNG; x++) {
				int dx = 2 * x - PNG + 1, dy = 2 * y - PNG + 1, d = dx * dx + dy * dy; /* au carré, en demi-points */
				int edge = (90 * 90 - d) * 255 / 360, ring = (124 * 124 - d) * 128 / 500;
				int alpha = edge >= 255 ? 255 : edge > 128 ? edge : ring <= 0 ? 0 : ring > 128 ? 128 : ring;
				*p++ = 255;
				*p++ = edge > 0 ? 144 : 255;
				*p++ = edge > 0 ? 0 : 255;
				*p++ = alpha;
			}
		}
		if(compress(packed, &packed_size, raw, raw_size) == Z_OK) {
			png_size = 0;
			bytes("\x89PNG\r\n\x1a\n", 8);
			chunk("IHDR", header, 13);
			chunk("IDAT", packed, packed_size);
			chunk("IEND", "", 0);
			done = true;
		}
	}
	free(raw);
	free(packed);
	return done;
}
static void show_png(int number) {
	static const char name[] = "PNG transparents";
	gfx_texture *master = gfx_tex_allocate(WIDTH, HEIGHT), *target = gfx_render_target;
	SDL_PixelFormat f = {0};
	SDL_Surface *s, *image = NULL, *small = NULL;
	SDL_Rect left = {24, 84}, right = {168, 84};
	uint32_t since;
	char title[64];
	int x, y;
	if(!master)
		return;
	gfx_render_target_set(master);
	for(y = 0; y < HEIGHT; y += 16)
		for(x = 0; x < WIDTH; x += 16)
			gfx_rect_fill_draw(x, y, 16, 16, (x + y) & 16 ? gfx_color_rgb(0, 0, 160) : gfx_color_rgb(0, 96, 0));
	gfx_rect_fill_draw(0, 0, WIDTH, 76, COLOR_BLACK);
	snprintf(title, sizeof title, "%d. %s", number, name);
	gfx_font_print_center(4, font, title);
	gfx_font_print_center(20, font, "Deux disques orange presque pareils,");
	gfx_font_print_center(32, font, "chacun dans un anneau qui laisse voir le damier");
	gfx_font_print_center(56, font, "A:juste  B:faux");
	gfx_render_target_set(target);
	f.BitsPerPixel = 16;
	f.BytesPerPixel = 2;
	f.Amask = 0xF000;
	f.Rmask = 0x0F00;
	f.Gmask = 0x00F0;
	f.Bmask = 0x000F;
	f.Ashift = 12;
	f.Rshift = 8;
	f.Gshift = 4;
	f.Aloss = f.Rloss = f.Gloss = f.Bloss = 4;
	f.alpha = 255;
	if(make_png() && SDL_Init(SDL_INIT_VIDEO) >= 0 && (s = SDL_SetVideoMode(WIDTH, HEIGHT, 16, SDL_SWSURFACE))) {
		image = IMG_Load_RW(SDL_RWFromMem(png, png_size), 1);
		small = image ? SDL_ConvertSurface(image, &f, SDL_SWSURFACE | SDL_SRCALPHA) : NULL;
	}
	if(!image || !small) {
		say("FAUX %s : %s", name, SDL_GetError());
		bad++;
	}
	else {
		for(y = 0; y < HEIGHT; y++)
			memcpy((uint8_t*)s->pixels + y * s->pitch, (uint16_t*)master->address + y * WIDTH, WIDTH * 2);
		SDL_BlitSurface(image, NULL, s, &left);
		since = clock_us();
		SDL_BlitSurface(small, NULL, s, &right);
		since = clock_us() - since;
		SDL_Flip(s);
		x = wait_answer();
		SDL_FreeSurface(image);
		SDL_FreeSurface(small);
		SDL_Quit();
		judge(x, name, since);
	}
	gfx_tex_delete(master);
}

/* ---- Touches ---- */
static const struct {
	const char* name;
	uint8_t bit;
} keys[] = {{"HAUT", CONTROL_DPAD_UP},       {"BAS", CONTROL_DPAD_DOWN}, {"GAUCHE", CONTROL_DPAD_LEFT}, {"DROITE", CONTROL_DPAD_RIGHT},
            {"A", CONTROL_BUTTON_A},         {"B", CONTROL_BUTTON_B},    {"X", CONTROL_BUTTON_X},       {"Y", CONTROL_BUTTON_Y},
            {"L (gauche)", 8},               {"R (droite)", 29},         {"SELECT", CONTROL_BUTTON_SELECT},
            {"START", CONTROL_BUTTON_START}};
#define KEYS ((int)(sizeof keys / sizeof *keys))
/* Chaque touche est lue de deux façons : par le firmware, et par les broches du processeur, comme le fait control_direct(true) */
static void show_keys(void) {
	uint32_t whole = 0, direct = 0, firmware = 0, extra = 0, now, last = 0, stable = 0, mismatches = 0, since = clock_us(), held = 0;
	KEY_STATUS k;
	char line[64];
	int i;
	for(i = 0; i < KEYS; i++)
		whole |= 1u << keys[i].bit;
	while((direct & firmware & whole) != whole && clock_us() - since < 120000000) {
		if(_sys_judge_event(NULL) < 0)
			break;
		now = _kbd_read_now();
		_kbd_get_status(&k);
		direct |= now;
		firmware |= k.status;
		extra |= now & ~whole;
		stable = now == last ? stable + 1 : 0;
		if(stable == 10) /* rien n'a bougé depuis 100 ms : les deux lectures doivent dire la même chose */
			mismatches += (now & whole) != (k.status & whole);
		if(now != last)
			since = clock_us();
		last = now;
		held = now == ((1u << CONTROL_BUTTON_START) | (1u << CONTROL_BUTTON_SELECT)) ? held + 1 : 0;
		if(held > 100) /* START et SELECT pendant une seconde : passer */
			break;
		gfx_render_target_clear(COLOR_BLACK);
		gfx_font_print(8, 8, font, "Appuie sur chaque touche, une par une.");
		gfx_font_print(8, 20, font, "Sa ligne doit s'allumer, et aucune autre.");
		gfx_font_print(8, 222, font, "START + SELECT, une seconde : passer");
		for(i = 0; i < KEYS; i++) {
			int x = 8 + i / 6 * 156, y = 44 + i % 6 * 28;
			bool seen = direct & firmware & 1u << keys[i].bit;
			gfx_rect_fill_draw(x, y, 148, 22, now & 1u << keys[i].bit ? gfx_color_rgb(0, 160, 0) : gfx_color_rgb(40, 40, 40));
			snprintf(line, sizeof line, "%s%s", keys[i].name, seen ? " : vue" : "");
			gfx_font_print(x + 6, y + 7, font, line);
		}
		display_flip(screen);
		OSTimeDly(1);
	}
	if((direct & firmware & whole) == whole && !mismatches && !extra)
		good++;
	else
		bad++;
	say("%s les %d touches : %lu desaccords, broches en trop %08lx",
	    (direct & firmware & whole) == whole && !mismatches && !extra ? "ok  " : "FAUX", KEYS, (unsigned long)mismatches,
	    (unsigned long)extra);
	for(i = 0; i < KEYS; i++)
		if(!(direct & 1u << keys[i].bit) || !(firmware & 1u << keys[i].bit))
			say("     %s : %s", keys[i].name,
			    direct & 1u << keys[i].bit     ? "pas vue par le firmware"
			    : firmware & 1u << keys[i].bit ? "pas vue par les broches"
			                                   : "pas vue");
}

static const char* const help[] = {"Des images, a juger une par une.",
                                   "",
                                   "Chacune doit montrer :",
                                   " - un cadre blanc entier, tout autour",
                                   " - trois bandes, ROUGE, VERT et BLEU,",
                                   "   de la couleur que dit leur nom",
                                   " - quatre degrades sans cassure : du noir",
                                   "   au blanc, au rouge, au vert, au bleu",
                                   " - un rond ou un ovale, et cinq traits",
                                   " - un carre jaune qui glisse sans trace",
                                   "",
                                   "Aucun point egare, aucun scintillement.",
                                   "L'image 5 change de lumiere : c'est voulu.",
                                   "L'image 7 est couchee : c'est voulu.",
                                   "",
                                   "A : tout est la. B : quelque chose ne va",
                                   "pas. START : quitter.",
                                   "",
                                   "A : commencer"};

int main(void) {
	int i;
	if(!report_begin())
		return EXIT_FAILURE;
	gfx_render_target_clear(COLOR_BLACK);
	for(i = 0; i < (int)(sizeof help / sizeof *help); i++)
		gfx_font_print(8, 8 + i * 12, font, (char*)help[i]);
	display_flip(screen);
	while(wait_answer() == 'B');
	say("Les images du SDK, jugees a l'oeil");
	for(i = 0; i < IMAGES && !leaving; i++) {
		doing(images[i].name);
		show_image(i);
	}
	if(!leaving) {
		doing("DISPLAY_DIRECT");
		show_direct();
	}
	if(!leaving) {
		doing("SDL 160x120");
		show_sdl(160, 120, IMAGES + 2, "SDL 160x120");
	}
	if(!leaving) {
		doing("SDL 320x240, apres SDL_Quit()");
		show_sdl(320, 240, IMAGES + 3, "SDL 320x240");
	}
	if(!leaving) {
		doing("PNG transparents");
		show_png(IMAGES + 4);
	}
	if(!leaving) {
		doing("les touches");
		show_keys();
	}
	say("%d justes, %d FAUX", good, bad);
	while(answer()) /* START a pu servir pendant l'essai des touches */
		leaving = false, OSTimeDly(2);
	report_end();
	return EXIT_SUCCESS;
}
