/* modplay : effets qui reprennent le son d'une voie quand cette voie n'a encore rien joué (9xx, E9x, Qxy, fin de note...), ce
 * qui faisait planter. Rien ne doit s'entendre, et la note de la ligne suivante doit se jouer. */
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

/* Joue une ligne vide, puis une note : dit si seule la note s'entend */
static void empty(const char* title, int format, const char* text) {
	int before = 0, after = 0, i, j;
	module(format, text);
	modplay_init(&m);
	out(2, title);
	if(!modplay_loadmod_from_buffer(file_size, file, &m)) {
		out(2, " : FAUX (module refuse)\n");
		return;
	}
	for(i = 0; i < 18; i++) {
		m.mixingbuf = (void*)sound;
		m.mixingbuflen = m.samplespertick * 2;
		MODFILE_Player(&m);
		for(j = 0; j < m.samplespertick; j++)
			if(sound[j])
				i <= 11 ? before++ : after++;
	}
	modplay_term(&m);
	if(!before && after)
		out(2, " : ok\n");
	else
		out(2, " : FAUX (obtenu "), outu(2, before, 0), out(2, " puis "), outu(2, after, 0), out(2, " sons, attendu 0 puis 1)\n");
}

int main(void) {
	empty("MOD, 9xx sur une voie vide", MOD, "902|C-4 1");
	empty("MOD, E9x sur une voie vide", MOD, "E91|C-4 1");
	empty("MOD, arpege et E5x sur une voie vide", MOD, "037/E51|C-4 1");
	empty("S3M, Qxy sur une voie vide", S3M, "Q01|C-4 1");
	empty("XM, fin de note sur une voie vide", XM, "=== 1/K00/===|C-4 1");
	empty("XM, glissement vers une note sur une voie vide", XM, "C-4 304|C-4 1");
	return 0;
}
