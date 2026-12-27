/* modplay : chargement de modules normaux, inhabituels, coupés ou abîmés, puis d'un fichier absent. Un fichier coupé doit
 * donner le même résultat quels que soient les octets qui le suivent en mémoire. Aussi : mémoire rendue, bruitages et durée de
 * chargement de test.mod. */
#define u8  bench_u8 /* modplay a ses propres types, de même nom */
#define u16 bench_u16
#define u32 bench_u32
#include "mod_essai.h"
#undef u8
#undef u16
#undef u32
#include <modplay/modplay_a320.h>
#include <stdlib.h>
#include <string.h>

static MODFILE m;
static short sound[2048];

static bench_u32 play(int ticks) {
	bench_u32 sum = 0;
	while(ticks--) {
		m.mixingbuf = (void*)sound;
		m.mixingbuflen = m.samplespertick * 2;
		MODFILE_Player(&m);
		sum = sum * 31 + crc(sound, m.mixingbuflen);
	}
	return sum;
}
static bench_u32 load_play(int size) {
	bench_u32 sum = 0;
	modplay_init(&m);
	if(modplay_loadmod_from_buffer(size, file, &m))
		sum = play(12) | 1;
	modplay_term(&m);
	return sum;
}
static void result(int value, int expected) {
	if(value == expected)
		out(2, " ok\n");
	else
		out(2, " FAUX (obtenu "), outu(2, value, 0), out(2, ", attendu "), outu(2, expected, 0), out(2, ")\n");
}

/* Coupe le module à beaucoup d'endroits, à partir de first (compté depuis la fin s'il est négatif). Dit combien de fois son
 * résultat dépend de la suite de la mémoire. */
static void cut(const char* name, int format, int first, int last, int step) {
	static bench_u8 whole[4096];
	int size, total, different = 0;
	module(format, "C-4 1/C-4 3/E-4 2/G-4 4|D-4 2//C-5 1|/F-4 3");
	total = file_size;
	memcpy(whole, file, total);
	if(first < 0)
		first += total;
	for(size = first; size < total && size < last; size += step) {
		bench_u32 sum;
		memcpy(file, whole, size);
		memset(file + size, 0, total);
		sum = load_play(size);
		memset(file + size, 0xFE, total);
		different += load_play(size) != sum;
	}
	out(2, name);
	out(2, ", resultats qui dependent de la suite de la memoire :");
	result(different, 0);
}

int main(void) {
	static bench_u8 noise[2000];
	MOD_Instrument* instrument;
	bench_u32 start, cycles, before;
	int i, done;

	modplay_init(&m);
	before = memory();
	start = CYC();
	i = modplay_loadmod("test.mod", &m);
	cycles = CYC() - start;
	row("modplay, chargement de test.mod", cycles);
	for(done = memory() - before, file_size = 0; file_size < m.nSamples; file_size++)
		done -= m.samples[file_size].sampleInfo.length;
	row("modplay, octets reserves pour test.mod, sans compter ses sons", done);
	out(2, "  "), outu(2, m.nPatterns, 0), out(2, " motifs de "), outu(2, m.nChannels - 1, 0), out(2, " voies, ");
	outu(2, m.nInstruments, 0), out(2, " instruments\n");
	start = CYC();
	play(200);
	row("modplay, 200 ticks de test.mod", CYC() - start);
	modplay_term(&m);
	modplay_init(&m);
	i = modplay_loadmod("test.mod", &m);
	out(2, "test.mod, meme son qu'avant :");
	result(i ? play(50) : 0, 2774712736u);
	modplay_term(&m);

	module(MOD, "C-4 1");
	before = load_play(file_size);
	file[1085] = 430 & 255; /* au lieu de 428 */
	out(2, "MOD, periode inhabituelle : la note la plus proche :");
	result(load_play(file_size), before);
	module(MOD, "C-4 1");
	put(1080, "M!K!");
	out(2, "MOD, etiquette M!K! :");
	result(load_play(file_size), before);
	module(MOD, "C-4 1");
	file[20 + 28] = 16; /* 8192 échantillons au lieu de 64 */
	out(2, "MOD, boucle plus longue que l'echantillon :");
	result(load_play(file_size), before);

	module(XM, "C-4 1");
	before = memory();
	for(i = 0; i < 3; i++) {
		modplay_init(&m);
		modplay_loadxm_from_buffer(file_size, file, &m);
		modplay_term(&m);
	}
	out(2, "XM, octets perdus par 3 chargements depuis la memoire :");
	result(memory() - before, 0);

	module(MOD, "C00");
	modplay_init(&m);
	modplay_loadmod_from_buffer(file_size, file, &m);
	for(i = 0; i < 2000; i++)
		noise[i] = i & 32 ? 100 : -100;
	instrument = MODFILE_MakeInstrument(noise, sizeof noise, 8);
	MODFILE_AllocSFXChannels(&m, 1);
	MODFILE_TriggerSFX(&m, instrument, 0, 0x40);
	play(1);
	out(2, "Bruitage pendant un morceau silencieux :");
	for(i = done = 0; i < 400; i++)
		done += sound[i] != 0;
	result(done, 400);
	modplay_term(&m);
	free(instrument->samples[0]);
	free(instrument);

	cut("MOD coupe", MOD, 1, 4096, 53);
	cut("XM coupe dans son dernier echantillon", XM, -6, 4096, 1);
	cut("S3M coupe apres ses instruments", S3M, 432, 4096, 23);

	/* Plantage avant la correction */
	out(2, "Fichier absent : refuse, puis silence :");
	modplay_init(&m);
	i = modplay_loadmod("absent.mod", &m);
	memset(sound, 1, sizeof sound);
	m.mixingbuf = (void*)sound;
	m.mixingbuflen = sizeof sound;
	MODFILE_Player(&m);
	for(done = 0; done < 2048 && !sound[done]; done++) {
	}
	result(i ? -1 : done, 2048);
	modplay_term(&m);

	cut("XM coupe avant", XM, 1, 4096, 37);
	cut("S3M coupe avant", S3M, 1, 432, 7);
	out(2, "Fichiers abimes au hasard, charges et joues :");
	before = memory();
	for(i = 0; i < 150; i++) {
		module(i % 3, "C-4 1/C-4 3 8FF/E-4 2 A12/G-4 4|D-4 2 E93//C-5 1 047|/F-4 3");
		for(done = 0; done < 6; done++)
			file[rnd() % (done < 4 ? 1300 : file_size)] = done & 1 ? 255 : rnd();
		load_play(file_size);
	}
	result(memory() - before, 0);
	return 0;
}
