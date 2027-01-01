/* Ce que partagent les programmes d'essai de la console : un rapport, montré à l'écran et écrit dans un fichier, à côté du
 * programme. REPORT, son nom, vient du Makefile. Il est écrit avant chaque essai : si la console se fige, sa dernière ligne dit
 * sur lequel. START : quitter. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dingoo/entry.h>
#include <dingoo/time.h>
#include <sml/control.h>
#include <sml/display.h>
#include <sml/graphics.h>
#define WIDTH  320
#define HEIGHT 240

asm("	.section .rodata\n	.align 5\nfont_tga:\n	.incbin \"font.tga\"\nfont_tga_end:\n	.text\n");
extern uint8_t font_tga[], font_tga_end[];
static display* screen;
static gfx_font* font;
static char report[6144];

/* Écrit le rapport dans le fichier, et ses 26 dernières lignes à l'écran, qui en montre 45 lettres */
static void show(void) {
	char line[64], *s, *next;
	int32_t y = 0;
	FILE* file = fopen(REPORT, "wb");
	if(file) {
		fwrite(report, 1, strlen(report), file);
		fclose(file);
	}
	if(!font)
		return;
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
static bool stopped(void) { /* la console s'éteint, ou START est appuyé */
	control_poll();
	return _sys_judge_event(NULL) < 0 || control_check(CONTROL_BUTTON_START).pressed;
}

/* L'écran, les touches et la police. Un programme peut les rendre, puis les reprendre. */
static void report_close(void) {
	gfx_font_delete(font);
	font = NULL;
	gfx_term();
	display_delete(screen);
	control_term();
}
static bool report_open(void) {
	control_init();
	screen = display_create(WIDTH, HEIGHT, WIDTH, DISPLAY_FORMAT_RGB565, NULL, NULL);
	if(!screen || !gfx_init(screen))
		return false;
	font = gfx_font_load_from_buffer(font_tga, font_tga_end - font_tga, COLOR_BLACK);
	if(!font)
		return false;
	gfx_font_color_set(font, COLOR_WHITE);
	return true;
}

static uint32_t report_since;
static bool report_begin(void) {
	report_since = clock_us();
	return report_open();
}
/* Attend START, puis rend tout */
static void report_end(void) {
	say("Fini en %lu s. START : quitter", (unsigned long)((clock_us() - report_since) / 1000000));
	do
		OSTimeDly(2);
	while(!stopped());
	report_close();
}
