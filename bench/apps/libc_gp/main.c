/* Petites variables atteintes par le registre gp : cette application est compilée avec -G8 et le fichier lib/small-data.specs,
 * les bibliothèques du SDK restant en -G0. Le petit firmware, comme le vrai, lance l'application et chacune de ses tâches avec
 * une autre valeur dans gp : start.c et os_task_create() doivent y mettre celle de l'application. libc_gp_256 est la même
 * application, compilée avec -G256. */
#include "bench.h"
#include <assert.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <dingoo/ucos2.h>
#include <sml/fixmath.h>
#include <sml/graphics.h>
#include <sml/mtaudio.h>

extern char _gp[];
int counter = 5;        /* avec une valeur : dans .sdata */
static short pair[2];   /* sans valeur : dans .sbss */
int table[100];         /* trop grande : dans .bss, atteinte par son adresse */
static volatile int from_thread, from_task, from_sound, task_done;
#ifdef COMMON_VARIABLES
static char large[100000]; /* sépare des petites variables celles que l'éditeur de liens laisserait à leur place */
int common[20];            /* 80 octets, sans valeur ni « static » : une variable « commune » */
#endif

static void ok(const char* what, long got, long wanted) {
	char s[200];
	if(got == wanted)
		sprintf(s, "%s : ok\n", what);
	else
		sprintf(s, "%s : FAUX (obtenu %ld, attendu %ld)\n", what, got, wanted);
	out(2, s);
}
static u32 gp(void) {
	register u32 value asm("$28");
	return value;
}
int get(void) { return counter; }
/* Chaque tâche lit et écrit les petites variables, et note son registre gp */
static u32 seen[3];
static void* thread(void* p) {
	seen[0] = gp();
	counter += (long)p;
	from_thread = counter;
	return NULL;
}
static void task(void* p) {
	seen[1] = gp();
	pair[1] = pair[0] + (long)p;
	from_task = pair[1];
	task_done = 1;
	OSTaskDel(0xFF);
}
static void sound(void) {
	static int16_t silence[2048];
	seen[2] = gp();
	from_sound = counter + pair[0];
	mtaudio_buffer_set(silence, sizeof silence, 2, 30, 44100);
}

/* Les variables des bibliothèques, compilées en -G0, sont hors de portée de gp. Leurs en-têtes le disent au compilateur : sans
 * cela, l'éditeur de liens refuserait ce fichier. */
static void libraries(void) {
	static gfx_texture other;
	gfx_texture* first;
	char s[40] = "";
	FILE* f;
	errno = 0;
	fopen("absent.txt", "rb");
	ok("errno, ecrite par la libc", errno, ENOENT);
	freopen("sortie.txt", "wb", stdout);
	fprintf(stdout, "ecrit dans %s", "stdout");
	fclose(stdout);
	f = fopen("sortie.txt", "rb");
	fgets(s, sizeof s, f);
	fclose(f);
	ok("stdout", strcmp(s, "ecrit dans stdout"), 0);
	ok("stdin et stderr", stdin != NULL && stderr != NULL && stdin != stderr, 1);
	lgamma(-0.5);
	ok("signgam", signgam, -1);
	ok("SIG_DFL et SIG_ERR", signal(SIGINT, (void (*)(int))SIG_DFL) != SIG_ERR, 1);
	ok("fix16_pi, fix16_e et fix16_one", fix16_pi + fix16_e + fix16_one, 205887 + 178145 + 65536);
	first = gfx_render_target;
	gfx_render_target_set(&other);
	ok("gfx_render_target, changee par SML", first != NULL && gfx_render_target == &other, 1);
	gfx_render_target_set(NULL);
	ok("  puis remise", gfx_render_target == first, 1);
	assert(counter != 0);
	remove("sortie.txt");
}

int main(int argc, char** argv) {
	static OS_STK stack[1024];
	pthread_t t;
	u32 first = ((u32*)get)[1]; /* derrière « jr ra », qui s'exécute après elle */
	ok("gp dans main() : la valeur de l'application", gp(), (u32)_gp);
	ok("une petite variable se lit en une instruction, par gp : lw v0, x(gp)", first >> 16, 0x8F82);
	ok("  elle est a moins de 32 Ko de gp", (u32)((char*)&counter - _gp + 0x8000) < 0x10000, 1);
	ok("  la grande table n'est pas rangee avec elles", (u32)((char*)table - (char*)&counter) > 64, 1);
	ok("valeur de depart d'une petite variable", get(), 5);
	pair[0] = 30;
#ifdef COMMON_VARIABLES
	large[get()] = common[19] = 7;
	ok("une variable commune de 80 octets est a moins de 32 Ko de gp", (u32)((char*)common - _gp + 0x8000) < 0x10000, 1);
	ok("  valeurs ecrites et relues", common[0] + common[19] + large[5] + large[6], 14);
#endif

	pthread_create(&t, NULL, thread, (void*)7);
	pthread_join(t, NULL);
	ok("thread de pthread : gp de l'application", seen[0], (u32)_gp);
	ok("  petite variable modifiee par le thread", from_thread == 12 && counter == 12, 1);

	os_task_create(task, (void*)3, stack, 1024, 10);
	while(!task_done)
		OSTimeDly(1);
	ok("tache de os_task_create() : gp de l'application", seen[1], (u32)_gp);
	ok("  petite variable modifiee par la tache", from_task == 33 && pair[1] == 33, 1);

	mtaudio_init(sound, 44100);
	OSTimeDly(10);
	mtaudio_term();
	ok("fonction appelee par la tache du son : gp de l'application", seen[2], (u32)_gp);
	ok("  petites variables lues par elle", from_sound, 42);
	libraries();
	return 0;
}
