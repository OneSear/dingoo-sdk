/* modplay : S3M dont le tempo ou la vitesse de départ n'existe pas. Un tempo de moins de 32 bloquait la console : les valeurs
 * habituelles (125 et 6) doivent servir. Le format du son change aussi au milieu d'un tick. */
#define u8  bench_u8 /* modplay a ses propres types, de même nom */
#define u16 bench_u16
#define u32 bench_u32
#include "mod_essai.h"
#undef u8
#undef u16
#undef u32
#include <modplay/modplay_a320.h>

static MODFILE m;
static short sound[2048];

static void result(const char* title, int value, int expected) {
	out(2, title);
	if(value == expected)
		out(2, " ok\n");
	else
		out(2, " FAUX (obtenu "), outu(2, value, 0), out(2, ", attendu "), outu(2, expected, 0), out(2, ")\n");
}
/* Nombre d'échantillons avant la première note */
static int first_note(int speed) {
	int i, n = 0;
	module(S3M, "C-4 1");
	file[49] = speed;
	modplay_init(&m);
	modplay_loadmod_from_buffer(file_size, file, &m);
	do {
		m.mixingbuf = (void*)sound;
		m.mixingbuflen = 200;
		MODFILE_Player(&m);
		for(i = 0; i < 100 && !sound[i]; i++)
			n++;
	} while(i == 100 && n < 20000);
	modplay_term(&m);
	return n;
}

/* Le format change au milieu d'un tick, qui devient plus court : nombre de valeurs écrites avant le tampon demandé */
static int new_format(void) {
	int i, n = 0;
	module(S3M, "C-4 1");
	modplay_init(&m);
	modplay_loadmod_from_buffer(file_size, file, &m);
	MODFILE_SetFormat(&m, 44100, 1, 16, 1);
	m.mixingbuf = (void*)sound;
	m.mixingbuflen = 1600; /* 800 échantillons sur 882 */
	MODFILE_Player(&m);
	MODFILE_SetFormat(&m, 22050, 1, 16, 1);
	for(i = 0; i < 1024; i++)
		sound[i] = 1234;
	m.mixingbuf = (void*)(sound + 1024);
	m.mixingbuflen = 200;
	MODFILE_Player(&m);
	for(i = 0; i < 1024; i++)
		n += sound[i] != 1234;
	modplay_term(&m);
	return n;
}

int main(void) {
	int normal = first_note(6);
	result("S3M, vitesse 0 : comme 6 :", first_note(0), normal);
	tempo = 32;
	result("S3M, tempo 32 : 3,9 fois plus lent que 125 :", first_note(6) * 10 / normal, 39);
	tempo = 20; /* sans fin avant la correction */
	result("S3M, tempo 20 : comme 125 :", first_note(6), normal);
	tempo = 0;
	result("S3M, tempo 0 : comme 125 :", first_note(6), normal);
	result("S3M, format change au milieu d'un tick, valeurs ecrites avant le tampon :", new_format(), 0);
	return 0;
}
