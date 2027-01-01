/* MikMod joue-t-il chaque effet comme le programme qui a créé le format ? De petits morceaux d'une voie, MOD, S3M, XM, IT, GDM et
 * ULT, sont écrits en mémoire à partir d'un texte, comme dans un tracker. À chaque tick, la hauteur (en échantillons par seconde :
 * 8363 pour le do d'un son ordinaire), le volume (64 au premier tick) et la place (-100 à gauche, 100 à droite) sont comparés à ce
 * que joue OpenMPT 0.8.10, qui imite ces programmes de près : les valeurs attendues ont été mesurées dans son son, sur un PC. Une
 * seule règle s'y ajoute : au premier tick d'une ligne de S3M ou de XM, un vibrato ne bouge pas encore. La hauteur est celle du tick
 * d'avant, ou de la nouvelle note.
 * « | » sépare les lignes d'un morceau, et un saut de ligne ses motifs. Une case contient, dans cet ordre et si besoin, une note
 * (C-5 ; === : relâchée, ^^^ : coupée, ~~~ : fondue), l'instrument 1, la colonne de volume (v20) et un effet (A02). */
#ifndef PC
#include "bench.h"
#endif
#include <mikmod.h>
#include <string.h>

enum { MOD, S3M, XM, IT, GDM, ULT };
enum { AMIGA = 1, OLD = 2, SAMPLES = 4, MONO = 8 }; /* périodes de l'Amiga, IT aux vieux effets ou sans instrument, S3M mono */
#define LINES 64
#define SOUND 1024 /* un son sans fin : une onde de 16 échantillons, répétée */

/* Réglages de l'instrument d'un XM ou d'un IT. Courbes : un tick, sa valeur, et ainsi de suite ; celle du volume, puis celle de la
 * place (XM) ou de la hauteur (IT). Point tenu et fin de la boucle, qui part du premier point : 0, aucun */
struct instrument {
	signed char points, curve[8], sustain, loop, points2, curve2[8];
	unsigned short fade;
	unsigned char vibrato[4];
};
static const struct instrument
	curve = {4, {0, 64, 6, 32, 12, 64, 30, 0}},
	held = {4, {0, 64, 6, 32, 12, 64, 30, 0}, 1},
	looped = {4, {0, 64, 6, 32, 12, 64, 30, 0}, 0, 2},
	faded = {2, {0, 64, 99, 64}, 0, 0, 0, {0}, 2000},
	held_faded = {4, {0, 64, 6, 32, 12, 64, 30, 0}, 1, 0, 0, {0}, 1000},
	slow_fade = {2, {0, 64, 99, 64}, 0, 0, 0, {0}, 64},
	silent = {2, {0, 64, 6, 0}},
	sides = {2, {0, 64, 99, 64}, 0, 0, 4, {0, 32, 12, 0, 24, 64, 36, 32}},
	pitch = {0, {0}, 0, 0, 3, {0, 0, 12, 10, 24, -10}},
	strong_pitch = {0, {0}, 0, 0, 3, {0, 0, 12, 32, 36, -32}},
	sine = {0, {0}, 0, 0, 0, {0}, 0, {0, 0, 8, 16}},
	slow_sine = {0, {0}, 0, 0, 0, {0}, 0, {0, 20, 15, 8}},
	strong_square = {0, {0}, 0, 0, 0, {0}, 0, {20, 32, 120, 2}},
	tuned = {0}; /* ULT : accord fin */

static const struct song {
	const char* name;
	int format, options;
	const struct instrument* instrument;
	const char *text, *pitch, *volume, *place; /* 0 : ne change pas (place : au centre) */
} songs[] = {
	{"MOD, porta", MOD, 0, 0, "C-5 1| 108| 100| 208| 200|",
		"8363*7 8523 8688 8860 9038 9225*8 9039 8860 8688 8523 8363*7", 0, "-50*30"},
	{"MOD, glissando", MOD, 0, 0, "C-5 1 E31|G-5 1 308| 300| 300| 300|",
		"8363*7 8860*3 9395*2 9225 9943*3 10558*2 10285 10558 11186*2 11852*2 11621 12559*5", 0, "-50*30"},
	{"MOD, tremolo", MOD, 0, 0, "C-5 1 C20| 784| 700|",
		"8363*18", "64*8 85 95 87 66 64 43 33 41 62 85", "-50*18"},
	{"MOD, les seize accords fins", MOD, 0, 0, "C-5 1 E50|C-5 1 E51|C-5 1 E52|C-5 1 E53|C-5 1 E54|C-5 1 E55|C-5 1 E56|C-5 1 "
			"E57|C-5 1 E58|C-5 1 E59|C-5 1 E5A|C-5 1 E5B|C-5 1 E5C|C-5 1 E5D|C-5 1 E5E|C-5 1 E5F|",
		"8363*6 8422*6 8482*6 8542*6 8604*6 8667*6 8730*6 8794*6 7893*6 7954*6 8008*6 8071*6 8126*6 8181*6 8247*6 "
			"8304*6", 0, "-50*96"},
	{"S3M, vibrato", S3M, 0, 0, "C-5 1 H84| H00| H00|",
		"16726*2 16307 16141 16307 16726*2 17167 17354 17167 16726 16307*2 16141 16307 16726 17167 17355", 0, "-60*18"},
	{"S3M, vibrato fin", S3M, 0, 0, "C-5 1 U84| U00| U00|",
		"16726*2 16629 16591 16629 16726*2 16824 16863 16824 16726 16629*2 16591 16629 16726 16824 16863", 0, "-60*18"},
	{"S3M, vibrato et volume", S3M, 0, 0, "C-5 1 H84| K02| K20| K00|",
		"16726*2 16307 16141 16307 16726*2 17167 17354 17167 16726 16307*2 16141 16307 16726 17167 17355*2 17167 16726 16307 "
			"16141 16307", "64*7 62 60 58 56 54*2 56 58 60 62 64*7", "-60*24"},
	{"S3M, vibrato en rampe", S3M, 0, 0, "C-5 1 S31| H84| H00|",
		"16726*8 16884 17045 17208 16141*2 16288 16438 16591 16726 16884", 0, "-60*18"},
	{"S3M, vibrato carre", S3M, 0, 0, "C-5 1 S32| H84| H00|",
		"16726*7 16142*4 17355*5 16142*2", 0, "-60*18"},
	{"S3M, tremor", S3M, 0, 0, "C-5 1 I12| I00| I00|",
		"16726*18", "64*2 0*3 64*2 0*3 64*2 0*3 64*2 0", "-60*18"},
	{"S3M, relance, volume plus fort", S3M, 0, 0, "C-5 1 v20| Q92| Q00| Q00|",
		"16726*24", "64*8 66*2 68*2 70*2 72*2 74*2 76*2 78*2 80*2", "-60*24"},
	{"S3M, relance, volume moins fort", S3M, 0, 0, "C-5 1 v40| Q42| Q00|",
		"16726*18", "64*8 56*2 48*2 40*2 32*2 24*2", "-60*18"},
	{"S3M, accord fin S2", S3M, 0, 0, "C-5 1 S20|C-5 1 S28|C-5 1 S2F|",
		"15803*6 16726*6 17525*6", 0, "-60*18"},
	{"S3M, coupe SC0", S3M, 0, 0, "C-5 1 SC3|C-5 1 SC0|C-5 1 SC5|",
		"16726*18", "64*3 0*3 64*11 0", "-60*18"},
	{"S3M, glissando", S3M, 0, 0, "C-5 1 S11|G-5 1 G08| G00| G00| G00|",
		"16726*7 17720 18789 19886*2 21117*2 22372 23704 25118*15", 0, "-60*30"},
	{"S3M, instrument seul apres un glissement", S3M, 0, 0, "C-5 1| F08| 1| |",
		"16726*7 17376 18078 18839 19667 20571*13", 0, "-60*24"},
	{"S3M, mono", S3M, MONO, 0, "C-5 1| |",
		"16726*12", 0, 0},
	{"XM, arpege", XM, 0, 0, "C-5 1 037| 037| 037|",
		"16726 25061 19891 16726 25061 19891 16726 25061 19891 16726 25061 19891 16726 25061 19891 16726 25061 19891", 0, 0},
	{"XM, glissando", XM, 0, 0, "C-5 1| E31|G-5 1 308| 300| 300| 300|",
		"16726*14 17721*2 18774*3 19891*2 21073*2 22326*3 23654*2 25061*8", 0, 0},
	{"XM, accord E5", XM, 0, 0, "C-5 1 E50|C-5 1 E5F|C-5 1 E58|C-5 1 E5A|",
		"15787*6 17593*6 16726*6 16969*6", 0, 0},
	{"XM, accord E5 et 3", XM, 0, 0, "C-5 1|G-5 1 E5F|A-5 1 310| 300|",
		"16726*6 26359*7 27927 29588*10", 0, 0},
	{"XM, tremolo en rampe", XM, 0, 0, "C-5 1 v30 E71| 784| 700| 700|",
		"16726*24", "64*8 71 79 87 66 56*2 48 40 62 71 79 80 87 66 56 48", 0},
	{"XM, volume global", XM, 0, 0, "C-5 1 G20| H20| H00| H02| H00|",
		"16726*30", "64*7 68 72 76 80 84*2 88 92 96 100 104*2 100 96 92 88 84*2 80 76 72 68 64", 0},
	{"XM, relance, volume plus fort", XM, 0, 0, "C-5 1 C10| R92| R00| R00|",
		"16726*24", "64*8 68*2 72*2 76*2 80*2 84*2 88*2 92*2 96*2", 0},
	{"XM, relance, volume moins fort", XM, 0, 0, "C-5 1 C40| R42| R00| R00|",
		"16726*24", "64*8 56*2 48*2 40*2 32*2 24*2 16*2 8*2 0*2", 0},
	{"XM, relance aux deux tiers", XM, 0, 0, "C-5 1 C40| R62| R00| R00|",
		"16726*24", "64*8 40*2 25*2 16 15 9 10 6*2 3*2 2*2 0*2", 0},
	{"XM, relance au double", XM, 0, 0, "C-5 1 C08| RE2| R00| R00|",
		"16726*24", "64*8 96*2 144*2 216*2 324*2 486*2 512*6", 0},
	{"XM, vibrato dans la colonne de volume", XM, 0, 0, "C-5 1| vA8| vB4| vB0|",
		"16726*14 16397 16264 16397 16726*2 17061 17201 17061 16726 16397", 0, 0},
	{"XM, vibrato sans profondeur", XM, 0, 0, "C-5 1 484| vA2| vB0| 400|",
		"16726*2 16397 16264 16397 16726*8 17061 17123 17170 17201*4 17170 17123 17061 16984", 0, 0},
	{"XM, glissement dans la colonne et 3", XM, 0, 0, "C-5 1|G-5 1 vF4 308| 300|",
		"16726*7 25061*11", 0, 0},
	{"XM, place apres la colonne", XM, 0, 0, "C-5 1 840| P10| vD4| P00|",
		"16726*24", 0, "-50*7 -49 -48*2 -47 -46*2 -49 -52 -55 -59 -62*2 -61 -60 -59*2 -58"},
	{"XM, arpege apres un glissement", XM, 0, 0, "C-5 1| 110|D-5 037| |",
		"16726*7 17721 18774 19891 21073 22326 18774 28129 22326 18774 28129 22326 18774*6", 0, 0},
	{"XM, premiere note avec 3", XM, 0, 0, "C-5 1 310| |",
		"8363*12", "0*12", 0},
	{"XM, vibrato qui continue", XM, 0, 0, "C-5 1 E44| 484| 400|G-5 1 400| 400|",
		"16726*8 16397 16264 16397 16726*2 17061 17201 17061 16726 16397 25061 24369 24567 25061 25564 25772*2 25564 25061 "
			"24567 24369 24567", 0, 0},
	{"XM, instrument sans son", XM, 0, 0, "C-5 1|D-5 2| |E-5 1|",
		"16726*18 21073*6", "64*6 0*12 64*6", 0},
	{"XM, saut a la ligne 10", XM, 0, 0, "C-5 1| D10|\nC-4 1|D-4 1|E-4 1|F-4 1|G-4 1|A-4 1|B-4 1|C-5 1|D-6 1|E-6 1|F-6 1|G-6 1|",
		"16726*12 44653*6 50122*6", 0, 0},
	{"XM, saut trop loin", XM, 0, 0, "C-5 1| D15|\nC-4 1|D-4 1|E-4 1|F-4 1|",
		"16726*12 8363*6 9387*6 10536*6 11163*6", 0, 0},
	{"XM, enveloppe", XM, 0, &curve, "C-5 1|||||||",
		"16726*42", "64 59 54 48 43 38 32 37 42 48 53 58 64 61 57 53 50 46 43 39 36 32 29 25 21 18 14 11 7 4 0*12", 0},
	{"XM, enveloppe tenue", XM, 0, &held, "C-5 1|||===|||",
		"16726*36", "64 59 54 48 43 38 32*13 37 42 48 53 58 64 61 57 53 50 46 43 39 36 32 29 25", 0},
	{"XM, enveloppe en boucle", XM, 0, &looped, "C-5 1||||||",
		"16726*36", "64 59 54 48 43 38 32 37 42 48 53 58 64 59 54 48 43 38 32 37 42 48 53 58 64 59 54 48 43 38 32 37 42 48 53 "
			"58", 0},
	{"XM, enveloppe qui finit a 0", XM, 0, &silent, "C-5 1||||",
		"16726*24", "64 54 43 33 22 11 0*18", 0},
	{"XM, fondu", XM, 0, &faded, "C-5 1||===||||",
		"16726*36", "64*12 60 56 52 48 45 41 37 33 29 25 21 17 13 9 5 2 0*8", 0},
	{"XM, enveloppe de place", XM, 0, &sides, "C-5 1|||||||",
		"16726*42", 0, "0 -9 -15 -24 -34 -40 -49 -59 -65 -74 -84 -90 -99 -86 -67 -51 -35 -17 -1 15 33 49 65 83 99 91 85 76 66 "
			"60 51 41 35 26 16 10 1 0*5"},
	{"XM, L", XM, 0, &curve, "C-5 1||  L03| |  L18||",
		"16726*36", "64 59 54 48 43 38 32 37 42 48 53 58 49 43 38 32 37 42 48 53 58 64 61 57 24 18 14 11 7 4 0*6", 0},
	{"XM, L sur une note", XM, 0, &curve, "C-5 1 L0C|| |||",
		"16726*30", "64 61 57 53 50 46 43 39 36 32 29 25 21 18 14 11 7 4 0*12", 0},
	{"XM, L trop loin", XM, 0, &curve, "C-5 1|| LFF|||",
		"16726*30", "64 59 54 48 43 38 32 37 42 48 53 58 0*18", 0},
	{"XM, L et point tenu", XM, 0, &held, "C-5 1||  L09| |===||",
		"16726*36", "64 59 54 48 43 38 32*6 47 53 58 64 61 57 53 50 46 43 39 36 32 29 25 21 18 14 11 7 4 0*3", 0},
	{"XM, instrument seul", XM, 0, &curve, "C-5 1|||  1|||",
		"16726*36", "64 59 54 48 43 38 32 37 42 48 53 58 64 61 57 53 50 46 64 59 54 48 43 38 32 37 42 48 53 58 64 61 57 53 50 "
			"46", 0},
	{"XM, note sans instrument", XM, 0, &curve, "C-5 1|||D-5|||",
		"16726*18 18774*18", "64 59 54 48 43 38 32 37 42 48 53 58 64 61 57 53 50 46 43 39 36 32 29 25 21 18 14 11 7 4 0*6", 0},
	{"XM, glissement et enveloppe", XM, 0, &curve, "C-5 1|||D-5 1 310|||",
		"16726*19 17721 18774*16", "64 59 54 48 43 38 32 37 42 48 53 58 64 61 57 53 50 46 64 59 54 48 43 38 32 37 42 48 53 58 "
			"64 61 57 53 50 46", 0},
	{"XM, relachee, puis instrument", XM, 0, &held_faded, "C-5 1||===| 1|||",
		"16726*36", "64 59 54 48 43 38 32*6 31 35 39 42 45 48 64 59 54 48 43 38 32*12", 0},
	{"XM, vibrato de l'instrument", XM, 0, &sine, "C-5 1|||||",
		"16771 16802 16832 16847 16832 16802 16771 16726 16681 16651 16620 16605 16620 16651 16681 16726 16771 16802 16832 "
			"16847 16832 16802 16771 16726 16681 16651 16620 16605 16620 16651", 0, 0},
	{"XM, vibrato de l'instrument, lent", XM, 0, &slow_sine, "C-5 1|||||||",
		"16726*2 16741 16756 16771 16787 16802 16817*5 16802 16771 16756 16726 16696 16651 16605 16576 16546 16531 16516 16501 "
			"16516 16531 16546 16576 16605 16651 16696 16726 16756 16802 16847 16878 16908 16923 16939 16954 16939 16923", 0, 0},
	{"XM, periodes de l'Amiga, arpege", XM, AMIGA, 0, "C-5 1 0C7| 0C7| 000|",
		"16726 25118 33453 16726 25118 33453 16726 25118 33453 16726 25118 33453 16726*6", 0, 0},
	{"XM, periodes de l'Amiga, porta", XM, AMIGA, 0, "C-5 1| 108| 108| 100|",
		"16726*7 17376 18078 18839 19667 20571*2 21562 22654 23862 25206 26712*2 28408 30334 32540 35092 38078", 0, 0},
	{"XM, periodes de l'Amiga, vibrato", XM, AMIGA, 0, "C-5 1 484| 400| 400|",
		"16726*2 16307 16142 16307 16726*2 17167 17354 17167 16726 16307*2 16142 16307 16726 17167 17354", 0, 0},
	{"XM, periodes de l'Amiga, vibrato en rampe", XM, AMIGA, 0, "C-5 1 E41| 484| 400|",
		"16726*8 16571 16419 16270 17354*2 17188 17024 16863 16726 16571", 0, 0},
	{"XM, periodes de l'Amiga, accord E5", XM, AMIGA, 0, "C-5 1 E50|C-5 1 E5F|C-5 1 E58|C-5 1 E5A|",
		"15786*6 17589*6 16726*6 16964*6", 0, 0},
	{"XM, periodes de l'Amiga, glissando", XM, AMIGA, 0, "C-5 1| E31|G-5 1 308| 300| 300| 300|",
		"16726*13 17720*2 18789 19886 21117*3 22370 23704 25118*14", 0, 0},
	{"IT, vibrato", IT, 0, 0, "C-5 1 H84| H00| H00|",
		"8446 8485 8446 8363 8280 8243 8280 8363 8446 8485 8446 8363 8280 8243 8280 8363 8446 8485", 0, 0},
	{"IT, vibrato fin", IT, 0, 0, "C-5 1 U84| U00| U00|",
		"8378 8393 8378 8363 8348 8333 8348 8363 8378 8393 8378 8363 8348 8333 8348 8363 8378 8393", 0, 0},
	{"IT, vibrato et volume", IT, 0, 0, "C-5 1 H84| K02| K20| K00|",
		"8446 8485 8446 8363 8280 8243 8280 8363 8446 8485 8446 8363 8280 8242 8280 8363 8446 8485 8446 8363 8280 8243 8280 "
			"8363", "64*7 62 60 58 56 54*2 56 58 60 62 64*7", 0},
	{"IT, vibrato en rampe", IT, 0, 0, "C-5 1 S31| H84| H00|",
		"8363*6 8454 8424 8393 8363 8333 8303 8273 8485 8454 8424 8393 8363", 0, 0},
	{"IT, vibrato, puis une note", IT, 0, 0, "C-5 1 H84| H00|G-5 1 H00| H00|",
		"8446 8485 8446 8363 8280 8243 8280 8363 8446 8485 8446 8363 12655 12712 12655 12530 12406 12350 12406 12530 12655 "
			"12712 12655 12530", 0, 0},
	{"IT, vieux effets, vibrato", IT, OLD, 0, "C-5 1 H84| H00| H00|",
		"8363 8213 8125 8213 8363 8515*2 8608 8515 8363 8213 8125*2 8213 8363 8515 8608 8515", 0, 0},
	{"IT, vieux effets, tremor", IT, OLD, 0, "C-5 1 I12| I00| I00|",
		"8363*18", "64*2 0*3 64*2 0*3 64*2 0*3 64*2 0", 0},
	{"IT, periodes de l'Amiga, vibrato", IT, AMIGA, 0, "C-5 1 H84| H00| H00|",
		"8417 8441 8417 8363 8309 8285 8309 8363 8417 8441 8417 8363 8309 8285 8309 8363 8417 8441", 0, 0},
	{"IT, tremolo", IT, 0, 0, "C-5 1 v20 R84| R00| R00|",
		"8363*18", "64 74 80 75 65 54 48 53 63 74 80 75 65 54 48 53 63 74", 0},
	{"IT, relance, volume moins fort", IT, 0, 0, "C-5 1 v40| Q42| Q00|",
		"8363*18", "64*6 56*2 48*2 40*2 32*2 24*2 16*2", 0},
	{"IT, coupe SC0", IT, 0, 0, "C-5 1 SC3|C-5 1 SC0|C-5 1 SC5|",
		"8363*18", "64*3 0*3 64 0*5 64*5 0", 0},
	{"IT, glissando", IT, 0, 0, "C-5 1 S11|G-5 1 G08| G00| G00| G00|",
		"8363*7 8860*2 9387*2 9945*3 10536*2 11163*3 11827*2 12530*9", 0, 0},
	{"IT, volume global", IT, 0, 0, "C-5 1 V40| V10| V80| V30|",
		"8363*24", "64*6 16*6 128*6 48*6", 0},
	{"IT, volume global qui glisse", IT, 0, 0, "C-5 1 V40| W10| W02| W00|",
		"8363*24", "64*7 65 66 67 68 69*2 67 65 63 61 59*2 57 55 53 51 49", 0},
	{"IT, place", IT, 0, 0, "C-5 1 X00| X40| X80| XFF|",
		"8363*24", 0, "-100*6 -50*6 0*6 99*6"},
	{"IT, porta dans la colonne de volume", IT, 0, 0, "C-5 1| v6B| v75| |",
		"8363*7 8125 7894 7669 7451 7239*2 7451 7669 7894 8125 8363*7", 0, 0},
	{"IT, vibrato dans la colonne de volume", IT, 0, 0, "C-5 1 H84| vCF| vCB| |",
		"8446 8485 8446 8363 8280 8243 8280 8363 8446 8485 8446 8363 8280 8243 8280 8363 8446 8485 8363*6", 0, 0},
	{"IT, colonne de volume et memoire de D", IT, 0, 0, "C-5 1 v20 D20| v58| D00| v62| D00|",
		"8363*30", "64 68 72 76 80 84*2 90 96 102 108 114*2 118 122 126 128*3 122 116 110 104 98*2 102 106 110 114 118", 0},
	{"IT, fondue", IT, 0, &slow_fade, "C-5 1||~~~||||",
		"8363*26 8356*10", "64*12 60 56 52 48 44 40 36 32 28 24 20 16 12 8 4 0*9", 0},
	{"IT, sans instruments, relachee", IT, SAMPLES, 0, "C-5 1|===| |C-5 1|",
		"8363*24", 0, 0},
	{"IT, enveloppe", IT, 0, &curve, "C-5 1|||||||",
		"8363*42", "64 59 54 48 43 38 32 37 42 48 53 58 64 61 57 53 50 46 43 39 36 32 29 25 21 18 14 11 7 4 0*12", 0},
	{"IT, enveloppe tenue", IT, 0, &held, "C-5 1|||===|||",
		"8363*36", "64 59 54 48 43 38 32*13 37 42 48 53 58 64 61 57 54 50 46 43 39 36 32 29 25", 0},
	{"IT, enveloppe en boucle", IT, 0, &looped, "C-5 1||||||",
		"8363*36", "64 59 54 48 43 38 32 37 42 48 53 58 64*2 59 54 48 43 38 32 37 42 48 53 58 64*2 59 54 48 43 38 32 37 42 48", 0},
	{"IT, enveloppe qui finit a 0", IT, 0, &silent, "C-5 1||||",
		"8363*5 8357*19", "64 54 43 33 22 12 0*18", 0},
	{"IT, instrument seul", IT, 0, &curve, "C-5 1|||  1|||",
		"8363*36", "64 59 54 48 43 38 32 37 42 48 53 58 64 61 57 53 50 46 43 39 36 32 29 25 21 18 14 11 7 4 0*6", 0},
	{"IT, note sans instrument", IT, 0, &curve, "C-5 1|||D-5|||",
		"8363*18 9387*18", "64 59 54 48 43 38 32 37 42 48 53 58 64 61 57 53 50 46 64 59 54 48 43 38 32 37 42 48 53 58 64 61 57 "
			"53 50 46", 0},
	{"IT, glissement et enveloppe", IT, 0, &curve, "C-5 1|||D-5 1 G10|||",
		"8363*19 8859 9387*16", "64 59 54 48 43 38 32 37 42 48 53 58 64 61 57 53 50 46 43 39 36 32 29 25 21 18 14 11 7 4 0*6", 0},
	{"IT, enveloppe de hauteur", IT, 0, &pitch, "C-5 1|||||",
		"8363 8577 8764 8989 9219 9421 9662 9909 10126 10385 10651 10884 11163 10651 10126 9662 9219 8764 8363 7979 7586 7238 "
			"6906 6566 6265*6", 0, 0},
	{"IT, enveloppe de hauteur, forte", IT, 0, &strong_pitch, "C-5 1|||||||",
		"8363 9021 9767 10536 11366 12306 13275 14321 15504 16726 18043 19534 20997 19534 18043 16726 15504 14321 13275 12306 "
			"11366 10536 9767 9021 8363 7752 7160 6637 6153 5683 5268 4883 4510 4181 3876 3580 3330*6", 0, 0},
	{"IT, enveloppe de hauteur, periodes de l'Amiga", IT, AMIGA, &pitch, "C-5 1|||||",
		"8363 8577 8764 8989 9219 9421 9662 9909 10126 10385 10651 10884 11163 10651 10126 9662 9219 8764 8363 7979 7586 7238 "
			"6906 6566 6265*6", 0, 0},
	{"IT, vibrato de l'instrument", IT, 0, &strong_square, "C-5 1|||||||",
		"8363*2 8370*2 8378*2 8386 8363*6 8408 8416*3 8424*2 8431 8363*6 8454 8462*2 8469*2 8477 8363*7 8500 8507*2", 0, 0},
	{"GDM, porta", GDM, 0, 0, "C-5 1| 108| 108| 208|",
		"8363*7 8522 8688 8860 9039 9225*2 9420 9622 9833 10055 10286*2 10055 9833 9622 9419 9225", 0, "56*24"},
	{"GDM, porta vers une note", GDM, 0, 0, "C-5 1|G-5 1 310| 300| 300|",
		"8363*7 8688 9039 9419 9833 10285*2 10781 11327 11932 12559*8", 0, "56*24"},
	{"GDM, porta fin", GDM, 0, 0, "C-5 1| E14| E24| E1F|",
		"8363*6 8442*6 8363*6 8667*6", 0, "56*24"},
	{"GDM, porta tres fin", GDM, 0, 0, "C-5 1| E8F| E8F| E9F| E9F|",
		"8363*6 8437*6 8512*6 8437*6 8363*6", 0, "56*30"},
	{"GDM, volume fin", GDM, 0, 0, "C-5 1 v20| EAF| EB8| EB8|",
		"8363*24", "64*6 92 94*5 79 78*5 63 62*5", "56*12 57 56*5 57 56*5"},
	{"GDM, porta et volume", GDM, 0, 0, "C-5 1|G-5 1 310| 502| 502|",
		"8363*7 8688 9039 9419 9833 10285*2 10781 11327 11932 12559*8", "64*13 62 60 58 56 54*2 52 50 48 46 44", "56*24"},
	{"GDM, place", GDM, 0, 0, "C-5 1 U80| U84| U8C| U8F|",
		"8363*24", 0, "-100*6 -47*6 59*6 100*6"},
	{"ULT, porta vers une note", ULT, 0, 0, "C-5 1|G-5 1 310| 310| 310|",
		"16726*7 18077 19667 21561 23860 25060*13", 0, "-44*24"},
	{"ULT, place", ULT, 0, 0, "C-5 1 B00| B04| B0C| B0F|",
		"16726*24", 0, "-100*6 -47*6 59*6 99*6"},
	{"ULT, volume", ULT, 0, 0, "C-5 1 CFF| C80| C40|",
		"16726*18", "64*6 32*6 16*6", "-44*18"},
	{"ULT, accord fin", ULT, 0, &tuned, "C-5 1| |",
		"17216*12", 0, "-44*12"},
};

static const struct instrument* now;
static struct cell {
	short note, volume, operand; /* -1 : absent */
	unsigned char instrument, effect;
} cells[2][LINES];
static int patterns, lines[2];
static unsigned char file[20000];
static int size;

/* Écriture du fichier, octet par octet */
static void b(int v) { file[size++] = v; }
static void w(int v) { b(v), b(v >> 8); }
static void d(int v) { w(v), w(v >> 16); }
static void big(int v) { b(v >> 8), b(v); } /* le MOD commence chaque nombre par son octet le plus fort */
static void zeros(int n) { while(n-- > 0) b(0); }
static void text(const char* s) { while(*s) b(*s++); }
static void at(int place, int v) { file[place] = v, file[place + 1] = v >> 8, file[place + 2] = v >> 16, file[place + 3] = v >> 24; }

static int wave(int i) {
	static const short quarter[5] = {0, 9184, 16971, 22173, 24000};
	int q = i & 7;
	q = quarter[q > 4 ? 8 - q : q];
	return i & 8 ? -q : q;
}
static int digit(char c) { return c <= '9' ? c - '0' : c - 'A' + 10; } /* jusqu'à Z */
static int hexa(const char* s) { return digit(s[0]) * 16 + digit(s[1]); }

static void read_text(const char* s) {
	int l = 0;
	struct cell* c = cells[0];
	memset(cells, 0, sizeof cells);
	for(patterns = 0; patterns < 2; patterns++)
		for(l = 0; l < LINES; l++)
			cells[patterns][l].note = cells[patterns][l].volume = -1;
	for(patterns = l = 0; *s; s++) {
		if(*s == '|')
			c++, l++;
		else if(*s == '\n')
			lines[patterns++] = l, l = 0, c = cells[patterns];
		else if(*s == '=' || *s == '^' || *s == '~')
			c->note = *s == '=' ? 255 : *s == '^' ? 254 : 200, s += 2;
		else if(*s == 'v')
			c->volume = hexa(s + 1), s += 2;
		else if(*s != ' ' && (s[1] == '-' || s[1] == '#')) {
			static const unsigned char semitone[7] = {9, 11, 0, 2, 4, 5, 7};
			c->note = (s[2] - '0') * 12 + semitone[*s - 'A'] + (s[1] == '#'), s += 2;
		} else if(*s != ' ' && (s[1] == ' ' || s[1] == '|' || !s[1]))
			c->instrument = *s - '0';
		else if(*s != ' ')
			c->effect = digit(*s), c->operand = hexa(s + 1), s += 2;
	}
	lines[patterns++] = l;
}

static void write_mod(void) {
	static const unsigned short periods[12] = {1712, 1616, 1524, 1440, 1356, 1280, 1208, 1140, 1076, 1016, 960, 907};
	int i, p, l;
	zeros(20 + 22), big(SOUND / 2), b(0), b(64), big(0), big(SOUND / 2);
	for(i = 1; i < 31; i++)
		zeros(28), big(1);
	b(patterns), b(127), b(0), b(patterns > 1), zeros(126), text("M.K.");
	for(p = 0; p < patterns; p++)
		for(l = 0; l < LINES; l++) {
			struct cell* c = &cells[p][l];
			int period = c->note < 0 ? 0 : periods[c->note % 12] >> (c->note / 12 - 3), e = c->effect, o = c->operand;
			if(c->volume >= 0)
				e = 12, o = c->volume;
			b(period >> 8), b(period), b(c->instrument << 4 | e), b(o), zeros(12);
		}
	for(i = 0; i < SOUND; i++)
		b(wave(i) >> 8);
}

static void write_s3m(int options) {
	int i, p, l, pointers, start;
	text("essai"), zeros(23), b(0x1A), b(16), w(0);
	w(patterns + 2 & ~1), w(1), w(patterns), w(0), w(0x1320), w(2), text("SCRM");
	b(64), b(6), b(125), b(options & MONO ? 0x30 : 0xB0), zeros(12);
	b(0);
	for(i = 1; i < 32; i++)
		b(255);
	for(i = 0; i < (patterns + 2 & ~1); i++)
		b(i < patterns ? i : 255);
	pointers = size, zeros(2 * (1 + patterns) + 15);
	size &= ~15, file[pointers] = size >> 4, file[pointers + 1] = size >> 12;
	start = size, b(1), zeros(15), d(SOUND), d(0), d(SOUND), b(64), b(0), b(0), b(1), d(8363), zeros(40), text("SCRS");
	for(p = 0; p < patterns; p++) {
		int from = size;
		file[pointers + 2 + 2 * p] = size >> 4, file[pointers + 3 + 2 * p] = size >> 12, w(0);
		for(l = 0; l < LINES; l++) {
			struct cell* c = &cells[p][l];
			int m = (c->note >= 0 || c->instrument ? 32 : 0) | (c->volume >= 0 ? 64 : 0) | (c->effect ? 128 : 0);
			if(m)
				b(m);
			if(m & 32)
				b(c->note < 0 ? 255 : c->note > 250 ? 254 : c->note / 12 << 4 | c->note % 12), b(c->instrument);
			if(m & 64)
				b(c->volume);
			if(m & 128)
				b(c->effect - 9), b(c->operand);
			b(0);
		}
		file[from] = size - from, file[from + 1] = size - from >> 8;
		zeros(15), size &= ~15;
	}
	file[start + 14] = size >> 4, file[start + 15] = size >> 12;
	for(i = 0; i < SOUND; i++)
		b((wave(i) >> 8) + 128);
}

static void write_xm(int options) {
	int i, p, l;
	text("Extended Module: essai"), zeros(15), b(0x1A), text("essai"), zeros(15), w(0x104);
	d(276), w(patterns), w(0), w(2), w(patterns), w(1), w(!(options & AMIGA)), w(6), w(125), b(0), b(1), zeros(254);
	for(p = 0; p < patterns; p++) {
		int start = size;
		d(9), b(0), w(lines[p]), w(0);
		for(l = 0; l < lines[p]; l++) {
			struct cell* c = &cells[p][l];
			b(c->note < 0 ? 0 : c->note > 250 ? 97 : c->note + 1), b(c->instrument), b(c->volume < 0 ? 0 : c->volume);
			b(c->effect), b(c->operand), zeros(5);
		}
		file[start + 7] = size - start - 9, file[start + 8] = size - start - 9 >> 8;
	}
	d(263), zeros(23), w(1), d(40), zeros(96);
	for(i = 0; i < 24; i++)
		w(i < 2 * now->points ? now->curve[i] : 0);
	for(i = 0; i < 24; i++)
		w(i < 2 * now->points2 ? now->curve2[i] : 0);
	b(now->points), b(now->points2), b(now->sustain), b(0), b(now->loop), zeros(3);
	b(!!now->points | (now->sustain ? 2 : 0) | (now->loop ? 4 : 0)), b(!!now->points2);
	for(i = 0; i < 4; i++)
		b(now->vibrato[i]);
	w(now->fade), zeros(22);
	d(2 * SOUND), d(0), d(2 * SOUND), b(64), b(0), b(16 | 1), b(128), b(0), zeros(23);
	for(i = 0; i < SOUND; i++)
		w(wave(i) - (i ? wave(i - 1) : 0));
}

static void it_curve(int points, const signed char* p, int sustain, int loop) {
	int i;
	b(!!points | (loop ? 2 : 0) | (sustain ? 4 : 0)), b(points), b(0), b(loop), b(sustain), b(sustain);
	for(i = 0; i < points; i++)
		b(p[2 * i + 1]), w(p[2 * i]);
	zeros(76 - 3 * points);
}
static void write_it(int options) {
	int i, p, l, pointers, n = !(options & SAMPLES);
	text("IMPMessai"), zeros(21), w(0x1004), w(patterns + 1), w(n), w(1), w(patterns), w(0x214), w(0x214);
	w(1 | n << 2 | (options & AMIGA ? 0 : 8) | (options & OLD ? 16 : 0)), w(0), b(128), b(128), b(6), b(125), b(128), zeros(11);
	for(i = 0; i < 64; i++)
		b(i < 2 ? 32 : 160);
	for(i = 0; i < 64; i++)
		b(64);
	for(i = 0; i < patterns; i++)
		b(i);
	b(255), pointers = size, zeros(4 * (n + 1 + patterns));
	if(n) {
		at(pointers, size), pointers += 4;
		text("IMPI"), zeros(16), w(now->fade), b(0), b(60), b(128), b(128), w(0), w(0x214), b(1), zeros(33);
		for(i = 0; i < 120; i++)
			b(i), b(1);
		it_curve(now->points, now->curve, now->sustain, now->loop);
		it_curve(0, 0, 0, 0);
		it_curve(now->points2, now->curve2, 0, 0);
		zeros(4);
	}
	at(pointers, size), pointers += 4;
	text("IMPS"), zeros(13), b(64), b(1 | 2 | 16), b(64), zeros(26), b(1), b(0), d(SOUND), d(0), d(SOUND), d(8363), d(0), d(0);
	i = size, d(0);
	for(l = 0; l < 4; l++)
		b(now->vibrato[l]);
	for(p = 0; p < patterns; p++) {
		int start = size;
		at(pointers, size), pointers += 4, w(0), w(lines[p] < 32 ? 32 : lines[p]), d(0);
		for(l = 0; l < lines[p] || l < 32; l++) {
			struct cell* c = &cells[p][l];
			int m = (c->note >= 0) | !!c->instrument << 1 | (c->volume >= 0) << 2 | !!c->effect << 3;
			if(m)
				b(129), b(m);
			if(m & 1)
				b(c->note);
			if(m & 2)
				b(c->instrument);
			if(m & 4)
				b(c->volume);
			if(m & 8)
				b(c->effect - 9), b(c->operand);
			b(0);
		}
		file[start] = size - start - 8, file[start + 1] = size - start - 8 >> 8;
	}
	at(i, size);
	for(i = 0; i < SOUND; i++)
		w(wave(i));
}

/* General DigiMusic : la première voie est à droite, à la position 12 sur 15 */
static void write_gdm(void) {
	int i, p, l, here;
	text("GDM\xFE" "essai"), zeros(59), b(13), b(10), b(26), text("GMFS"), b(1), b(0), zeros(4), b(12);
	for(i = 1; i < 32; i++)
		b(255);
	b(64), b(6), b(125), w(2), here = size;
	d(0), b(patterns - 1), d(0), b(patterns - 1), d(0), d(0), b(0), zeros(24);
	at(here, size);
	for(i = 0; i < patterns; i++)
		b(i);
	at(here + 5, size);
	for(p = 0; p < patterns; p++) {
		int start = size;
		w(0);
		for(l = 0; l < LINES; l++) {
			struct cell* c = &cells[p][l];
			int note = c->note >= 0 || c->instrument, more = c->volume >= 0, m = (note ? 0x20 : 0) | (more || c->effect ? 0x40 : 0);
			if(m)
				b(m);
			if(note)
				b(c->note < 0 ? 0 : c->note / 12 - 1 << 4 | c->note % 12 + 1), b(c->instrument);
			if(more)
				b(12 | (c->effect ? 0x20 : 0)), b(c->volume);
			if(c->effect)
				b(c->effect | (more ? 0x40 : 0)), b(c->operand);
			b(0);
		}
		file[start] = size - start, file[start + 1] = size - start >> 8;
	}
	at(here + 10, size);
	text("essai"), zeros(40), d(SOUND), d(0), d(SOUND + 1), b(1 | 4), w(8363), b(64), b(255);
	at(here + 14, size);
	for(i = 0; i < SOUND; i++)
		b((wave(i) >> 8) + 128);
}

/* Ultra Tracker, version 1.6 : chaque case a deux effets, dont un seul sert ici */
static void write_ult(void) {
	int i, p, l;
	text("MAS_UTrack_V004essai"), zeros(28), b(1);
	text("essai"), zeros(39), d(0), d(SOUND), d(0), d(SOUND), b(255), b(8), w(8363), w(now == &tuned ? 16384 : 0);
	for(i = 0; i < 256; i++)
		b(i < patterns ? i : 255);
	b(0), b(patterns - 1), b(4);
	for(p = 0; p < patterns; p++)
		for(l = 0; l < LINES; l++) {
			struct cell* c = &cells[p][l];
			b(c->note < 0 ? 0 : c->note - 23), b(c->instrument), b(c->effect << 4), b(0), b(c->operand);
		}
	for(i = 0; i < SOUND; i++)
		b(wave(i) >> 8);
}

static void write_file(const struct song* s) {
	static const struct instrument plain = {0};
	now = s->instrument ? s->instrument : &plain;
	size = 0;
	read_text(s->text);
	switch(s->format) {
	case MOD: write_mod(); break;
	case S3M: write_s3m(s->options); break;
	case XM: write_xm(s->options); break;
	case IT: write_it(s->options); break;
	case GDM: write_gdm(); break;
	case ULT: write_ult(); break;
	}
}

/* Lecture du fichier écrit en mémoire */
static long place;
static BOOL f_seek(struct MREADER* r, long o, int whence) { place = o + (whence == SEEK_SET ? 0 : whence == SEEK_CUR ? place : size); return 0; }
static long f_tell(struct MREADER* r) { return place; }
static BOOL f_read(struct MREADER* r, void* to, size_t n) {
	BOOL all = place + n <= (unsigned)size;
	n = all ? n : place < size ? size - place : 0;
	memcpy(to, file + place, n), place += n;
	return all;
}
static int f_get(struct MREADER* r) { return place < size ? file[place++] : (place++, EOF); }
static BOOL f_eof(struct MREADER* r) { return place > size; }
static MREADER reader = {f_seek, f_tell, f_read, f_get, f_eof};

/* Une suite de valeurs attendues, « 8363*6 8867 » : six fois 8363, puis 8867 */
struct expected {
	const char* s;
	int value, left;
};
static int number(const char** s) {
	int n = 0, minus = **s == '-';
	for(*s += minus; **s >= '0' && **s <= '9'; (*s)++)
		n = n * 10 + **s - '0';
	return minus ? -n : n;
}
static bool more(const struct expected* e) { return e->left || (e->s && *e->s); }
static int next(struct expected* e) {
	if(!e->left && more(e)) {
		e->value = number(&e->s), e->left = 1;
		if(*e->s == '*')
			e->s++, e->left = number(&e->s);
		while(*e->s == ' ')
			e->s++;
	}
	e->left -= e->left > 0;
	return e->value;
}
static int apart(int a, int b) { return a > b ? a - b : b - a; }
static void show(const char* what, int got, int wanted) {
	out(2, what), out(2, got < 0 ? "-" : ""), outu(2, got < 0 ? -got : got, 0);
	out(2, " au lieu de "), out(2, wanted < 0 ? "-" : ""), outu(2, wanted < 0 ? -wanted : wanted, 0);
}

/* Joue le morceau, tick par tick, et rend le nombre de ticks qui s'écartent de 0,4 % en hauteur, 5 % en volume ou 8 % de côté */
static int play(const struct song* s) {
	static SBYTE sound[441 * 4] __attribute__((aligned(4))); /* un tick à 22 050 Hz */
	struct expected pitches = {s->pitch}, volumes = {s->volume, 64}, places = {s->place};
	int tick, first = 0, bad = 0;
	MODULE* m;
	write_file(s);
	place = 0;
	m = Player_LoadGeneric(&reader, 4, 0);
	if(!m)
		return out(2, " refuse"), 1;
	Player_Start(m);
	for(tick = 0; more(&pitches); tick++) {
		int h = next(&pitches), v = next(&volumes), p = next(&places), voice, pitch, volume, side;
		VC_WriteBytes(sound, sizeof sound);
		voice = Player_GetChannelVoice(0);
		pitch = Voice_GetFrequency(voice);
		volume = Voice_Stopped(voice) ? 0 : Voice_GetVolume(voice);
		side = ((int)Voice_GetPanning(voice) * 2 - 255) * 100 / 255;
		if(!tick)
			first = volume ? volume : 1;
		volume = (volume * 64 + first / 2) / first;
		if(apart(volume, v) * 20 <= (v > 64 ? v : 64) + 20 && (!v || (apart(pitch, h) * 250 <= h && apart(side, p) <= 8)))
			continue;
		if(!bad++) {
			out(2, " tick "), outu(2, tick, 0), out(2, " :");
			show(" hauteur ", pitch, h), show(", volume ", volume, v), show(", place ", side, p);
		}
	}
	Player_Stop();
	Player_Free(m);
	return bad;
}

int main(void) {
	unsigned i, good = 0;
	MikMod_RegisterDriver(&drv_nos);
	MikMod_RegisterAllLoaders();
	md_mixfreq = 22050, md_mode = DMODE_16BITS | DMODE_STEREO | DMODE_SOFT_MUSIC, md_reverb = 0, md_pansep = 128;
	md_volume = md_musicvolume = 128;
	MikMod_Init("");
	for(i = 0; i < sizeof songs / sizeof *songs; i++) {
		int bad;
		out(2, songs[i].name), out(2, " :");
		bad = play(&songs[i]);
		if(bad)
			out(2, " : FAUX pendant "), outu(2, bad, 0), out(2, " ticks\n");
		else
			out(2, " ok\n"), good++;
	}
	MikMod_Exit();
	outu(2, good, 0), out(2, " morceaux justes sur "), outu(2, i, 0), out(2, "\n");
	return 0;
}
