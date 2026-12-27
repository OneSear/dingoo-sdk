/* Touches : le firmware les relit 20 ms après le premier appui, puis toutes les 20 ms ; _kbd_read_now() et control_direct()
 * lisent les broches du processeur. Le petit firmware appuie sur A après 1 s, puis sur d'autres touches. */
#include "bench.h"
#include <stdio.h>
#include <dingoo/keyboard.h>
#include <dingoo/time.h>
#include <sml/control.h>

static void ok(const char* what, long got, long wanted) {
	char s[200];
	if(got == wanted)
		sprintf(s, "%s : ok\n", what);
	else
		sprintf(s, "%s : FAUX (obtenu %ld, attendu %ld)\n", what, got, wanted);
	out(2, s);
}

int main(int argc, char** argv) {
	u32 ms, seen_firmware = 0, seen_pins = 0, first[2] = {0, 0}, last[2] = {0, 0}, differ = 0, a_poll = 0, a_direct = 0;
	u32 start = BENCH_NOW;
	char s[200];
	control_init();
	/* Une lecture par milliseconde pendant 2,2 s */
	for(ms = 0; ms < 2200; ms++) {
		KEY_STATUS k;
		u32 pins;
		udelay(1000 - (BENCH_NOW - start) % 1000);
		_kbd_get_status(&k);
		pins = _kbd_read_now();
		seen_firmware |= k.status;
		seen_pins |= pins;
		differ += k.status != pins;
		if(pins >> CONTROL_BUTTON_A & 1) {
			if(!first[1])
				first[1] = BENCH_NOW - start;
			last[1] = BENCH_NOW - start;
		}
		if(k.status >> CONTROL_BUTTON_A & 1) {
			if(!first[0])
				first[0] = BENCH_NOW - start;
			last[0] = BENCH_NOW - start;
		}
		/* La SML : par défaut l'état du firmware, puis les broches */
		if(ms == 1500)
			control_direct(true);
		control_poll();
		if(control_just_pressed(CONTROL_BUTTON_A) || control_just_pressed(CONTROL_BUTTON_START)) {
			if(ms < 1500)
				a_poll++;
			else
				a_direct++;
		}
	}
	sprintf(s, "touches vues par le firmware : %08x, sur les broches : %08x\n", (unsigned)seen_firmware, (unsigned)seen_pins);
	out(2, s);
	ok("les memes touches des deux facons", seen_firmware == seen_pins && seen_pins != 0, 1);
	sprintf(s, "A enfonce pendant 100 ms : vu par le firmware de %u a %u ms, sur les broches de %u a %u ms\n",
	        (unsigned)(first[0] / 1000), (unsigned)(last[0] / 1000), (unsigned)(first[1] / 1000), (unsigned)(last[1] / 1000));
	out(2, s);
	/* 20 ms après l'appui, vu à la lecture suivante : une par milliseconde */
	ok("retard du firmware a l'appui, entre 20 et 23 ms", (first[0] - first[1]) / 1000 >= 20 && (first[0] - first[1]) / 1000 <= 23, 1);
	sprintf(s, "lectures ou les deux different, sur 2 200 : %u\n", (unsigned)differ);
	out(2, s);
	ok("control_poll() : appuis vus avec l'etat du firmware", a_poll > 0, 1);
	ok("control_poll() apres control_direct(true) : appuis vus sur les broches", a_direct > 0, 1);
	/* Aucune touche ne change : le cas de presque toutes les images */
	start = CYC();
	for(ms = 0; ms < 100; ms++)
		control_poll();
	row("control_poll(), rien ne change, moyenne de 100", (CYC() - start) / 100);
	control_term();
	return 0;
}
