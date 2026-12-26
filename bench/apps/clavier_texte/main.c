/* Clavier à l'écran (smlgui) : ses variables ne se mélangent pas à celles du programme, la longueur maximale du texte est respectée,
 * un long texte défile avec le curseur, vrtkey_init() et vrtkey_term() peuvent être appelées deux fois, et la police rangée sur
 * 1 bit par pixel donne les mêmes images. Et control_lock() ignore les touches pendant la durée demandée. */
#include "bench.h"
#include <stdio.h>
#include <string.h>
#include <dingoo/keyboard.h>
#include <dingoo/ucos2.h>
#include <sml/display.h>
#include <sml/graphics.h>
#include <sml/control.h>
#include <sml/timer.h>
#include <smlgui/vrtkey.h>
static char line[200];
static display* screen;
extern KEY_STATUS _control_status[2]; /* les touches, telles que control_poll() les a lues */

extern uint32_t _control_lock;        /* durée qui reste à attendre */

/* Des variables comme en a un programme ordinaire */
gfx_font* font = (gfx_font*)0x1234;
int state = 0x11223344, width = 1000, height = 2000, cursorPosition = 3, caps = 4;

static void check(const char* name, int32_t got, int32_t want) {
	if(got == want)
		sprintf(line, "%s : ok\n", name);
	else
		sprintf(line, "%s : FAUX (obtenu %d, attendu %d)\n", name, (int)got, (int)want);
	out(2, line);
}
static void check_text(const char* name, const char* got, const char* want) {
	if(!strcmp(got, want))
		sprintf(line, "%s : ok\n", name);
	else
		sprintf(line, "%s : FAUX (obtenu \"%.60s\", attendu \"%.60s\")\n", name, got, want);
	out(2, line);
}

static int press(int key) {
	int r;
	_control_status[1].status = 0;
	_control_status[0].status = 1u << key;
	r = vrtkey_update();
	_control_status[0].status = 0;
	return r;
}
static void press_many(int key, int n) {
	while(n--)
		press(key);
}
static void open(char* text, int size) {
	vrtkey_open(text, size, true);
	vrtkey_update(); /* la première mise à jour ne lit pas les touches */
}
static u32 image(void) {
	OSTimeDly(1);
	gfx_render_target_clear(gfx_color_rgb(0, 0, 60));
	vrtkey_draw();
	return crc(screen->buffer, 320 * 240 * 2);
}

static void variables(void) {
	check("variable font du programme", (int)font, 0x1234);
	check("variable state du programme", state, 0x11223344);
	check("variable width du programme", width, 1000);
	check("variable height du programme", height, 2000);
	check("variable cursorPosition du programme", cursorPosition, 3);
	check("variable caps du programme", caps, 4);
}

static void limits(void) {
	static char s[400];
	static const struct {
		int size, before, keys, after;
	} t[] = {{8, 0, 20, 7}, {8, 7, 20, 7}, {8, 10, 20, 10}, {1, 0, 5, 0}, {256, 0, 270, 255}, {300, 0, 320, 299}};
	char name[100];
	int i;
	for(i = 0; i < (int)(sizeof t / sizeof *t); i++) {
		memset(s, 0, sizeof s);
		memset(s, 'x', t[i].before);
		open(s, t[i].size);
		press_many(CONTROL_BUTTON_A, t[i].keys);
		sprintf(name, "limite de %d, texte de %d, %d touches : longueur", t[i].size, t[i].before, t[i].keys);
		check(name, strlen(s), t[i].after);
	}
	/* Effacer tout, puis au milieu */
	strcpy(s, "abcdef");
	open(s, 8);
	press_many(CONTROL_TRIGGER_LEFT, 2);
	press(CONTROL_BUTTON_X);
	check_text("effacer au milieu", s, "abcef");
	press_many(CONTROL_BUTTON_X, 9);
	check_text("effacer tout ce qui precede", s, "ef");
}

#define SHOWN 34 /* caractères dans le champ */
static void scrolling(void) {
	static const char all[] = "The quick brown fox jumps over the lazy dog 0123456789";
	char s[64], part[SHOWN + 1];
	u32 c, want;
	int i, n = sizeof all - 1, bad = 0;
	part[SHOWN] = 0;

	/* Curseur au bout : les 34 derniers caractères, comme s'il n'y avait qu'eux */
	memcpy(part, all + n - SHOWN, SHOWN);
	open(part, sizeof part);
	want = image();
	strcpy(s, all);
	open(s, sizeof s);
	check("long texte, curseur au bout : la fin du texte est montree", image() == want, 1);

	/* Le curseur recule jusqu'au début : le texte défile, le curseur reste dans le champ */
	press_many(CONTROL_TRIGGER_LEFT, n);
	c = image();
	memcpy(part, all, SHOWN);
	open(part, sizeof part);
	press_many(CONTROL_TRIGGER_LEFT, SHOWN);
	check("curseur au debut : le debut du texte est montre", c == image(), 1);

	/* À chaque position, rien n'est dessiné à droite du champ ni à sa gauche */
	strcpy(s, all);
	open(s, sizeof s);
	for(i = 0; i <= n; i++) {
		const gfx_color* p = (const gfx_color*)screen->buffer;
		int x, y;
		image();
		for(y = 0; y < 240; y++)
			for(x = 0; x < 320; x++)
				if(x < 55 || x > 265) /* le clavier a 210 pixels de large, au milieu */
					bad += p[y * 320 + x] != gfx_color_rgb(0, 0, 60);
		press(CONTROL_TRIGGER_LEFT);
	}
	check("pixels hors du clavier", bad, 0);
	WARMRUN(c, vrtkey_draw());
	row("vrtkey_draw(), texte de 54 caracteres", c);
}

/* Toutes les touches, en minuscules et en majuscules, avec un texte court : mêmes images qu'avec la police d'origine */
static void images(void) {
	char s[30] = "abc";
	u32 sum = 0;
	int page, x, y;
	open(s, sizeof s);
	for(page = 0; page < 2; page++) {
		for(y = 0; y < 4; y++, press(CONTROL_DPAD_DOWN))
			for(x = 0; x < 11; x++, press(CONTROL_DPAD_RIGHT)) {
				if(x < 10)
					press(CONTROL_BUTTON_A);
				if((x & 1) == 0)
					sum = sum * 31 + image();
				if(x == 10)
					press_many(CONTROL_BUTTON_X, 8);
			}
		press(CONTROL_DPAD_LEFT);
		press_many(CONTROL_DPAD_DOWN, 2);
		press(CONTROL_BUTTON_A); /* Caps */
		press(CONTROL_DPAD_RIGHT);
		press_many(CONTROL_DPAD_DOWN, 2);
	}
	check("48 images du clavier, somme de controle", sum, 0xA6C30562); /* celle de la police en 16 bits par pixel */
}

static void lock(void) {
	u32 from;
	control_poll();
	from = OSTimeGet();
	control_lock(timer_resolution / 2);
	do {
		OSTimeDly(1);
		control_poll();
	} while(_control_lock != 0);
	from = OSTimeGet() - from;
	check("control_lock(timer_resolution / 2) : 500 ms, a 20 ms pres", from >= 48 && from <= 52, 1);
}

int main(void) {
	u32 c;
	screen = display_create(320, 240, 320, DISPLAY_FORMAT_RGB565, NULL, NULL);
	control_init();
	gfx_init(screen);
	lock();
	c = CYC();
	check("vrtkey_init()", vrtkey_init(VRTKEY_MODE_WITHTEXTFIELD), 1);
	row("vrtkey_init()", CYC() - c);
	variables();
	limits();
	scrolling();
	images();
	check("vrtkey_init(), une seconde fois", vrtkey_init(VRTKEY_MODE_WITHTEXTFIELD), 1);
	images();
	vrtkey_term();
	vrtkey_draw();
	check("vrtkey_term() ferme le clavier", vrtkey_isopen(), 0);
	vrtkey_term();
	check("vrtkey_init() apres deux vrtkey_term()", vrtkey_init(VRTKEY_MODE_WITHTEXTFIELD), 1);
	images();
	variables();
	return 0;
}
