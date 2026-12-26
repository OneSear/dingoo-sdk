/* MikMod employé directement, sans SDL_mixer : MikMod_RegisterAllDrivers(), que le mode d'emploi de MikMod demande d'appeler,
 * doit se lier et choisir le pilote muet. L'application demande alors elle-même le son de test.mod, puis fait avancer le
 * morceau avec MikMod_Update(). Les deux mélangeurs jouent aussi des boucles difficiles. */
#include "bench.h"
#include <mikmod.h>

static SBYTE sound[2 * 22050]; /* une demi-seconde */

/* Joue des boucles d'un échantillon du morceau dans la voix 0, au rythme d'un échantillon lu par échantillon produit */
static void loops(const SAMPLE* s) {
	const int size = s->length;
	int left;

	/* à l'envers : le premier tampon finit juste quand la lecture arrive au début de la boucle */
	VC_VoicePlay(0, s->handle, 150, size, 100, 200, SF_LOOP | SF_REVERSE);
	VC_VoiceSetFrequency(0, md_mixfreq);
	VC_WriteBytes(sound, 50 * 4);
	VC_WriteBytes(sound, 50 * 4);
	out(2, VC_VoiceStopped(0) ? " FAUX (obtenu une voix arretee, attendu une voix qui joue)" : " ok");

	/* un pas de 100 dans une boucle de 2 : la voix s'arrête quand elle dépasse les 16 valeurs qui suivent l'échantillon
	 * (DMODE_HQMIXER calcule quatre fois plus de valeurs, avec un pas quatre fois plus petit) */
	VC_VoicePlay(0, s->handle, size - 1, size, size - 2, size, SF_LOOP);
	VC_VoiceSetFrequency(0, (md_mode & DMODE_HQMIXER ? 400 : 100) * md_mixfreq);
	VC_WriteBytes(sound, 50 * 4);
	left = VC_VoiceGetPosition(0) - size;
	if(left < 100)
		out(2, " ok\n");
	else
		out(2, " FAUX (obtenu "), outu(2, left, 0), out(2, " apres la fin, attendu moins de 100)\n");
}

int main(void) {
	const SWORD* s = (const SWORD*)sound;
	MODULE* module;
	int i, loudest = 0, time = 0;

	MikMod_RegisterAllDrivers();
	MikMod_RegisterAllLoaders();
	md_mixfreq = 22050;
	md_mode = DMODE_16BITS | DMODE_STEREO | DMODE_SOFT_MUSIC;
	out(2, "MikMod_Init() apres MikMod_RegisterAllDrivers() :");
	out(2, MikMod_Init("") ? " FAUX (obtenu une erreur, attendu 0)\n" : " ok\n");
	module = Player_Load("test.mod", 64, 0);
	out(2, "test.mod joue par MikMod :");
	if(module) {
		Player_Start(module);
		VC_WriteBytes(sound, sizeof sound);
		for(i = 0; i < sizeof sound / 2; i++)
			if(s[i] > loudest)
				loudest = s[i];
		time = module->sngtime;
		MikMod_Update();
		time = module->sngtime - time;
		Player_Stop();
	}
	if(loudest > 1000)
		out(2, " ok\n");
	else
		out(2, " FAUX (obtenu un niveau de "), outu(2, loudest, 0), out(2, ", attendu plus de 1000)\n");
	out(2, "MikMod_Update() fait avancer le morceau :");
	out(2, time > 0 ? " ok\n" : " FAUX (obtenu 0, attendu plus de 0)\n");

	if(module) {
		out(2, "boucle a l'envers, pas plus grand que la boucle :");
		loops(module->samples);
		Player_Free(module);
	}
	MikMod_Exit();
	md_mode |= DMODE_HQMIXER;
	MikMod_Init("");
	module = Player_Load("test.mod", 64, 0);
	if(module) {
		MikMod_EnableOutput();
		out(2, "les memes, avec DMODE_HQMIXER :");
		loops(module->samples);
		Player_Free(module);
	}
	MikMod_Exit();
	return 0;
}
