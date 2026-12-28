/* Contrôle, sur la console, des instructions SIMD du processeur (MXU) que le SDK emploie : le banc ne les a vues que dans un
 * simulateur. Ce programme vérifie :
 * 1. que le firmware les permet : c'est la réponse de mxu_usable() ;
 * 2. que chacune donne ce que croit le simulateur : mêmes calculs que src/t_mxu.c, même référence ;
 * 3. que les bibliothèques font les mêmes images et le même son avec elles qu'avec leurs boucles ordinaires, et en combien de temps ;
 * 4. que tout reste juste pendant que des sons jouent : le firmware doit garder les registres de chaque tâche.
 * Il dure une minute environ. Il montre ses résultats et les écrit dans essai_simd.txt, à côté de lui. Ce fichier est écrit avant
 * chaque essai : si la console se fige, sa dernière ligne dit sur lequel. START : quitter.
 * Dans le simulateur, REPEATS, IMAGES et SPARE raccourcissent les essais. */

/* La réponse de la bibliothèque s'appelle ici firmware_allows(). Toutes reçoivent à la place celle que ce programme choisit. */
#define mxu_usable firmware_allows
#include "../../dingoo_sdk/src/libc/mxu.c"
#undef mxu_usable
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <dingoo/entry.h>
#include <dingoo/slcd.h>
#include <dingoo/time.h>
#include <sml/control.h>
#include <sml/display.h>
#include <sml/graphics.h>
#include <sml/sound.h>
#include <SDL.h>
static volatile bool simd;
bool mxu_usable(void);
bool mxu_usable(void) { return simd; }

/* Le test mxu_codes du banc. Ce qu'il écrit va dans un texte, et non au simulateur. */
#define out  bench_out
#define outu bench_outu
#define outx bench_outx
#include "../src/bench.h"
#undef out
#undef outu
#undef outx
static char codes[4096];
static void out(int fd, const char* s) { strcat(codes, s); }
static void outu(int fd, u32 v, int w) { sprintf(codes + strlen(codes), "%lu", (unsigned long)v); }
static void outx(int fd, u32 v) { sprintf(codes + strlen(codes), "%08lx", (unsigned long)v); }
static void doing(const char* what);
static void next_code(const char* text, bool first) {
	(void)OSTimeGet(); /* le petit firmware du banc arrête un programme qui calcule trop longtemps sans rien lui demander */
	if(first)
		doing(text);
}
#define NEXT next_code
#define main test_codes
#include "../src/t_mxu.c"
#undef main
asm("	.section .rodata\n	.align 5\nfont_tga:\n	.incbin \"font.tga\"\nfont_tga_end:\n"
    "codes_good:\n	.incbin \"mxu_codes.txt\"\n	.byte 0\n	.text\n");
extern uint8_t font_tga[], font_tga_end[];
extern const char codes_good[];

#ifndef REPEATS
#define REPEATS 20  /* tours chronométrés de chaque essai */
#define IMAGES  40  /* images comparées, de chaque sorte, pendant que les sons jouent */
#define SPARE   200 /* durée de la mesure du son, en pas d'horloge */
#endif
#define WIDTH  320
#define HEIGHT 240
#define SIZE   (WIDTH * HEIGHT * 2) /* ce que fait chaque essai, en octets */
#define SOUNDS 16

static display* screen;
static gfx_font* font;
static char report[4096];
static union {
	uint8_t bytes[WIDTH * HEIGHT * 4];
	uint16_t halves[WIDTH * HEIGHT * 2];
	uint32_t words[WIDTH * HEIGHT];
} source __attribute__((aligned(32)));
static uint16_t palette[256] __attribute__((aligned(4))), good[WIDTH * HEIGHT] __attribute__((aligned(32)));

/* Écrit le rapport dans le fichier, et ses 26 dernières lignes à l'écran, qui en montre 45 lettres */
static void show(void) {
	char line[64], *s, *next;
	int32_t y = 0;
	FILE* file = fopen("essai_simd.txt", "wb");
	if(file) {
		fwrite(report, 1, strlen(report), file);
		fclose(file);
	}
	gfx_render_target_clear(COLOR_BLACK);
	for(s = report; *s; s++)
		y -= *s == '\n' ? 9 : 0;
	for(s = report, y = y < -234 ? y + 234 : 0; (next = strchr(s, '\n')); s = next + 1, y += 9) {
		snprintf(line, sizeof line, "%.*s", (int)(next - s), s);
		if(y >= 0)
			gfx_font_print(2, y, font, line);
	}
	display_flip(screen);
}
/* Ajoute une ligne au rapport */
static size_t kept; /* sa longueur, sans la ligne de doing() */
static void say(const char* format, ...) {
	va_list list;
	va_start(list, format);
	vsnprintf(report + kept, sizeof report - kept - 1, format, list);
	va_end(list);
	strcat(report, "\n");
	kept = strlen(report);
	show();
}
/* Ce que le programme va faire, sur une dernière ligne que la prochaine remplace */
static void doing(const char* what) {
	snprintf(report + kept, sizeof report - kept, "En cours : %s\n", what);
	show();
}

static uint32_t clock_us(void) { /* en microsecondes */
	(void)OSTimeGet(); /* le petit firmware du banc ne fait avancer l'heure que lorsqu'on l'appelle */
	return GetTickCount();
}

/* ---- Essais ---- */
enum { SML, BLIT, VEIL, VIDEO, MIX };
static const struct {
	const char* name;
	uint8_t kind;
	uint16_t width, height;
	uint32_t format; /* SML : drapeaux de display_create(). BLIT : bits par point */
	uint32_t red;    /* BLIT : bits du rouge */
} tests[] = {
    {"Palette 256x224", SML, 256, 224, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH},
    {"Palette 256x224 filtre", SML, 256, 224, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR},
    {"Palette 160x120", SML, 160, 120, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH},
    {"RGBA5551 256x224", SML, 256, 224, DISPLAY_FORMAT_RGBA5551 | DISPLAY_STRETCH},
    /* scale.c affiche sans SIMD les tailles qu'il connaît, sauf si l'image est retournée */
    {"RGB565 304x224 filtre", SML, 304, 224, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR},
    {"RGB565 320x224 envers", SML, 320, 224, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR | DISPLAY_VFLIP},
    {"RGB888 320x240", SML, 320, 240, DISPLAY_FORMAT_RGB888},
    {"RGBA8888 320x240", SML, 320, 240, DISPLAY_FORMAT_RGBA8888},
    {"SDL, palette", BLIT, 320, 240, 8, 0},
    {"SDL, BGR555", BLIT, 320, 240, 15, 0x1F},
    {"SDL, 24 bits", BLIT, 320, 240, 24, 0xFF},
    {"SDL, 32 bits", BLIT, 320, 240, 32, 0xFF0000},
    {"SDL, video YV12", VIDEO, 320, 240},
    {"SDL, voile", VEIL, 320, 240},
    {"SDL, 0,8 s de son", MIX},
};
#define TESTS (sizeof tests / sizeof tests[0])

static display* shown;
static SDL_Surface *from, *target, *window;
static SDL_Overlay* video;

/* Des dégradés avec un peu de bruit, toujours le même, de 1 à 4 octets par point */
static void paint(uint32_t width, uint32_t height, uint32_t bytes) {
	uint32_t x, y, i = 0;
	rs_ = 0x12345678;
	for(y = 0; y < height; y++)
		for(x = 0; x < width; x++, i++) {
			uint32_t noise = rnd() >> 4, c = (x * 255 / width | (y * 255 / height) << 8 | ((x ^ y) & 255) << 16) ^ (noise & 0xFF070707);
			if(bytes == 1)
				source.bytes[i] = (x * 16 / width | (y * 16 / height) << 4) ^ (noise & 0x11);
			else if(bytes == 2)
				source.halves[i] = (c & 0xF8) << 8 | (c >> 5 & 0x7E0) | c >> 19;
			else if(bytes == 3)
				memcpy(source.bytes + 3 * i, &c, 3);
			else
				source.words[i] = c;
		}
}
/* Prépare un essai et rend l'adresse de ce qu'il fait, ou NULL. Les bibliothèques choisissent alors leurs boucles. */
static uint16_t* begin(uint32_t n) {
	static const uint8_t sizes[] = {[DISPLAY_FORMAT_CLUT8] = 1, [DISPLAY_FORMAT_RGB565] = 2, [DISPLAY_FORMAT_RGBA5551] = 2,
	    [DISPLAY_FORMAT_RGB888] = 3, [DISPLAY_FORMAT_RGBA8888] = 4};
	uint32_t w = tests[n].width, h = tests[n].height, bits = tests[n].format, red = tests[n].red, i;
	switch(tests[n].kind) {
	case SML:
		paint(w, h, sizes[bits & 15]);
		shown = display_create(w, h, w, bits, source.bytes, palette);
		return shown ? _lcd_get_frame() : NULL;
	case BLIT:
		paint(w, h, (bits + 7) / 8);
		from = SDL_CreateRGBSurfaceFrom(source.bytes, w, h, bits, w * ((bits + 7) / 8), red,
		    bits == 8 ? 0 : bits == 15 ? 0x3E0 : 0xFF00, bits == 8 ? 0 : bits == 15 ? 0x7C1F ^ red : 0xFF00FF ^ red, 0);
		if(from && bits == 8) {
			SDL_Color colors[256];
			for(i = 0; i < 256; i++)
				colors[i].r = i * 17, colors[i].g = i, colors[i].b = 255 - i;
			SDL_SetColors(from, colors, 0, 256);
		}
		return from ? target->pixels : NULL;
	case VEIL:
		paint(w, h, 2);
		from = SDL_CreateRGBSurfaceFrom(source.bytes, w, h, 16, w * 2, 0xF800, 0x7E0, 0x1F, 0);
		if(from)
			SDL_SetAlpha(from, SDL_SRCALPHA, 60);
		return from ? target->pixels : NULL;
	case VIDEO:
		if(SDL_Init(SDL_INIT_VIDEO) < 0)
			return NULL;
		window = SDL_SetVideoMode(WIDTH, HEIGHT, 16, SDL_SWSURFACE);
		video = window ? SDL_CreateYUVOverlay(w, h, SDL_YV12_OVERLAY, window) : NULL;
		if(!video) {
			SDL_Quit();
			return NULL;
		}
		paint(w, h, 1);
		for(i = 0; i < h; i++)
			memcpy(video->pixels[0] + i * video->pitches[0], source.bytes + i * w, w);
		for(i = 0; i < h / 2; i++) {
			memcpy(video->pixels[1] + i * video->pitches[1], source.bytes + i * w, w / 2);
			memcpy(video->pixels[2] + i * video->pitches[2], source.bytes + i * w + w / 2, w / 2);
		}
		return window->pixels;
	default:
		paint(WIDTH, HEIGHT, 2);
		return target->pixels;
	}
}
static void once(uint32_t n) {
	SDL_Rect all = {0, 0, WIDTH, HEIGHT};
	switch(tests[n].kind) {
	case SML: display_flip(shown); break;
	case VIDEO: SDL_DisplayYUVOverlay(video, &all); break;
	case MIX: SDL_MixAudio(target->pixels, source.bytes, SIZE, 40); break;
	default: SDL_BlitSurface(from, NULL, target, NULL);
	}
}
static void end(uint32_t n) {
	switch(tests[n].kind) {
	case SML: display_delete(shown); break;
	case VIDEO:
		SDL_FreeYUVOverlay(video);
		SDL_Quit();
		break;
	case MIX: break;
	default: SDL_FreeSurface(from);
	}
}

/* Fait un essai plusieurs fois. Rend la durée moyenne en microsecondes, et le nombre de valeurs différentes de celles d'avant. */
static uint32_t turns(uint32_t n, bool with, uint32_t* wrong) {
	uint32_t i, total = 0, since;
	uint16_t* made;
	simd = with;
	*wrong = SIZE / 2;
	made = begin(n);
	if(!made)
		return 0;
	memset(made, 0x55, SIZE);
	for(i = 0; i <= REPEATS; i++) {
		OSTimeDly(2); /* l'image d'avant est partie vers l'écran, et le système ne fera rien pendant les 10 ms qui viennent */
		since = clock_us();
		once(n);
		if(i) /* le premier tour prépare des tables */
			total += clock_us() - since;
	}
	if(!with)
		memcpy(good, made, SIZE);
	for(i = *wrong = 0; i < SIZE / 2; i++)
		*wrong += made[i] != good[i];
	end(n);
	return total / REPEATS;
}

/* ---- Son ---- */
static int16_t* tone;
static bool play(void) { /* un accord : 16 sons stéréo de 16 bits à 44,1 kHz, chacun à une autre place de la mémoire */
	uint32_t i, frames = 22000 + (SOUNDS - 1) * 2000;
	sound_t s = {NULL, 22000, 44100, 16, 2};
	tone = malloc(frames * 4);
	if(!tone || !sound_init())
		return false;
	for(i = 0; i < frames; i++) {
		int32_t left = i % 200, right = i % 250;
		tone[2 * i] = (left < 100 ? left : 200 - left) * 18 - 900;
		tone[2 * i + 1] = (right < 125 ? right : 250 - right) * 14 - 875;
	}
	sound_volume_set(40);
	for(i = 0; i < SOUNDS; i++) {
		s.sample_data = tone + i * 4000;
		if(!sound_play(s, true))
			return false;
	}
	OSTimeDly(20);
	return true;
}
static uint32_t spare(void) { /* ce que les autres tâches laissent à celle-ci : tours d'une boucle de 10 000 cycles */
	uint32_t n = 0, start = OSTimeGet(), now;
	while((now = OSTimeGet()) == start) { /* rien */
	}
	do {
		uint32_t left = 5000;
		asm volatile(".set push\n.set noreorder\n1:	bnez	%0, 1b\n	addiu	%0, %0, -1\n.set pop" : "+r"(left));
		n++;
	} while(OSTimeGet() - now < SPARE);
	return n;
}

static bool stopped(void) { /* la console s'éteint, ou START est appuyé */
	control_poll();
	return _sys_judge_event(NULL) < 0 || control_check(CONTROL_BUTTON_START).pressed;
}

static void check(void) {
	uint32_t i, n, same = 0, lines = 0, bad = 0, settings, since, first, alone, wrong;
	const char *a = codes, *b = codes_good;

	/* 1. Le firmware, et deux valeurs que le document demande */
	say("Instructions SIMD : essai sur la console");
	say("Memoire libre : %lu Ko", (unsigned long)(malloc_available() / 1024));
	OSTimeDly(3);
	since = clock_us();
	_lcd_set_frame();
	first = clock_us() - since;
	_lcd_set_frame();
	since = clock_us() - since - first;
	say("Envoi a l'ecran : %lu puis %lu microsecondes%s", (unsigned long)first, (unsigned long)since,
	    _ticks_fine() ? "" : " (pas d'horloge fine)");
	simd = firmware_allows();
	settings = _mxu_control();
	say("Le firmware les permet : %s (reglages %08lx)", simd ? "oui" : "NON", (unsigned long)settings);
	if(!simd) {
		say("Le SDK garde ses boucles ordinaires");
		return;
	}

	/* 2. Les instructions */
	test_codes();
	asm volatile("S32I2M xr16, %0" : : "r"(settings));
	for(; *b; b += n) {
		n = strchr(b, '\n') - b + 1;
		lines++;
		if(!strncmp(a, b, n))
			same++;
		else
			say("  FAUX : %.*s", (int)(n - 1), a);
		a += strcspn(a, "\n");
		a += *a != 0;
	}
	say("Instructions justes : %lu sur %lu", (unsigned long)same, (unsigned long)lines);

	/* 3. Les bibliothèques, avec et sans */
	say("Microsecondes                sans  avec  gain");
	for(i = 0; i < TESTS && !stopped(); i++) {
		uint32_t without, with, gain;
		char mistakes[48] = "";
		doing(tests[i].name);
		without = turns(i, false, &wrong);
		with = turns(i, true, &wrong);
		gain = with ? without * 100 / with : 0;
		if(wrong)
			sprintf(mistakes, "  %lu valeurs fausses", (unsigned long)wrong);
		bad += wrong != 0;
		say("%-5s%-22s %5lu %5lu %2lu,%02lu%s", wrong ? "FAUX" : "ok", tests[i].name, (unsigned long)without, (unsigned long)with,
		    (unsigned long)(gain / 100), (unsigned long)(gain % 100), mistakes);
	}

	/* 4. Avec des sons */
	doing("16 sons");
	alone = spare();
	if(!play()) {
		sound_term();
		free(tone);
		say("Pas de son : etape 4 impossible");
		return;
	}
	simd = false;
	first = spare();
	simd = true;
	since = spare();
	first = first < alone ? (uint32_t)((uint64_t)(alone - first) * 1000 / alone) : 0;
	since = since < alone ? (uint32_t)((uint64_t)(alone - since) * 1000 / alone) : 0;
	say("16 sons : %lu,%lu puis %lu,%lu %% du processeur", (unsigned long)(first / 10), (unsigned long)(first % 10),
	    (unsigned long)(since / 10), (unsigned long)(since % 10));
	for(i = lines = same = 0; i < TESTS && !stopped(); i++) {
		uint16_t* made;
		if(tests[i].kind == VEIL || tests[i].kind == MIX) /* chaque tour ajoute au précédent */
			continue;
		doing(tests[i].name);
		simd = false;
		made = begin(i);
		if(!made)
			continue;
		once(i);
		memcpy(good, made, SIZE);
		end(i);
		simd = true;
		made = begin(i);
		if(!made)
			continue;
		for(n = 0; n < IMAGES; n++) {
			once(i);
			lines++;
			same += !memcmp(made, good, SIZE);
		}
		end(i);
	}
	sound_term();
	free(tone);
	say("Pendant les sons : %lu images justes sur %lu", (unsigned long)same, (unsigned long)lines);
	say(bad || same != lines ? "Des resultats sont FAUX" : "Tout est juste");
}

int main(void) {
	uint32_t i, since = clock_us();
	control_init();
	screen = display_create(WIDTH, HEIGHT, WIDTH, DISPLAY_FORMAT_RGB565, NULL, NULL);
	target = SDL_CreateRGBSurface(SDL_SWSURFACE, WIDTH, HEIGHT, 16, 0xF800, 0x7E0, 0x1F, 0);
	if(!screen || !target || !gfx_init(screen))
		return EXIT_FAILURE;
	font = gfx_font_load_from_buffer(font_tga, font_tga_end - font_tga, COLOR_BLACK);
	if(!font)
		return EXIT_FAILURE;
	gfx_font_color_set(font, COLOR_WHITE);
	for(i = 0; i < 256; i++)
		palette[i] = gfx_color_rgb(i * 17 & 255, i, 255 - i);
	check();
	say("Fini en %lu s. START : quitter", (unsigned long)((clock_us() - since) / 1000000));
	do
		OSTimeDly(2);
	while(!stopped());
	SDL_FreeSurface(target);
	gfx_font_delete(font);
	gfx_term();
	display_delete(screen);
	control_term();
	return EXIT_SUCCESS;
}
