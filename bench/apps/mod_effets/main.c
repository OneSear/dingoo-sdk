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
#include <stdlib.h>
#include <string.h>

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
 * l'échantillon, g pour le volume global, b pour la durée d'un tick. expected : une valeur par tick, 64x6 pour six fois la même */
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
				what == 'p' ? c->st3_period + c->st3_periodofs : what == 'c' ? c->voiceInfo.panning :
				what == 'g' ? m.cur_master_volume : what == 'b' ? m.samplespertick : c->voiceInfo.playpos >> 10;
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

/* Le même son dans les huit formats : 16 ou 8 bits, avec ou sans signe, une ou deux voies */
static void formats(void) {
	static short expected[2][12][2 * 441];
	int channels, k, i, wrong;
	for(channels = 1; channels <= 2; channels++)
		for(k = 0; k < 4; k++) {
			int bits = k < 2 ? 16 : 8, is_signed = k % 2 == 0, t;
			load(XM, "C-4 1 880/G-4 3 8FF|G-4 2 800/C-4 1 820");
			MODFILE_SetFormat(&m, 22050, channels, bits, is_signed);
			for(t = wrong = 0; t < 12; t++) {
				m.mixingbuf = (void*)sound;
				m.mixingbuflen = m.samplespertick * channels * bits / 8;
				MODFILE_Player(&m);
				for(i = 0; i < m.samplespertick * channels; i++) {
					int v = k == 0 ? sound[i] : k == 1 ? ((unsigned short*)sound)[i] - 32768 : k == 2 ? ((s8*)sound)[i] : ((bench_u8*)sound)[i] - 128;
					if(k == 0)
						expected[channels - 1][t][i] = v;
					else
						wrong += v != expected[channels - 1][t][i] >> 16 - bits;
				}
			}
			modplay_term(&m);
			if(k == 0)
				continue;
			out(2, "sortie "), outu(2, bits, 0), out(2, is_signed ? " bits avec signe, " : " bits sans signe, "), outu(2, channels, 0);
			out(2, " voie(s) : valeurs fausses :");
			result(wrong, 0);
		}
}

/* Un son de 16 bits s'entend comme le même son de 8 bits, enveloppe du côté comprise */
static void sixteen_bits(void) {
	static EnvPoint points[3] = {{0, 32}, {3, 0}, {9, 64}};
	static short sums[2][12][2], wide[64];
	int k, i, t, wrong = 0, moves = 0;
	for(k = 0; k < 2; k++) {
		load(XM, "C-4 1|");
		MODFILE_SetFormat(&m, 22050, 2, 16, TRUE);
		m.instruments[0].envPanning.enabled = TRUE;
		m.instruments[0].envPanning.numPoints = 3;
		m.instruments[0].envPanning.sustain = m.instruments[0].envPanning.loop_start = m.instruments[0].envPanning.loop_end = 255;
		m.instruments[0].envPanning.envPoints = malloc(sizeof points);
		memcpy(m.instruments[0].envPanning.envPoints, points, sizeof points);
		if(k) {
			short* d = malloc(sizeof wide);
			for(i = 0; i < 64; i++)
				d[i] = ((s8*)m.samples[0].sampleInfo.sampledata)[i] << 8;
			free(m.samples[0].sampleInfo.sampledata);
			m.samples[0].sampleInfo.sampledata = d;
			m.samples[0].sampleInfo.bit_16 = TRUE;
		}
		for(t = 0; t < 12; t++) {
			m.mixingbuf = (void*)sound;
			m.mixingbuflen = m.samplespertick * 4;
			MODFILE_Player(&m);
			for(i = 0; i < 2 * m.samplespertick; i++)
				if(sound[i] > sums[k][t][i & 1])
					sums[k][t][i & 1] = sound[i];
			moves += sums[k][t][0] != sums[k][t][1];
		}
		modplay_term(&m);
	}
	for(t = 0; t < 12; t++)
		wrong += sums[0][t][0] != sums[1][t][0] || sums[0][t][1] != sums[1][t][1];
	out(2, "XM, enveloppe du cote, son de 16 bits : ticks differents du son de 8 bits :");
	result(wrong, 0);
	out(2, "  ticks ou les deux cotes different :");
	result(moves >= 16, 1);
}

/* Le morceau s'arrête pendant l'effet E5x, puis reprend au début : ses sons retrouvent leur accord */
static void start_again(void) {
	int first, i;
	load(XM, "C-4 1|C-4 1 E50");
	tick();
	first = m.channels[0].st3_period;
	while(m.channels[0].st3_period == first)
		tick();
	MODFILE_Start(&m);
	for(i = 0; i < m.speed; i++)
		tick();
	out(2, "XM, accord d'un son apres un arret pendant E50 :");
	result(m.channels[0].st3_period, first);
	modplay_term(&m);
}

/* Un son sans boucle, court et silencieux : rien de ce qui le suit en mémoire ne doit s'entendre */
static void end_of_sound(void) {
	int i, t, heard = 0, rate;
	out(2, "Fin d'un son sans boucle, valeurs entendues apres lui, a toutes les frequences :");
	for(rate = 8000; rate < 48000; rate += 250) {
		load(MOD, "C-4 1");
		MODFILE_SetFormat(&m, rate, 2, 16, TRUE);
		free(m.samples[0].sampleInfo.sampledata);
		m.samples[0].sampleInfo.sampledata = calloc(1, 80);
		memset((s8*)m.samples[0].sampleInfo.sampledata + 50, 100, 30);
		m.samples[0].sampleInfo.length = m.samples[0].sampleInfo.loop_end = 50;
		m.samples[0].sampleInfo.looped = FALSE;
		for(t = 0; t < 2; t++) {
			m.mixingbuf = (void*)sound;
			m.mixingbuflen = 1001 * 2;
			MODFILE_Player(&m);
			for(i = 0; i < 1001; i++)
				heard += sound[i] != 0;
		}
		modplay_term(&m);
	}
	result(heard, 0);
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
	effect("MOD, 1xx puis 2xx", MOD, "C-4 1|102|203", 'p', "1712x7 1704 1696 1688 1680 1672x2 1684 1696 1708 1720 1732");
	effect("MOD, 6xy continue le vibrato", MOD, "C-4 1|442|601", 'p', "1712x8 1718 1723 1726 1727 1712 1726 1723 1718 1712 1706");
	effect("  et baisse le volume", MOD, "C-4 1|442|601", 'v', "64x13 63 62 61 60 59");
	effect("MOD, E41, vibrato en dents de scie", MOD, "C-4 1 E41|4F2", 'p', "1712x8 1719 1727 1703 1711");
	effect("MOD, E42, vibrato carre", MOD, "C-4 1 E42|4F2", 'p', "1712x7 1727x3 1697x2");
	effect("MOD, tremolo 7xy", MOD, "C-4 1|7F8", 'v', "64x10 34 52 64x6");
	effect("MOD, tremolo 7xy d'une note faible", MOD, "C-4 1 C0A|7F8", 'v', "10x8 41 16 0x2 10x6");
	effect("MOD, E72, tremolo carre", MOD, "C-4 1 C20|E72|7F8", 'v', "32x12 63x4 1x2");
	effect("MOD, E60 et E62, boucle", MOD, "C-4 1 C01|C02/E60|C03/E62|C04", 'v', "1x6 2x6 3x6 2x6 3x6 2x6 3x6 4x6");
	effect("MOD, EF1 ne fait rien", MOD, "C-4 1 EF1|", 'v', "64x12");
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
	effect("S3M, Kxy continue le vibrato", S3M, "C-4 1|H42|K02", 'p', "1712x8 1718 1723 1726 1727 1712 1726 1723 1718 1712 1706");
	effect("  et baisse le volume", S3M, "C-4 1|H42|K02", 'v', "64x13 62 60 58 56 54");
	effect("S3M, vibrato fin Uxy, quatre fois plus petit", S3M, "C-4 1|U42", 'p', "1712x8 1713 1714 1715x2");
	effect("S3M, tremolo Rxy d'une note faible", S3M, "C-4 1 v0A|RF8", 'v', "10x8 25 13 0 4 10x6");
	effect("S3M, volume global Vxx", S3M, "C-4 1 V20|", 'g', "32x12");
	effect("S3M, tempo T50 : duree d'un tick, et T10 refuse", S3M, "C-4 1 T50|T10", 'b', "689x12");
	effect("S3M, SD2 : le volume attend avec la note", S3M, "C-4 1|C-4 1 v10 SD2", 'v', "64x8 16x4");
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
	effect("XM, tremolo 7xy", XM, "C-4 1|7F8", 'v', "64x10 34 52 64x6");
	effect("XM, 1xx et 2xx se souviennent chacun de leur valeur", XM, "C-4 1|102|203|100|200", 'p', "4608x7 4600 4592 4584 4576 4568x2 "
	       "4580 4592 4604 4616 4628x2 4620 4612 4604 4596 4588x2 4600 4612 4624 4636 4648");
	effect("XM, volume global Gxx et Hxy", XM, "C-4 1|G20|H02|H10|H00|H12", 'g', "64x6 32x7 30 28 26 24 22x2 23 24 25 26 27x2 28 29 30 31 32x2 33 34 35 36 37");
	effect("XM, glissement du cote Pxy", XM, "C-4 1|P10|P02|P00", 'c', "128x7 129 130 131 132 133x2 131 129 127 125 123x2 121 119 117 115 113");
	effect("XM, E50 et E5F, accord de la note", XM, "C-4 1 E50|C-4 1 E5F|C-4 1", 'p', "4672x6 4552x6 4608x6");
	effect("XM, ED2 : le volume attend avec la note", XM, "C-4 1|C-4 1 v30 ED2", 'v', "64x8 32x4");
	effect("XM, E1x sur la ligne de la note, puis E10", XM, "C-4 1 E12|E22|E10", 'p', "4600x6 4608x6 4600x6");
	restart = 1;
	effect("XM, reprise du morceau au deuxieme motif", XM, "C-4 1 C01/D00\nC02/D00\nC03/D00", 'v', "1x6 2x6 3x6 2x6");

	formats();
	sixteen_bits();
	end_of_sound();
	start_again();
	out(2, "S3M, nom d'un instrument :");
	module(S3M, "C-4 1");
	at = (file[0x62] | file[0x63] << 8) << 4;
	put(at + 0x30, "un nom de 27 lettres au plus");
	modplay_init(&m);
	result(modplay_loadmod_from_buffer(file_size, file, &m) && !strcmp(m.instruments[0].name, "un nom de 27 lettres au plu"), 1);
	out(2, "MODFILE_GetEffect() et MODFILE_GetInstr() d'une case vide :");
	result(MODFILE_GetEffect(&m, 1, 0, 0) + MODFILE_GetEffectOp(&m, 1, 0, 0) + MODFILE_GetInstr(&m, 1, 0), 0);
	modplay_term(&m);

	/* Division par zero avant la correction */
	effect("MOD, E90 ne fait rien", MOD, "C-4 1 E90|", 'v', "64x12");
	return 0;
}
