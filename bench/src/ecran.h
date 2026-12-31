/* Montrer l'image de l'écran depuis un autre endroit. Le firmware garde son adresse dans une variable, relue à chaque envoi.
 * Dans les dix versions qui ont été lues, lcd_get_frame() appelle, à sa onzième instruction, une fonction qui ne fait que lire
 * cette variable, et la fonction qui suit lcd_get_cframe() donne l'adresse des 384 Ko réservés à la sortie télé. */
#ifndef ECRAN_H
#define ECRAN_H
#include <stdbool.h>
#include <stdint.h>
#include <dingoo/slcd.h>
extern void* lcd_get_cframe(void);
#define IMAGE      (320 * 240 * 2)
#define TELEVISION 0x60000

static uint32_t word(uint32_t place) { return *(volatile uint32_t*)place; }
static bool code(uint32_t place) { return place >> 29 == 4 && place % 4 == 0; }
/* Où mène une instruction j (2) ou jal (3) */
static uint32_t jump(uint32_t place, uint32_t type) {
	return code(place) && word(place) >> 26 == type ? 0x80000000 | word(place) << 6 >> 4 : 0;
}
/* L'adresse que forme une fonction du firmware faite de lui, jr, et de cette instruction */
static uint32_t formed(uint32_t place, uint32_t last) {
	if(!code(place) || word(place) >> 16 != 0x3C02 || word(place + 4) != 0x03E00008 || word(place + 8) >> 16 != last)
		return 0;
	return (word(place) << 16) + (int16_t)word(place + 8);
}
static uint32_t screen_place, screen_room; /* la variable, et la mémoire de la télé */
/* Renvoie false si ces instructions ne sont pas celles attendues : il ne faut alors toucher à rien */
static bool screen_find(void) {
	uint32_t get = jump((uint32_t)lcd_get_frame, 2), television = jump((uint32_t)lcd_get_cframe, 2);
	screen_place = get ? formed(jump(get + 0x28, 3), 0x8C42) : 0;                /* lw */
	screen_room  = television ? formed(television + 0x18, 0x2442) : 0; /* addiu */
	return screen_place && screen_room && screen_room % 4096 == 0 && word(screen_place) == (uint32_t)_lcd_get_frame();
}
static void screen_set(uint32_t image) { *(volatile uint32_t*)screen_place = image; }
#endif
