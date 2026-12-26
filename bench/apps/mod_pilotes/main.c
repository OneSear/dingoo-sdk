/* MikMod employé directement, sans SDL_mixer : MikMod_RegisterAllDrivers(), que le mode d'emploi de MikMod demande d'appeler,
 * doit se lier et choisir le pilote muet. L'application demande alors elle-même le son de test.mod, puis fait avancer le
 * morceau avec MikMod_Update(). */
#include "bench.h"
#include <mikmod.h>

static SBYTE sound[2 * 22050]; /* une demi-seconde */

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
		Player_Free(module);
	}
	if(loudest > 1000)
		out(2, " ok\n");
	else
		out(2, " FAUX (obtenu un niveau de "), outu(2, loudest, 0), out(2, ", attendu plus de 1000)\n");
	out(2, "MikMod_Update() fait avancer le morceau :");
	out(2, time > 0 ? " ok\n" : " FAUX (obtenu 0, attendu plus de 0)\n");
	MikMod_Exit();
	return 0;
}
