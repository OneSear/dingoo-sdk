/* essai_endurance.app : cinq minutes de travail sans arrêt, comme un long moment de jeu.
 * Première partie, avec SML : toute la mémoire que malloc() veut bien donner est écrite, puis relue sans cesse, pendant que seize sons
 * jouent, que des images de 256 couleurs s'agrandissent avec et sans filtre, et que de petits blocs sont pris et rendus au hasard.
 * Seconde partie, avec SDL et SDL_mixer : une musique OGG, des bruitages, des images et des petits blocs.
 * Le programme contrôle lui-même la mémoire, les images et le son. À la fin, toute la mémoire doit être rendue.
 * Il est compilé avec -G256 : ses petites variables passent par le registre gp, y compris dans la tâche du son.
 * Dans le simulateur, SECONDS raccourcit les deux parties. */
#include "controle.h"
#include <malloc.h>
#include <math.h>
#include <dingoo/slcd.h>
#include <sml/sound.h>
#include <SDL.h>
#include <SDL_mixer.h>

#ifndef SECONDS
#define SECONDS 150 /* durée de chaque partie */
#endif
#define KB 1024

/* ---- Petits blocs : chacun garde ce qui y a été écrit ---- */
#define LIVE 700
static struct {
	uint8_t* data;
	uint16_t size;
	uint8_t value;
} live[LIVE];
static uint32_t block_errors, block_calls;
static void release_one(int k) {
	uint32_t i;
	for(i = 0; i < live[k].size; i++)
		block_errors += live[k].data[i] != (uint8_t)(live[k].value + i);
	free(live[k].data);
	live[k].data = NULL;
}
static void small_blocks(int count) {
	while(count--) {
		uint32_t i, r = rnd();
		int k = r % LIVE;
		block_calls++;
		if(live[k].data) {
			release_one(k);
			continue;
		}
		live[k].size = (r >> 10) % ((r >> 20 & 7) ? 120 : 1200) + 1;
		live[k].value = r >> 24;
		live[k].data = malloc(live[k].size);
		for(i = 0; live[k].data && i < live[k].size; i++)
			live[k].data[i] = live[k].value + i;
	}
}
static void release_all(void) {
	int k;
	for(k = 0; k < LIVE; k++)
		if(live[k].data)
			release_one(k);
}

/* ---- Toute la mémoire ---- */
#define PART   (64 * KB)
#define PARTS  400
#define SPARED 16 /* parts rendues : ce qu'il faut au reste du programme */
static uint32_t *part[PARTS], written_by[PARTS], parts, part_errors, checked;
static uint32_t pattern(uint32_t k, uint32_t i, uint32_t turn) { return (k * (PART / 4) + i) * 2654435761u ^ turn * 0x9E3779B9u; }
static void fill_part(uint32_t k, uint32_t turn) {
	uint32_t i, *p = part[k];
	written_by[k] = turn;
	for(i = 0; i < PART / 4; i++)
		p[i] = pattern(k, i, turn);
}
static void check_part(uint32_t k) {
	uint32_t i, *p = part[k], wrong = 0;
	for(i = 0; i < PART / 4; i++)
		if(p[i] != pattern(k, i, written_by[k])) {
			if(!wrong && !part_errors)
				say("FAUX premiere valeur changee a %p : %08lx, et non %08lx", (void*)(p + i), (unsigned long)p[i],
				    (unsigned long)pattern(k, i, written_by[k]));
			wrong++;
		}
	part_errors += wrong;
	checked++;
}
static void take_all(void) {
	uint32_t k;
	for(parts = 0; parts < PARTS && (part[parts] = malloc(PART)) != NULL; parts++) {
	}
	for(k = 0; k < SPARED && parts; k++)
		free(part[--parts]);
	for(k = 0; k < parts; k++)
		fill_part(k, 1);
}

/* ---- Sons ---- */
#define NOTE 2205 /* un dixième de seconde à 22 050 Hz */
static int16_t note16[NOTE], effect[NOTE * 4];
static uint8_t note8[NOTE];
static void make_sounds(void) {
	int i;
	for(i = 0; i < NOTE; i++) {
		note16[i] = (int16_t)(2500 * sin(i * 6.283185307 * 22 / NOTE)); /* 220 Hz */
		note8[i] = 128 + note16[i] / 256;
	}
	for(i = 0; i < NOTE * 4; i++)
		effect[i] = (int16_t)(6000 * sin(i * (0.45 - i * 0.00002)) * (NOTE * 4 - i) / (NOTE * 4));
}
static bool start_sounds(void) { /* quinze notes qui durent, et la place d'un bruitage */
	static const uint16_t rates[5] = {11025, 13891, 16538, 22050, 27781};
	int i, played = 0;
	if(!sound_init())
		return false;
	sound_volume_set(40);
	for(i = 0; i < 15; i++) {
		sound_t s = {i & 1 ? (int16_t*)note8 : note16, NOTE, rates[i % 5] * (1 + i / 10), i & 1 ? 8 : 16, 1, 0};
		played += sound_play(s, true) != 0;
	}
	return played == 15;
}

/* ---- Images de 256 couleurs ---- */
#define SHAPES 16
static uint8_t waves[256];
static uint16_t palette[256] __attribute__((aligned(4)));
static void draw_shape(uint8_t* to, int n) { /* des vagues qui avancent */
	int x, y;
	for(y = 0; y < 224; y++) {
		int a = waves[(y * 2 + n * 16) & 255] + n * 16;
		for(x = 0; x < 256; x++)
			*to++ = waves[(x + a) & 255] + waves[(y + x / 2 - n * 16) & 255];
	}
}
static uint32_t shown(void) { /* somme de contrôle de ce que l'écran montre */
	const uint32_t* p = lcd_get_frame();
	uint32_t i, s = 2166136261u;
	for(i = 0; i < WIDTH * HEIGHT / 2; i++)
		s = (s ^ p[i]) * 16777619u;
	return s;
}

static void with_sml(void) {
	static uint32_t sum[2][SHAPES];
	static bool known[2][SHAPES];
	uint32_t since, turn = 1, k = 0, images = 0, wrong = 0, next = 0, i, before = malloc_available(), late, quiet, us;
	display* view[2];
	int f;
	doing("premiere partie : memoire, sons, images");
	for(f = 0; f < 2; f++)
		view[f] = display_create(256, 224, 0, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH | (f ? DISPLAY_FILTER_LINEAR : 0), NULL, palette);
	if(!check(view[0] && view[1] && start_sounds(), "deux images et quinze sons"))
		return;
	take_all();
	say("     memoire prise par malloc() : %lu Ko", (unsigned long)(parts * PART / KB));
	doing("premiere partie : memoire, sons, images");
	listen();
	since = clock_us();
	while(clock_us() - since < SECONDS * 1000000u && !stopped()) {
		int n = images % SHAPES;
		f = images / SHAPES % 2;
		draw_shape(view[f]->buffer, n);
		display_flip(view[f]);
		i = shown();
		if(!known[f][n])
			known[f][n] = true, sum[f][n] = i;
		else
			wrong += sum[f][n] != i;
		images++;
		for(i = 0; i < 3 && parts; i++) {
			check_part(k);
			fill_part(k, turn + 1);
			if(++k == parts)
				k = 0, turn++;
		}
		small_blocks(200);
		if(clock_us() - since >= next) { /* un bruitage toutes les demi-secondes */
			sound_t s = {effect, NOTE * 4, 22050, 16, 1, 0};
			sound_play(s, false);
			next += 500000;
		}
		OSTimeDly(1);
	}
	us = clock_us() - since;
	late = holes;
	quiet = silence;
	sound_term();
	for(i = 0; i < parts; i++) {
		check_part(i);
		free(part[i]);
	}
	release_all();
	for(f = 0; f < 2; f++)
		display_delete(view[f]);
	display_flip(screen);
	say("     %lu images en %lu s, memoire relue %lu fois", (unsigned long)images, (unsigned long)(us / 1000000),
	    (unsigned long)(parts ? checked / parts : 0));
	check(!part_errors, "memoire : %lu valeurs changees", (unsigned long)part_errors);
	check(!wrong, "images : %lu fausses", (unsigned long)wrong);
	check(!late, "son : %lu trous, %lu us de silence", (unsigned long)late, (unsigned long)quiet);
	check(!block_errors, "petits blocs : %lu pris ou rendus, %lu octets faux", (unsigned long)block_calls, (unsigned long)block_errors);
	check(before < malloc_available() + 64 * KB, "memoire rendue, a %ld octets pres", (long)before - (long)malloc_available());
}

static void with_sdl(void) {
	uint32_t since, images = 0, next = 0, late, quiet, us, before = malloc_available(), calls = block_calls;
	SDL_Surface *s, *sprite;
	Mix_Music* music;
	Mix_Chunk* chunk;
	doing("seconde partie : SDL et SDL_mixer");
	if(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0 || !(s = SDL_SetVideoMode(WIDTH, HEIGHT, 16, SDL_HWSURFACE | SDL_DOUBLEBUF))
	   || Mix_OpenAudio(44100, AUDIO_S16SYS, 2, 2048) < 0) {
		check(false, "SDL : %s", SDL_GetError());
		SDL_Quit();
		return;
	}
	music = Mix_LoadMUS("ode.ogg");
	chunk = Mix_QuickLoad_RAW((Uint8*)effect, sizeof effect);
	sprite = SDL_CreateRGBSurface(SDL_SWSURFACE, 64, 64, 32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000);
	if(!music || !chunk || !sprite || Mix_PlayMusic(music, -1) < 0)
		check(false, "ode.ogg manque a cote du programme, ou est refuse : %s", Mix_GetError());
	else {
		int x, y;
		for(y = 0; y < 64; y++)
			for(x = 0; x < 64; x++) {
				int d = (2 * x - 63) * (2 * x - 63) + (2 * y - 63) * (2 * y - 63), a = (62 * 62 - d) / 8;
				((uint32_t*)((uint8_t*)sprite->pixels + y * sprite->pitch))[x] = (a < 0 ? 0u : a > 255 ? 255u : (uint32_t)a) << 24 |
				                                                                 0xFF8000 | x * 4;
			}
		listen();
		since = clock_us();
		while(clock_us() - since < SECONDS * 1000000u && !stopped()) {
			int i;
			SDL_FillRect(s, NULL, images / 8 & 31);
			for(i = 0; i < 12; i++) {
				SDL_Rect at = {128 + (int)(waves[(images + i * 20) & 255]) * 2 - 128, 88 + waves[(images * 2 + i * 31) & 255] - 64};
				SDL_BlitSurface(sprite, NULL, s, &at);
			}
			SDL_Flip(s);
			images++;
			small_blocks(200);
			if(clock_us() - since >= next) {
				Mix_PlayChannel(-1, chunk, 0);
				next += 500000;
			}
			SDL_Delay(10);
		}
		us = clock_us() - since;
		late = holes;
		quiet = silence;
		say("     SDL : %lu images en %lu s", (unsigned long)images, (unsigned long)(us / 1000000));
		check(!late, "son de SDL_mixer : %lu trous, %lu us de silence", (unsigned long)late, (unsigned long)quiet);
	}
	release_all();
	Mix_HaltMusic();
	Mix_HaltChannel(-1);
	if(music)
		Mix_FreeMusic(music);
	if(chunk)
		Mix_FreeChunk(chunk);
	if(sprite)
		SDL_FreeSurface(sprite);
	Mix_CloseAudio();
	SDL_Quit();
	check(!block_errors, "petits blocs : %lu pris ou rendus, %lu octets faux", (unsigned long)(block_calls - calls),
	      (unsigned long)block_errors);
	check(before < malloc_available() + 64 * KB, "memoire rendue, a %ld octets pres", (long)before - (long)malloc_available());
}

int main(void) {
	int i;
	if(!report_begin())
		return EXIT_FAILURE;
	say("Endurance : %d s, sans rien toucher", 2 * SECONDS);
	for(i = 0; i < 256; i++) {
		waves[i] = (uint8_t)(64 + 63 * sin(i * 6.283185307 / 256));
		palette[i] = gfx_color_rgb(128 + 127 * sin(i * 0.0245), 128 + 127 * sin(i * 0.0245 + 2), 128 + 127 * sin(i * 0.0245 + 4));
	}
	make_sounds();
	with_sml();
	with_sdl();
	say("%d justes, %d FAUX", good, bad);
	say("Ouvre ensuite, depuis le menu, un livre,");
	say("une musique et une video : tout doit marcher.");
	while(stopped() && _sys_judge_event(NULL) >= 0)
		OSTimeDly(1);
	report_end();
	return EXIT_SUCCESS;
}
