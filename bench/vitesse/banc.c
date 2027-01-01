/* essai_banc.app : les petites applications du banc (bench/apps), l'une après l'autre, sur la console et sans simulateur. Elles
 * contrôlent des milliers de résultats : calculs, fichiers, images, sons, tâches.
 *
 * BATCH, qui vient du Makefile, est la liste de ces applications : TEST(adpcm_sml) TEST(fgl_dessin)... La fonction main() de
 * chacune s'y appelle banc_<nom>. Leurs variables sans valeur initiale sont toutes au même endroit, batch_memory, que ce
 * programme remplit de zéros avant chaque application : voir la règle de essai_banc.app dans le Makefile.
 *
 * REPORT reçoit une ligne par application, et DETAIL tout ce qu'elles écrivent. Si l'une d'elles fige la console, ou la fait
 * s'arrêter sur une erreur, il suffit de relancer ce programme : il la note, et continue avec la suivante. */
#include "rapport.h"
#include <malloc.h>
#include <unistd.h>
#include <dingoo/cache.h>
#include <SDL_mixer.h>
#include <fgl/fgl.h>
#include <sml/mtaudio.h>
#include <sml/sound.h>

#define TEST(name) extern int banc_##name(int, char**);
BATCH
#undef TEST
enum { NOT_RUN, STOPPED, DONE };
#define TEST(name) {#name, banc_##name, NOT_RUN},
static struct {
	const char* name;
	int (*run)(int, char**);
	int state, right, wrong, seconds;
} tests[] = {BATCH};
#define TESTS ((int)(sizeof tests / sizeof *tests))
extern uint8_t batch_memory[], batch_memory_end[];

/* Une application est seule, d'habitude : elle peut laisser ses réglages en s'arrêtant. Ici, une autre la suit, qui doit trouver tout
 * comme au début. Les sauts vers le firmware, d'abord, dont certaines détournent une fonction : ils sont copiés au début. */
extern uint32_t batch_jumps[], batch_jumps_end[];
static uint32_t* jumps;
static void restore_jumps(void) {
	size_t size = (batch_jumps_end - batch_jumps) * sizeof *jumps;
	if(!jumps) {
		jumps = malloc(size);
		if(jumps)
			memcpy(jumps, batch_jumps, size);
	} else if(memcmp(batch_jumps, jumps, size)) {
		memcpy(batch_jumps, jumps, size);
		__dcache_writeback_all();
		__icache_invalidate_all();
	}
}
/* Puis l'image où dessine SML, son son, les fonctions données à SDL_mixer, qui restent quand on le ferme, et les réglages de la 3D */
static void clean(void) {
	int i;
	restore_jumps();
	gfx_render_target_set(NULL);
	sound_term();
	mtaudio_stream_term();
	mtaudio_term();
	Mix_HookMusic(NULL, NULL);
	Mix_HookMusicFinished(NULL);
	Mix_ChannelFinished(NULL);
	Mix_SetPostMix(NULL, NULL);
	fgl_draw_buffer_set(NULL);
	fgl_depth_buffer_set(NULL);
	fgl_clear_color(0);
	fgl_clear_depth(0xFFFF);
	fgl_disable(FGL_TEXTURE_2D);
	fgl_disable(FGL_DEPTH_TEST);
	fgl_disable(FGL_CULL_FACE);
	fgl_enable(FGL_TRANSFORM);
	fgl_enable(FGL_CLIP);
	fgl_color_set(FGL_COLOR_WHITE);
	fgl_texture_bind(NULL);
	for(i = 0; i <= FGL_MATRIX_LAST; i++) {
		fgl_matrix_mode_set(i);
		fgl_matrix_identity();
	}
	fgl_matrix_mode_set(FGL_MATRIX_PROJECTION);
}

static char home[256]; /* le dossier du programme */
/* Ajoute du texte à la fin de DETAIL */
static char text[32768];
static size_t written;
static void flush(void) {
	FILE* file;
	chdir(home);
	file = written ? fopen(DETAIL, "ab") : NULL;
	if(file) {
		fwrite(text, 1, written, file);
		fclose(file);
	}
	written = 0;
}
static int right, wrong;
static char line[256];
static size_t length;
static void add(const char* s, size_t size) {
	for(; size--; s++) {
		if(written == sizeof text)
			flush();
		text[written++] = *s;
		if(*s != '\n') {
			if(length < sizeof line - 1)
				line[length++] = *s;
			continue;
		}
		line[length] = '\0';
		if(strstr(line, "FAUX"))
			wrong++;
		else if(length > 2 && !strcmp(line + length - 3, " ok"))
			right++;
		length = 0;
	}
}
static void note(const char* format, ...) {
	char s[256];
	va_list list;
	va_start(list, format);
	vsnprintf(s, sizeof s, format, list);
	va_end(list);
	add(s, strlen(s));
}

/* Ce que les applications demandent au simulateur : voir bench.h */
#define UNCACHED(address) ((void*)((uint32_t)(address) | 0xA0000000))
long console_call(long n, long a, long b, long c) {
	switch(n) {
		case 4004: /* écrire */
			add((const char*)b, c);
			return c;
		case 9001: /* cycles écoulés */
			return GetTickCount() * 336; /* sans OSTimeGet() : le petit firmware du banc croirait à une attente sans fin */
		case 9002: /* vider les caches */
			__dcache_writeback_all();
			__icache_invalidate_all();
			return 0;
		case 9007: /* copier sans passer par le cache */
			memcpy(UNCACHED(a), UNCACHED(b), c);
			return 0;
	}
	note("appel %ld inconnu : FAUX\n", n);
	return 0;
}

static int find(const char* name, size_t size) {
	int i;
	for(i = 0; i < TESTS; i++)
		if(strlen(tests[i].name) == size && !memcmp(tests[i].name, name, size))
			return i;
	return -1;
}
/* Relit DETAIL : ce qu'un lancement précédent a déjà fait. « ## nom » quand une application commence, « == nom justes faux
 * secondes » quand elle se termine, « == tout » à la fin. Renvoie vrai si tout était fini. */
static bool resume(void) {
	char s[256];
	int i;
	bool whole = false;
	FILE* file = fopen(DETAIL, "rb");
	if(!file)
		return false;
	while(fgets(s, sizeof s, file)) {
		if(!memcmp(s, "== tout", 7))
			whole = true;
		if(memcmp(s, "## ", 3) && memcmp(s, "== ", 3))
			continue;
		i = find(s + 3, strcspn(s + 3, " \r\n"));
		if(i < 0)
			continue;
		tests[i].state = *s == '#' ? STOPPED : DONE;
		if(*s == '=')
			sscanf(s + 3 + strlen(tests[i].name), "%d %d %d", &tests[i].right, &tests[i].wrong, &tests[i].seconds);
	}
	fclose(file);
	return whole;
}
static void result(int i) {
	if(tests[i].state == STOPPED)
		say("%-20s ARRET", tests[i].name);
	else if(tests[i].wrong)
		say("%-20s%5d justes, %d FAUX", tests[i].name, tests[i].right, tests[i].wrong);
	else
		say("%-20s%5d justes", tests[i].name, tests[i].right);
}

int main(int argc, char** argv) {
	int i, count = 0, good = 0, bad = 0, stops = 0;
	uint32_t since;
	size_t before;
	if(!getcwd(home, sizeof home))
		strcpy(home, ".");
	if(!report_begin())
		return EXIT_FAILURE;
	if(resume()) {
		remove(DETAIL);
		for(i = 0; i < TESTS; i++)
			tests[i].state = NOT_RUN;
	}
	say("Les essais du banc, sur la console");
	clean();
	for(i = 0; i < TESTS; i++) {
		if(tests[i].state == NOT_RUN) {
			char what[64];
			snprintf(what, sizeof what, "%s (%d sur %d)", tests[i].name, i + 1, TESTS);
			doing(what);
			if(stopped())
				break;
			report_close();
			note("## %s\n", tests[i].name);
			flush();
			memset(batch_memory, 0, batch_memory_end - batch_memory);
			right = wrong = 0;
			before = malloc_available();
			since = clock_us();
			tests[i].run(argc, argv);
			since = clock_us() - since;
			clean();
			if(length)
				add("\n", 1);
			tests[i].state = DONE;
			tests[i].right = right;
			tests[i].wrong = wrong;
			tests[i].seconds = (since + 500000) / 1000000;
			if(malloc_available() != before)
				note("-- memoire libre : %lu, puis %lu\n", (unsigned long)before, (unsigned long)malloc_available());
			note("== %s %d %d %d\n", tests[i].name, right, wrong, tests[i].seconds);
			flush();
			if(!report_open())
				return EXIT_FAILURE;
		}
		result(i);
		count++;
		good += tests[i].right;
		bad += tests[i].wrong;
		stops += tests[i].state == STOPPED;
	}
	if(i == TESTS) {
		note("== tout\n");
		flush();
	}
	say("%d essais sur %d : %d justes, %d FAUX, %d arrets", count, TESTS, good, bad, stops);
	report_end();
	return EXIT_SUCCESS;
}
