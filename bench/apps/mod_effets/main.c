/* modplay : effets des modules MOD, S3M et XM, tick par tick. De petits modules sont écrits en mémoire, puis le volume, la
 * période, le côté ou la position dans l'échantillon de la première voie est comparé aux valeurs attendues, celles des
 * trackers d'origine. */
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

static void tick(void) {
	m.mixingbuf = (void*)sound;
	m.mixingbuflen = m.samplespertick * 2;
	MODFILE_Player(&m);
}
static bool load(int format, const char* text) {
	int i;
	module(format, text);
	modplay_init(&m);
	if(!modplay_loadmod_from_buffer(file_size, file, &m))
		return false;
	for(i = 1; i < m.speed; i++) /* la première ligne commence après ces ticks de silence */
		tick();
	return true;
}
static void result(int value, int expected) {
	if(value == expected)
		out(2, " ok\n");
	else
		out(2, " FAUX (obtenu "), outu(2, value, 0), out(2, ", attendu "), outu(2, expected, 0), out(2, ")\n");
}

/* what : v pour le volume entendu, p pour la période, c pour le côté (0 à gauche, 255 à droite), e pour la position dans
 * l'échantillon. expected : une valeur par tick, 64x6 pour six fois la même */
static void effect(const char* title, int format, const char* text, char what, const char* expected) {
	int number = 0;
	out(2, title);
	out(2, " :");
	if(!load(format, text)) {
		out(2, " FAUX (module refuse)\n");
		return;
	}
	while(*expected) {
		int value = 0, times = 0;
		for(; *expected >= '0' && *expected <= '9'; expected++)
			value = value * 10 + *expected - '0';
		if(*expected == 'x')
			for(expected++; *expected >= '0' && *expected <= '9'; expected++)
				times = times * 10 + *expected - '0';
		else
			times = 1;
		while(*expected == ' ')
			expected++;
		for(; times; times--, number++) {
			MOD_Channel* c = &m.channels[0];
			int v;
			tick();
			v = !c->voiceInfo.playing ? 0 : what == 'v' ? c->voiceInfo.volume * c->voiceInfo.envVolume / 64 :
				what == 'p' ? c->st3_period + c->st3_periodofs : what == 'c' ? c->voiceInfo.panning : c->voiceInfo.playpos >> 10;
			if(v != value) {
				out(2, " FAUX (tick "), outu(2, number, 0), out(2, " : obtenu "), outu(2, v, 0), out(2, ", attendu ");
				outu(2, value, 0), out(2, ")\n");
				modplay_term(&m);
				return;
			}
		}
	}
	out(2, " ok\n");
	modplay_term(&m);
}

/* Somme des valeurs absolues du son d'un tick */
static int level(int volume) {
	int i, sum = 0;
	global_volume = volume;
	if(load(S3M, "C-4 1/C-4 1")) {
		tick(), tick();
		for(i = 0; i < m.samplespertick; i++)
			sum += sound[i] < 0 ? -sound[i] : sound[i];
	}
	modplay_term(&m);
	return sum;
}

int main(void) {
	static const bench_u8 marker[] = {0, 1, 255, 2};
	bench_u32 at;

	effect("MOD, instrument sans note : son volume", MOD, "C-4 1|2", 'v', "64x6 32x6");
	effect("MOD, EAx et EBx sur la ligne de la note", MOD, "C-4 1 EB4|C-4 1 EA2|EB1", 'v', "60x6 64x6 63x6");
	effect("MOD, E1x et E2x sur la ligne de la note", MOD, "C-4 1 E12|E21|E10", 'p', "1704x6 1708x12");
	effect("MOD, 1xx jusqu'a la note la plus haute", MOD, "B-5 1|1FF", 'p', "453x7 452x5");
	effect("MOD, 5xy continue le glissement de note", MOD, "C-4 1|G-4 304|501", 'p',
	       "1712x7 1696 1680 1664 1648 1632x2 1616 1600 1584 1568 1552");
	effect("MOD, tremolo 7xy", MOD, "C-4 1|7F8", 'v', "64x10 33 51 64x6");
	effect("MOD, E9x garde le volume", MOD, "C-4 1 C20|E92", 'v', "32x12");
	effect("MOD, EC0", MOD, "C-4 1 EC0", 'v', "0x6");
	effect("MOD, ED0", MOD, "C-4 1 ED0", 'v', "64x6");
	effect("MOD, E50 et E51 sur la ligne de la note", MOD, "C-4 1 E50|C-4 1 E51", 'p', "1712x6 1701x6");
	effect("MOD, E80 et E8F", MOD, "C-4 1 E80|E8F", 'c', "0x6 255x6");
	effect("MOD, arpege sur deux lignes de 4 ticks", MOD, "C-4 1 F04|037|037", 'p', "1712x5 1440 1140 1712x2 1440 1140 1712");
	effect("MOD, 900 repete le dernier 9xx", MOD, "C-4 3 902|C-4 3 900", 'e', "512 679 846 1013 0x2 512 679 846 1013");
	effect("MOD, 9xx apres la fin de l'echantillon", MOD, "C-4 3 908", 'v', "0x6");
	effect("MOD, Dxx puis Bxx sur la meme ligne", MOD, "C-4 1 C01/D03/B01\nC10|C11|C12|C13|C14", 'v', "1x6 19x6 20x6");
	restart = 1;
	effect("MOD, reprise du morceau au deuxieme motif", MOD, "C-4 1 C01/D00\nC02/D00\nC03/D00", 'v', "1x6 2x6 3x6 2x6");

	effect("S3M, Dxy ne change rien au premier tick", S3M, "C-4 1|D02", 'v', "64x7 62 60 58 56 54x7");
	effect("S3M, DFx et DxF sur la ligne de la note", S3M, "C-4 1 DF4|C-4 2 D8F", 'v', "60x6 40x6");
	effect("S3M, FFx et EEx sur la ligne de la note", S3M, "C-4 1 FF2|C-4 EE2", 'p', "1704x6 1714x6");
	effect("S3M, Lxy continue le glissement de note", S3M, "C-4 1|G-4 G04|L01", 'p',
	       "1712x7 1696 1680 1664 1648 1632x2 1616 1600 1584 1568 1552");
	effect("S3M, tremor Ixy", S3M, "C-4 1|I21|I00", 'v', "64x10 0x2 64x4 0x2 64x6");
	effect("S3M, J00 repete le dernier arpege", S3M, "C-4 1 J37|J00", 'p', "1712 1440 1140 1712 1440 1140 1712 1440 1140");
	effect("S3M, attente SEx", S3M, "C-4 1 SE1|v10|v20", 'v', "64x12 16x6 32x6");
	effect("S3M, C10 va a la ligne 10", S3M, "C-4 1 v01/C10\n|||||||||v09|v0A|||||v0F|v10", 'v', "1x6 10x6");
	orders = marker, order_count = 4;
	effect("S3M, la position 255 termine le morceau", S3M, "C-4 1 v01/C00\nv02/C00\nv03/C00", 'v', "1x6 2x6 1x6");
	out(2, "S3M, volume global 32 : moitie du son, en % :");
	at = level(64);
	result(at ? (level(32) * 100 + at / 2) / at : 0, 50);
	out(2, "S3M, longueur d'un echantillon de 70000 octets :");
	module(S3M, "C-4 4");
	at = (file[0x68] | file[0x69] << 8) << 4; /* en-tete de l'instrument 4, dont les donnees sont a la fin */
	put32(file + at + 16, 70000);
	modplay_init(&m);
	result(modplay_loadmod_from_buffer(file_size + 70000, file, &m) ? m.samples[3].sampleInfo.length : 0, 70000);
	modplay_term(&m);

	effect("XM, instrument sans note : son volume", XM, "C-4 1|2", 'v', "64x6 32x6");
	effect("XM, volume 8x sur la ligne de la note", XM, "C-4 1 v88", 'v', "56x6");
	effect("XM, vibrato de la colonne de volume", XM, "C-4 1|vA4|vB6", 'p', "4608x14 4626 4641 4652 4655");
	effect("XM, glissement de note de la colonne de volume", XM, "C-4 1|G-4 vF2|300", 'p', "4608x7 4480 4352 4224 4160x2");
	effect("XM, 5xy continue le glissement de note", XM, "C-4 1|G-4 304|501", 'p',
	       "4608x7 4592 4576 4560 4544 4528x2 4512 4496 4480 4464 4448");
	effect("XM, fin de note Kxx", XM, "C-4 1|K03|C-4 1|K00", 'v', "64x9 0x3 64x6 0x6");
	effect("XM, fin de note avec un instrument", XM, "C-4 1|=== 2", 'v', "64x6 0x6");
	effect("XM, tremor Txy", XM, "C-4 1|T21", 'v', "64x10 0x2 64x6");
	effect("XM, Rxy : le volume", XM, "C-4 1|R12", 'v', "64x7 63x2 62x2 61x7");
	effect("XM, tremolo 7xy", XM, "C-4 1|7F8", 'v', "64x10 33 51 64x6");
	effect("XM, E1x sur la ligne de la note, puis E10", XM, "C-4 1 E12|E22|E10", 'p', "4600x6 4608x6 4600x6");
	restart = 1;
	effect("XM, reprise du morceau au deuxieme motif", XM, "C-4 1 C01/D00\nC02/D00\nC03/D00", 'v', "1x6 2x6 3x6 2x6");

	/* Division par zero avant la correction */
	effect("MOD, E90 ne fait rien", MOD, "C-4 1 E90|", 'v', "64x12");
	return 0;
}
