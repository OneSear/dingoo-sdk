/* essai_frequence.app : le processeur plus vite que le firmware ne le règle. À chaque fréquence, le programme calcule, relit la
 * mémoire, redessine l'écran, joue un son, écrit un fichier et le relit, puis compare tout à ce qu'il obtient à 336 MHz.
 * Au-delà de 360 MHz, qui est la fréquence du firmware pour les vidéos, il demande d'abord. À la fin, il remet 336 MHz.
 * Dans le simulateur, SECONDS raccourcit chaque étape, et ANSWER répond tout seul. */
#include "controle.h"
#include <malloc.h>
#include <jz4740/cpu.h>
#include <sml/sound.h>

#ifndef SECONDS
#define SECONDS 30 /* durée de l'essai à chaque fréquence */
#endif
#define KB   1024
#define PART (64 * KB)
#define BIG  (2048 * KB) /* mémoire relue */
#define LONG (1024 * KB) /* taille du fichier */

static uint32_t *big, reference, work_us;
static bool leaving;

static uint32_t compute(void) { /* 2 ms de calcul : multiplications, décalages, cache */
	static uint32_t table[512];
	uint32_t i, s = 1;
	for(i = 0; i < 60000; i++) {
		s = s * 1103515245u + 12345u;
		table[s >> 23] ^= s;
		s += table[(s >> 11) & 511] >> 3;
	}
	for(i = 0; i < 512; i++)
		s = (s ^ table[i]) * 16777619u, table[i] = 0;
	return s;
}
static uint32_t word(uint32_t i, uint32_t turn) { return (i + 1) * 2654435761u ^ turn * 0x9E3779B9u; }

static bool wait_start(const char* question) { /* vrai si l'utilisateur veut continuer */
	int i;
#ifdef ANSWER
	return true;
#endif
	gfx_render_target_clear(COLOR_BLACK);
	gfx_font_print(8, 90, font, (char*)question);
	gfx_font_print(8, 120, font, "A : essayer. START : arreter la.");
	display_flip(screen);
	for(i = 0; ; i++) {
		OSTimeDly(2);
		control_poll();
		if(_sys_judge_event(NULL) < 0 || (control_check(CONTROL_BUTTON_START).pressed && i > 10))
			return false;
		if(control_check(CONTROL_BUTTON_A).pressed && i > 10)
			return true;
	}
}

/* Une étape : rend faux si une des épreuves a échoué */
static void step(uint32_t core, uint32_t bus) {
	static int16_t wave[100];
	sound_t tone = {wave, 100, 44100, 16, 1, 0};
	uintptr_t now_core = 0, now_memory = 0;
	uint32_t since, turn = 0, at = 0, wrong_work = 0, wrong_memory = 0, wrong_file = 0, files = 0, images = 0, spent = 0, runs = 0;
	uint32_t i, written = 0, late, quiet, *part = malloc(PART);
	char name[48];
	FILE* f = NULL;
	if(core != 336000000) {
		snprintf(name, sizeof name, "%lu MHz", (unsigned long)(core / 1000000));
		doing(name);
		if(!(bus ? cpu_clock_set_bus(core, bus) : cpu_clock_set(core))) {
			check(false, "%lu MHz : refuse", (unsigned long)(core / 1000000));
			free(part);
			return;
		}
	}
	cpu_clock_get(&now_core, &now_memory);
	snprintf(name, sizeof name, "%lu / %lu MHz", (unsigned long)(now_core / 1000000), (unsigned long)(now_memory / 1000000));
	for(i = 0; i < 100; i++) /* 441 Hz, en triangle */
		wave[i] = (i < 50 ? (int)i * 2 - 49 : 149 - (int)i * 2) * 100;
	if(!part || !sound_init()) {
		check(false, "%s : pas de son", name);
		free(part);
		return;
	}
	sound_play(tone, true);
	listen();
	since = clock_us();
	while(clock_us() - since < SECONDS * 1000000u && !leaving) {
		uint32_t t = clock_us(), x = images * 3 % (WIDTH - 40);
		char line[64];
		if(compute() != reference)
			wrong_work++;
		spent += clock_us() - t;
		runs++;
		for(i = 0; i < 32 * KB; i++, at = (at + 1) % (BIG / 4)) { /* 128 Ko relus, puis récrits */
			if(!at)
				turn++;
			wrong_memory += big[at] != word(at, turn - 1);
			big[at] = word(at, turn);
		}
		gfx_render_target_clear(gfx_color_rgb(0, 0, 64));
		gfx_rect_fill_draw(x, 120, 40, 40, COLOR_YELLOW);
		for(i = 0; i < 8; i++)
			gfx_line_draw(0, i * 30, WIDTH - 1, HEIGHT - 1 - i * 30, COLOR_WHITE);
		gfx_font_print(8, 20, font, name);
		snprintf(line, sizeof line, "%lu s", (unsigned long)((clock_us() - since) / 1000000));
		gfx_font_print(8, 36, font, line);
		gfx_font_print(8, 200, font, "L'image et la note doivent rester stables.");
		display_flip(screen);
		images++;
		/* le fichier : une partie par image, écrite puis relue */
		if(!f && written == 0)
			f = fopen("essai_frequence.tmp", "wb");
		if(f && written < LONG) {
			for(i = 0; i < PART / 4; i++)
				part[i] = word(written / 4 + i, files + 7);
			if(fwrite(part, 1, PART, f) != PART)
				wrong_file++;
			written += PART;
			if(written == LONG) {
				if(fclose(f))
					wrong_file++;
				f = fopen("essai_frequence.tmp", "rb");
			}
		} else if(f) {
			if(fread(part, 1, PART, f) != PART)
				wrong_file++;
			for(i = 0; i < PART / 4; i++)
				wrong_file += part[i] != word((written - LONG) / 4 + i, files + 7);
			written += PART;
			if(written == 2 * LONG) {
				fclose(f);
				f = NULL;
				written = 0;
				files++;
			}
		} else {
			wrong_file++;
			written = 0;
		}
		leaving = stopped();
	}
	late = holes;
	quiet = silence;
	sound_term();
	if(f)
		fclose(f);
	remove("essai_frequence.tmp");
	free(part);
	for(i = 0; i < BIG / 4; i++) /* la mémoire repart d'un contenu connu */
		big[i] = word(i, 0);
	if(!runs)
		return;
	if(core == 336000000)
		work_us = spent / runs;
	check(!wrong_work && !wrong_memory && !wrong_file && !late, "%s : %lu images, %lu fichiers", name, (unsigned long)images,
	      (unsigned long)files);
	say("     calcul en %lu us (x%u,%02u)", (unsigned long)(spent / runs), HUNDREDTHS(work_us, spent / runs));
	if(wrong_work || wrong_memory || wrong_file || late)
		say("     calculs %lu, memoire %lu, fichier %lu, trous du son %lu, soit %lu us", (unsigned long)wrong_work,
		    (unsigned long)wrong_memory, (unsigned long)wrong_file, (unsigned long)late, (unsigned long)quiet);
}

int main(void) {
	static const struct {
		uint32_t core, bus;
	} steps[] = {{336000000, 0}, {360000000, 0}, {396000000, 0}, {420000000, 0}, {432000000, 112000000}};
	uintptr_t core = 0, memory = 0;
	char question[64];
	uint32_t i;
	if(!report_begin())
		return EXIT_FAILURE;
	say("Frequence du processeur : %d s par etape", SECONDS);
	big = malloc(BIG);
	if(!big)
		check(false, "pas assez de memoire");
	for(i = 0; big && i < BIG / 4; i++)
		big[i] = word(i, 0);
	reference = compute();
	for(i = 0; big && i < sizeof steps / sizeof *steps && !leaving; i++) {
		if(steps[i].core > 360000000) {
			snprintf(question, sizeof question, "%lu MHz ? Au pire, la console se fige.", (unsigned long)(steps[i].core / 1000000));
			if(!wait_start(question))
				break;
		}
		step(steps[i].core, steps[i].bus);
	}
	cpu_clock_reset();
	cpu_clock_get(&core, &memory);
	check(core >= 330000000 && core <= 342000000, "retour a %lu / %lu MHz", (unsigned long)(core / 1000000),
	      (unsigned long)(memory / 1000000));
	free(big);
	say("%d justes, %d FAUX", good, bad);
	while(stopped() && _sys_judge_event(NULL) >= 0)
		OSTimeDly(1);
	report_end();
	return EXIT_SUCCESS;
}
